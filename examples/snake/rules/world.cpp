// SPDX-License-Identifier: Apache-2.0
#include "rules/world.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace snake {

namespace {

/// FNV-1a over the bytes of the numbers that are fed to it.
class Fnv {
public:
    void Add(uint64_t value) {
        for (int i = 0; i < 8; ++i) {
            hash_ ^= (value >> (8 * i)) & 0xFFu;
            hash_ *= 0x100000001B3ull;
        }
    }
    void Add(float value) {
        Add(static_cast<uint64_t>(std::bit_cast<uint32_t>(value)));
    }
    uint64_t Value() const noexcept {
        return hash_;
    }

private:
    uint64_t hash_ = 0xCBF29CE484222325ull;
};

constexpr float kPi = std::numbers::pi_v<float>;

/// An angle brought back into -pi to pi.
float WrapAngle(float angle) {
    while (angle > kPi) {
        angle -= 2.0f * kPi;
    }
    while (angle < -kPi) {
        angle += 2.0f * kPi;
    }
    return angle;
}

float DistanceSquared(Vec2 a, Vec2 b) {
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return dx * dx + dz * dz;
}

} // namespace

World::World(const Rules& rules, uint64_t seed) : rules_(rules), rng_(seed) {
    const std::string problem = rules_.Validate();
    if (!problem.empty()) {
        throw std::invalid_argument(problem);
    }
    // The first food, in one go: x and z of one piece, then the next piece.
    foods_.reserve(rules_.food_target);
    events_.food_added.reserve(rules_.food_target);
    for (uint32_t i = 0; i < rules_.food_target; ++i) {
        const float x = rng_.Between(-rules_.half_size + 2.0f, rules_.half_size - 2.0f);
        const float z = rng_.Between(-rules_.half_size + 2.0f, rules_.half_size - 2.0f);
        AddFood(Vec2{x, z}, rules_.food_value);
        points_spawned_ += rules_.food_value;
    }
}

uint32_t World::AddFood(Vec2 position, uint32_t value) {
    return PushFood(position, value, 0, 0);
}

uint32_t World::PushFood(Vec2 position, uint32_t value, uint32_t dropped_by, uint64_t fades_at) {
    Food food;
    food.id = next_food_id_++;
    food.position = position;
    food.value = value;
    food.dropped_by = dropped_by;
    food.fades_at = fades_at;
    foods_.push_back(food);
    events_.food_added.push_back(food);
    if (dropped_by != 0) {
        highlights_.push_back(Highlight{fades_at, food.id});
    }
    return food.id;
}

bool World::AddPlayer(PlayerId player) {
    if (player > kMaxPlayerId || snakes_.contains(player) || waiting_.contains(player)) {
        return false;
    }
    waiting_[player] = 0; // it gets its snake at the start of the next step
    return true;
}

bool World::RemovePlayer(PlayerId player) {
    if (snakes_.contains(player)) {
        // A player that leaves dies where it stands, so that nobody escapes a death by disconnecting.
        KillSnake(player, DeathCause::Disconnected);
        return true;
    }
    return waiting_.erase(player) > 0;
}

void World::SetTurn(PlayerId player, Turn turn) {
    const auto found = snakes_.find(player);
    if (found == snakes_.end()) {
        return;
    }
    found->second.turn = turn;
    found->second.idle_ticks = 0;
}

void World::Step(double dt_seconds) {
    // 1. The clock.
    ++tick_;
    // 2. Births: the new players and the ones whose wait is over, from the smallest id.
    std::vector<PlayerId> ready;
    for (auto& [player, remaining] : waiting_) {
        if (remaining > 0) {
            --remaining;
        }
        if (remaining == 0) {
            ready.push_back(player);
        }
    }
    for (const PlayerId player : ready) {
        waiting_.erase(player);
        Spawn(player);
    }
    // 3, 4 and 5. Input, heads and bodies.
    MoveSnakes(dt_seconds);
    // 6. Collisions, all of them against where everybody is now and all decided before anybody dies, so that
    // two snakes that run into each other die together.
    const std::vector<std::pair<PlayerId, DeathCause>> dying = FindCollisions();
    // 7. Eating, by the snakes that are not about to die.
    EatFood(dying);
    // 8. The deaths.
    for (const auto& [player, cause] : dying) {
        KillSnake(player, cause);
    }
    // 9. The world makes food again.
    MakeFood();
    // 10. The pieces that a dead snake left stop standing out, when their time is up.
    FadeFood();
    // 11. Too much food: the oldest goes.
    TrimFood();
}

std::vector<std::pair<PlayerId, DeathCause>> World::FindCollisions() const {
    // The size of a snake follows its score, so the distance that kills depends on the two snakes that meet:
    // it is worked out once for each pair, outside the walk through the segments, and the radii once for each
    // snake. The distances that kill are "closer than" (<), where the distance that eats is "this close or
    // closer" (<=).
    std::vector<const Snake*> all;
    std::vector<float> head_radius;
    std::vector<float> segment_radius;
    all.reserve(snakes_.size());
    head_radius.reserve(snakes_.size());
    segment_radius.reserve(snakes_.size());
    for (const auto& entry : snakes_) {
        all.push_back(&entry.second);
        head_radius.push_back(rules_.HeadRadiusFor(entry.second.score));
        segment_radius.push_back(rules_.SegmentRadiusFor(entry.second.score));
    }
    std::vector<std::pair<PlayerId, DeathCause>> dying;
    for (std::size_t i = 0; i < all.size(); ++i) {
        const Snake& snake = *all[i];
        // The border: strictly beyond it, and it is the edge of the head that counts.
        if (std::fabs(snake.head.x) + head_radius[i] > rules_.half_size ||
            std::fabs(snake.head.z) + head_radius[i] > rules_.half_size) {
            dying.emplace_back(snake.owner, DeathCause::Border);
            continue;
        }
        // The other snakes, never this one: its own body is harmless.
        bool dead = false;
        for (std::size_t j = 0; j < all.size(); ++j) {
            const float head_on = head_radius[i] + head_radius[j];
            if (j != i && DistanceSquared(snake.head, all[j]->head) < head_on * head_on) {
                dying.emplace_back(snake.owner, DeathCause::HeadOn);
                dead = true;
                break;
            }
        }
        for (std::size_t j = 0; !dead && j < all.size(); ++j) {
            if (j == i) {
                continue;
            }
            const float kill = head_radius[i] + segment_radius[j];
            for (const Vec2& segment : all[j]->body) {
                if (DistanceSquared(snake.head, segment) < kill * kill) {
                    dying.emplace_back(snake.owner, DeathCause::Body);
                    dead = true;
                    break;
                }
            }
        }
    }
    return dying;
}

void World::KillSnake(PlayerId player, DeathCause cause) {
    const auto found = snakes_.find(player);
    if (found == snakes_.end()) {
        return;
    }
    const Snake snake = std::move(found->second);
    snakes_.erase(found);
    // The snake turns into food on the spot, and its points are all in the food: as many pieces as it has
    // segments, up to a cap, and never more than it has points. The pieces share the points, so that they are
    // worth at least one and differ by at most one, and each sits on a segment (the first ones on the neck,
    // the last ones on the tail, with segments skipped when there are fewer pieces than segments).
    const uint32_t segments = static_cast<uint32_t>(snake.body.size());
    const uint32_t pieces =
        snake.score == 0 ? 0 : std::min({segments, rules_.max_food_per_death, snake.score});
    for (uint32_t k = 0; k < pieces; ++k) {
        const uint32_t value = snake.score / pieces + (k < snake.score % pieces ? 1 : 0);
        const std::size_t at = static_cast<std::size_t>(k) * segments / pieces;
        // The piece says whose it was for a while (the owner plus one, so that the owner 0 is not "nobody").
        if (rules_.dropped_food_ticks == 0) {
            AddFood(snake.body[at], value);
        } else {
            PushFood(snake.body[at], value, player + 1, tick_ + rules_.dropped_food_ticks);
        }
    }
    events_.died.push_back(Death{player, cause, snake.score, pieces});
    if (cause != DeathCause::Disconnected) {
        waiting_[player] = rules_.respawn_ticks;
    }
}

bool World::Kill(PlayerId player) {
    if (!snakes_.contains(player)) {
        return false;
    }
    KillSnake(player, DeathCause::Killed);
    return true;
}

void World::EatFood(const std::vector<std::pair<PlayerId, DeathCause>>& dying) {
    if (foods_.empty() || snakes_.empty()) {
        return;
    }
    // A piece goes to the nearest head within reach, and on a tie to the smallest id: the snakes are in order
    // of id and only a strictly nearer head takes the piece from the one before it. The distance that eats is
    // "this close or closer", where the distance that kills is "closer than".
    // The snakes that can eat, found once: both lists are in order of id, so one walk through them is enough.
    // Each reaches as far as its own head does, which depends on its score.
    std::vector<Snake*> eaters;
    std::vector<float> reaches; // the reach of each one, squared
    eaters.reserve(snakes_.size());
    reaches.reserve(snakes_.size());
    auto dead = dying.begin();
    for (auto& [player, snake] : snakes_) {
        if (dead != dying.end() && dead->first == player) {
            ++dead;
            continue;
        }
        eaters.push_back(&snake);
        const float reach = rules_.EatDistanceFor(snake.score);
        reaches.push_back(reach * reach);
    }
    std::size_t kept = 0; // the pieces that stay are moved to the front, in their order
    for (const Food& food : foods_) {
        Snake* eater = nullptr;
        float nearest = std::numeric_limits<float>::max();
        for (std::size_t k = 0; k < eaters.size(); ++k) {
            const float distance = DistanceSquared(eaters[k]->head, food.position);
            if (distance <= reaches[k] && distance < nearest) {
                nearest = distance;
                eater = eaters[k];
            }
        }
        if (eater == nullptr) {
            foods_[kept++] = food;
            continue;
        }
        const uint64_t score = static_cast<uint64_t>(eater->score) + food.value;
        if (score > rules_.max_score) {
            points_lost_ += score - rules_.max_score;
        }
        eater->score = static_cast<uint32_t>(std::min<uint64_t>(score, rules_.max_score));
        events_.food_removed.push_back(food.id);
    }
    foods_.resize(kept);
    // The body grows from the tail: a new segment starts on top of the last one.
    for (auto& [player, snake] : snakes_) {
        const uint32_t wanted = rules_.SegmentsFor(snake.score);
        while (snake.body.size() < wanted) {
            snake.body.push_back(snake.body.empty() ? snake.head : snake.body.back());
        }
    }
}

void World::MakeFood() {
    const std::size_t lacking = foods_.size() < rules_.food_target ? rules_.food_target - foods_.size() : 0;
    const std::size_t count = std::min<std::size_t>(lacking, rules_.food_spawn_per_tick);
    for (std::size_t i = 0; i < count; ++i) {
        const float x = rng_.Between(-rules_.half_size + 2.0f, rules_.half_size - 2.0f);
        const float z = rng_.Between(-rules_.half_size + 2.0f, rules_.half_size - 2.0f);
        AddFood(Vec2{x, z}, rules_.food_value);
        points_spawned_ += rules_.food_value;
    }
}

// A piece whose highlight ran out is the same piece, in the same place with the same points, and no longer
// says whose it was. One that is gone by now (eaten, or taken out by the limit of food) is not there to be
// found, and nothing is said about it. The pieces are in order of id, so a piece is found by halving.
void World::FadeFood() {
    while (!highlights_.empty() && highlights_.front().ends_at <= tick_) {
        const uint32_t id = highlights_.front().id;
        highlights_.pop_front();
        const auto found =
            std::lower_bound(foods_.begin(), foods_.end(), id,
                             [](const Food& food, uint32_t wanted) { return food.id < wanted; });
        if (found != foods_.end() && found->id == id) {
            found->dropped_by = 0;
            found->fades_at = 0;
            events_.food_faded.push_back(id);
        }
    }
}

// The pieces are in the order they were made, so the oldest are the first ones. A piece that leaves this way
// is announced like one that was eaten, and its points are counted as decayed, so that none is lost from the
// books.
void World::TrimFood() {
    if (foods_.size() <= rules_.food_cap) {
        return;
    }
    const std::size_t excess = foods_.size() - rules_.food_cap;
    for (std::size_t i = 0; i < excess; ++i) {
        points_decayed_ += foods_[i].value;
        events_.food_removed.push_back(foods_[i].id);
    }
    foods_.erase(foods_.begin(), foods_.begin() + static_cast<std::ptrdiff_t>(excess));
}

// Segment i is the point of the trail that is (i + 1) * spacing meters behind the head, measured along the
// path. The part of the trail beyond what the longest body needs is dropped. A body that follows the segment
// before it instead (and stays where it is when that one is close) piles up when the snake coils tightly, and
// the pile never moves again.
void World::LayBodyAlongTrail(Snake& snake) const {
    const float reach = static_cast<float>(rules_.max_segments + 1) * rules_.spacing;
    float walked = 0.0f;
    std::size_t next = 0;
    std::size_t keep = snake.trail.size();
    for (std::size_t v = 1; v < snake.trail.size(); ++v) {
        const Vec2 from = snake.trail[v - 1];
        const Vec2 to = snake.trail[v];
        const float length = std::hypot(to.x - from.x, to.z - from.z);
        while (next < snake.body.size() && walked + length >= static_cast<float>(next + 1) * rules_.spacing) {
            const float along = static_cast<float>(next + 1) * rules_.spacing - walked;
            const float t = length > 0.0f ? along / length : 0.0f;
            snake.body[next] = Vec2{from.x + (to.x - from.x) * t, from.z + (to.z - from.z) * t};
            ++next;
        }
        walked += length;
        if (walked >= reach && next >= snake.body.size()) {
            keep = v + 1;
            break;
        }
    }
    snake.trail.resize(keep);
    // A trail that is too short for the body (it cannot happen with the length given at birth) puts the rest
    // at its end.
    for (; next < snake.body.size(); ++next) {
        snake.body[next] = snake.trail.back();
    }
}

void World::MoveSnakes(double dt_seconds) {
    const float step = static_cast<float>(static_cast<double>(rules_.speed) * dt_seconds);
    const float turn = static_cast<float>(static_cast<double>(rules_.turn_rate) * dt_seconds);
    for (auto& [player, snake] : snakes_) {
        // 3. A turn that is not asked for again does not last.
        if (++snake.idle_ticks > rules_.input_timeout_ticks) {
            snake.turn = Turn::Straight;
        }
        snake.heading = WrapAngle(snake.heading + static_cast<float>(static_cast<int>(snake.turn)) * turn);
        // 4. The head walks.
        snake.head.x += std::cos(snake.heading) * step;
        snake.head.z += std::sin(snake.heading) * step;
        // 5. The body is laid along the path of the head, one segment each `spacing` meters of that path.
        snake.trail.push_front(snake.head);
        LayBodyAlongTrail(snake);
    }
}

Snake World::MakeSnake(PlayerId player, Vec2 head, float heading, uint32_t score) const {
    Snake snake;
    snake.owner = player;
    snake.head = head;
    snake.heading = heading;
    snake.score = std::min(score, rules_.max_score);
    const uint32_t segments = rules_.SegmentsFor(snake.score);
    snake.body.reserve(segments);
    const float cosine = std::cos(heading);
    const float sine = std::sin(heading);
    for (uint32_t i = 1; i <= segments; ++i) {
        const float behind = static_cast<float>(i) * rules_.spacing;
        snake.body.push_back(Vec2{head.x - cosine * behind, head.z - sine * behind});
    }
    // The trail starts as a straight line behind the head, as long as the longest body needs.
    const float reach = static_cast<float>(rules_.max_segments + 1) * rules_.spacing;
    snake.trail.push_back(head);
    snake.trail.push_back(Vec2{head.x - cosine * reach, head.z - sine * reach});
    return snake;
}

void World::Spawn(PlayerId player) {
    const float limit = rules_.half_size - rules_.spawn_margin;
    Vec2 best;
    float best_clearance = -std::numeric_limits<float>::max();
    for (uint32_t attempt = 0; attempt < rules_.spawn_tries; ++attempt) {
        const float x = rng_.Between(-limit, limit);
        const float z = rng_.Between(-limit, limit);
        // The distance from the place to the edge of the nearest head or segment of the snakes that are
        // alive: the clearance counts from the edge of a wide body, not from its middle.
        float nearest = std::numeric_limits<float>::max();
        for (const auto& [other, snake] : snakes_) {
            float nearest_segment = std::numeric_limits<float>::max();
            for (const Vec2& segment : snake.body) {
                nearest_segment = std::min(nearest_segment, DistanceSquared(Vec2{x, z}, segment));
            }
            nearest = std::min(nearest, std::sqrt(DistanceSquared(Vec2{x, z}, snake.head)) -
                                            rules_.HeadRadiusFor(snake.score));
            if (!snake.body.empty()) {
                nearest =
                    std::min(nearest, std::sqrt(nearest_segment) - rules_.SegmentRadiusFor(snake.score));
            }
        }
        if (nearest > best_clearance) {
            best = Vec2{x, z};
            best_clearance = nearest;
        }
        if (nearest >= rules_.spawn_clearance) {
            break; // far enough from everyone: this is the place
        }
    }
    const float heading = rng_.Between(-kPi, kPi);
    snakes_[player] = MakeSnake(player, best, heading, rules_.spawn_score);
    // A snake that is born with points brings them into the world.
    points_spawned_ += snakes_[player].score;
    events_.born.push_back(player);
}

bool World::PlaceSnake(PlayerId player, Vec2 head, float heading, uint32_t score) {
    if (player > kMaxPlayerId) {
        return false;
    }
    waiting_.erase(player);
    // A snake that was there is replaced and its points go: they are counted as lost, so that the points
    // still add up.
    const auto old = snakes_.find(player);
    if (old != snakes_.end()) {
        points_lost_ += old->second.score;
    }
    snakes_[player] = MakeSnake(player, head, heading, score);
    points_spawned_ += snakes_[player].score;
    events_.born.push_back(player);
    return true;
}

bool World::Teleport(PlayerId player, Vec2 head) {
    const auto found = snakes_.find(player);
    if (found == snakes_.end()) {
        return false;
    }
    found->second.head = head;
    return true;
}

const Snake* World::FindSnake(PlayerId player) const {
    const auto found = snakes_.find(player);
    return found == snakes_.end() ? nullptr : &found->second;
}

bool World::IsWaiting(PlayerId player) const {
    return waiting_.contains(player);
}

std::vector<PlayerId> World::Players() const {
    std::vector<PlayerId> players;
    players.reserve(snakes_.size() + waiting_.size());
    for (const auto& entry : snakes_) {
        players.push_back(entry.first);
    }
    for (const auto& entry : waiting_) {
        players.push_back(entry.first);
    }
    std::sort(players.begin(), players.end());
    return players;
}

Events World::TakeEvents() {
    Events taken = std::move(events_);
    events_ = Events{};
    return taken;
}

uint64_t World::Digest() const noexcept {
    Fnv hash;
    hash.Add(tick_);
    for (const Food& food : foods_) {
        hash.Add(static_cast<uint64_t>(food.id));
        hash.Add(food.position.x);
        hash.Add(food.position.z);
        hash.Add(static_cast<uint64_t>(food.value));
        hash.Add(static_cast<uint64_t>(food.dropped_by));
        hash.Add(food.fades_at);
    }
    for (const auto& [player, snake] : snakes_) {
        hash.Add(static_cast<uint64_t>(player));
        hash.Add(snake.head.x);
        hash.Add(snake.head.z);
        hash.Add(snake.heading);
        hash.Add(static_cast<uint64_t>(snake.score));
        hash.Add(static_cast<uint64_t>(static_cast<int>(snake.turn) + 1));
        hash.Add(static_cast<uint64_t>(snake.idle_ticks));
        for (const Vec2& segment : snake.body) {
            hash.Add(segment.x);
            hash.Add(segment.z);
        }
    }
    for (const auto& [player, remaining] : waiting_) {
        hash.Add(static_cast<uint64_t>(player));
        hash.Add(static_cast<uint64_t>(remaining));
    }
    hash.Add(rng_.State());
    return hash.Value();
}

uint64_t World::TotalPoints() const noexcept {
    uint64_t total = 0;
    for (const Food& food : foods_) {
        total += food.value;
    }
    for (const auto& entry : snakes_) {
        total += entry.second.score;
    }
    return total;
}

} // namespace snake
