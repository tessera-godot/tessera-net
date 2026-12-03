// SPDX-License-Identifier: Apache-2.0
// Plays the snake game with bots and says how long a tick takes and how much is sent. It runs the same game
// twice: first only the rules (`World`), then the whole server with a simulated client for each bot. This is
// a program and not a test, so it may read the clock; the rules never do.
//
//   snake_measure --players=128 --ticks=900 --warmup=90 --score=60
//
// Settings (all `--key=value`): players, ticks, warmup, score (the score each snake starts with), half-size
// (meters), food (pieces lying around; by default in proportion to the area), food-cap (the most pieces the
// world keeps; by default twice the food), rate-kbps (0 for no limit on
// what a player is sent), kill-all-at (a tick, counted from the end of the warmup, at which every snake is
// killed from outside the step) or border-kill-at (the same tick, but every head is put beyond the border, so
// that the step itself kills them all: the collisions, the eating and the deaths are in the time of the step)
// and seed. Three settings turn parts of the growth of the snakes on and off, so that each can be measured by
// itself: max-radius-scale (1 for snakes that never grow), max-view-scale (1 for snakes that all see the
// same) and dropped-ticks (0 for food that never stands out). They are what `Rules` has when they are not
// given, and the first line of the output says what was used.
#include "arena.hpp"
#include "server/game.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <numbers>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

constexpr float kPi = std::numbers::pi_v<float>;
constexpr double kTick = 1.0 / 30.0;

struct Settings {
    uint32_t players = 32;
    uint32_t ticks = 900;
    uint32_t warmup = 90;
    uint32_t score = 60;
    float half_size = 200.0f;
    int64_t food = -1;     // -1: in proportion to the area
    int64_t food_cap = -1; // -1: twice the food
    uint32_t rate_kbps = 256;
    bool rate_given = false;
    int64_t kill_all_at = -1;    // -1: never
    bool kill_by_border = false; // the kill is a head put beyond the border, so the step itself kills
    uint64_t seed = 1;
    // What the rules have to begin with, so that the first line can say what was measured.
    float max_radius_scale = snake::Rules{}.max_radius_scale;
    float max_view_scale = snake::Rules{}.max_view_scale;
    uint32_t dropped_ticks = snake::Rules{}.dropped_food_ticks;
};

// A number from the text, or false if the text is not one.
bool ParseNumber(const char* text, double* value) {
    char* end = nullptr;
    *value = std::strtod(text, &end);
    return end != text && *end == '\0' && std::isfinite(*value) && *value >= 0.0;
}

bool ParseSettings(int argc, char** argv, Settings* settings) {
    for (int i = 1; i < argc; ++i) {
        const char* argument = argv[i];
        const char* equals = std::strchr(argument, '=');
        if (std::strncmp(argument, "--", 2) != 0 || equals == nullptr) {
            std::fprintf(stderr, "snake_measure: \"%s\" is not --key=value\n", argument);
            return false;
        }
        const std::string key(argument + 2, equals);
        double value = 0.0;
        if (!ParseNumber(equals + 1, &value)) {
            std::fprintf(stderr, "snake_measure: %s: \"%s\" is not a number\n", key.c_str(), equals + 1);
            return false;
        }
        if (key == "players") {
            settings->players = static_cast<uint32_t>(value);
        } else if (key == "ticks") {
            settings->ticks = static_cast<uint32_t>(value);
        } else if (key == "warmup") {
            settings->warmup = static_cast<uint32_t>(value);
        } else if (key == "score") {
            settings->score = static_cast<uint32_t>(value);
        } else if (key == "half-size") {
            settings->half_size = static_cast<float>(value);
        } else if (key == "food") {
            settings->food = static_cast<int64_t>(value);
        } else if (key == "food-cap") {
            settings->food_cap = static_cast<int64_t>(value);
        } else if (key == "rate-kbps") {
            settings->rate_kbps = static_cast<uint32_t>(value);
            settings->rate_given = true;
        } else if (key == "kill-all-at" || key == "border-kill-at") {
            settings->kill_all_at = static_cast<int64_t>(value);
            settings->kill_by_border = key == "border-kill-at";
        } else if (key == "seed") {
            settings->seed = static_cast<uint64_t>(value);
        } else if (key == "max-radius-scale") {
            settings->max_radius_scale = static_cast<float>(value);
        } else if (key == "max-view-scale") {
            settings->max_view_scale = static_cast<float>(value);
        } else if (key == "dropped-ticks") {
            settings->dropped_ticks = static_cast<uint32_t>(value);
        } else {
            std::fprintf(stderr, "snake_measure: %s: no such setting\n", key.c_str());
            return false;
        }
    }
    if (settings->players == 0 || settings->players > 4095 || settings->ticks == 0) {
        std::fprintf(stderr, "snake_measure: players is 1 to 4095 and ticks is at least 1\n");
        return false;
    }
    return true;
}

snake::GameOptions OptionsFor(const Settings& settings) {
    snake::GameOptions options;
    options.seed = settings.seed;
    snake::Rules& rules = options.rules;
    rules.half_size = settings.half_size;
    rules.spawn_score = settings.score;
    rules.max_radius_scale = settings.max_radius_scale;
    rules.max_view_scale = settings.max_view_scale;
    rules.dropped_food_ticks = settings.dropped_ticks;
    // A new snake lies straight behind its head and all of it has to be inside the margin.
    rules.spawn_margin = std::max(24.0f, rules.BodyLength(settings.score) + rules.spacing + 4.0f);
    const double area =
        static_cast<double>(2.0f * settings.half_size) * static_cast<double>(2.0f * settings.half_size);
    rules.food_target = settings.food >= 0
                            ? static_cast<uint32_t>(settings.food)
                            : std::max<uint32_t>(100, static_cast<uint32_t>(4000.0 * area / 160000.0));
    rules.food_cap =
        settings.food_cap >= 0 ? static_cast<uint32_t>(settings.food_cap) : 2 * rules.food_target;
    if (settings.rate_given) {
        options.rate_kbps = settings.rate_kbps;
        options.peak_kbps = settings.rate_kbps == 0 ? 0 : settings.rate_kbps * 2;
    }
    return options;
}

// A player that goes in a straight line for a while, then turns for a while, and heads for the middle near
// the border. It knows everything: it reads the snake out of the world.
class Bot {
public:
    explicit Bot(uint32_t player) : rng_(0xB07 + player) {}

    snake::Turn Decide(const snake::Snake& snake, float half_size) {
        const float band = std::min(25.0f, half_size * 0.25f);
        if (std::fabs(snake.head.x) > half_size - band || std::fabs(snake.head.z) > half_size - band) {
            float difference = std::atan2(-snake.head.z, -snake.head.x) - snake.heading;
            while (difference > kPi) {
                difference -= 2.0f * kPi;
            }
            while (difference < -kPi) {
                difference += 2.0f * kPi;
            }
            return difference > 0.05f ? snake::Turn::Right
                                      : (difference < -0.05f ? snake::Turn::Left : snake::Turn::Straight);
        }
        if (ticks_left_ == 0) {
            const uint32_t pick = rng_.Below(3);
            turn_ = pick == 0 ? snake::Turn::Left : (pick == 1 ? snake::Turn::Straight : snake::Turn::Right);
            ticks_left_ = 20 + rng_.Below(21);
        }
        --ticks_left_;
        return turn_;
    }

private:
    snake::Rng rng_;
    snake::Turn turn_ = snake::Turn::Straight;
    uint32_t ticks_left_ = 0;
};

// The times of a run, in milliseconds.
struct Timings {
    std::vector<double> ms;

    void Add(double value) {
        ms.push_back(value);
    }
    double Mean() const {
        double total = 0.0;
        for (const double value : ms) {
            total += value;
        }
        return ms.empty() ? 0.0 : total / static_cast<double>(ms.size());
    }
    double Percentile(double fraction) const {
        if (ms.empty()) {
            return 0.0;
        }
        std::vector<double> sorted = ms;
        std::sort(sorted.begin(), sorted.end());
        const std::size_t index =
            std::min(sorted.size() - 1, static_cast<std::size_t>(fraction * sorted.size()));
        return sorted[index];
    }
    double Max() const {
        return ms.empty() ? 0.0 : *std::max_element(ms.begin(), ms.end());
    }
    void Print(const char* name) const {
        std::printf("  %-26s mean %7.3f  p50 %7.3f  p95 %7.3f  p99 %7.3f  max %7.3f ms\n", name, Mean(),
                    Percentile(0.50), Percentile(0.95), Percentile(0.99), Max());
    }
};

double Milliseconds(Clock::time_point from, Clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
}

// Kills every snake: from outside the step, or by a head beyond the border that the step finds.
void KillEveryone(snake::World& world, const Settings& settings, const std::vector<uint32_t>& players) {
    for (const uint32_t player : players) {
        if (!settings.kill_by_border) {
            world.Kill(player);
        } else if (const snake::Snake* snake = world.FindSnake(player)) {
            world.Teleport(player, snake::Vec2{world.GetRules().half_size + 0.5f, snake->head.z});
        }
    }
}

// The first pass: only the rules.
void MeasureRules(const Settings& settings) {
    const snake::GameOptions options = OptionsFor(settings);
    snake::World world(options.rules, options.seed);
    std::vector<Bot> bots;
    for (uint32_t player = 0; player < settings.players; ++player) {
        world.AddPlayer(player);
        bots.emplace_back(player);
    }
    std::vector<uint32_t> ids;
    for (uint32_t player = 0; player < settings.players; ++player) {
        ids.push_back(player);
    }
    Timings steps;
    double kill_step_ms = -1.0;
    uint64_t deaths = 0;
    uint64_t pieces = 0;
    const uint32_t total = settings.warmup + settings.ticks;
    for (uint32_t tick = 0; tick < total; ++tick) {
        for (uint32_t player = 0; player < settings.players; ++player) {
            const snake::Snake* snake = world.FindSnake(player);
            if (snake != nullptr) {
                world.SetTurn(player, bots[player].Decide(*snake, options.rules.half_size));
            }
        }
        const bool measured = tick >= settings.warmup;
        const bool kill_now = settings.kill_all_at >= 0 && measured &&
                              static_cast<int64_t>(tick - settings.warmup) == settings.kill_all_at;
        const Clock::time_point begin = Clock::now();
        if (kill_now) {
            KillEveryone(world, settings, ids);
        }
        world.Step(kTick);
        const double elapsed = Milliseconds(begin, Clock::now());
        const snake::Events events = world.TakeEvents();
        if (measured) {
            steps.Add(elapsed);
            deaths += events.died.size();
            for (const snake::Death& death : events.died) {
                pieces += death.pieces;
            }
            if (kill_now) {
                kill_step_ms = elapsed;
            }
        }
    }
    std::printf("rules only (World::Step, %u snakes):\n", settings.players);
    steps.Print("World::Step");
    std::printf("  deaths %llu, pieces of food left by deaths %llu, food now %zu, decayed %llu points\n",
                static_cast<unsigned long long>(deaths), static_cast<unsigned long long>(pieces),
                world.Foods().size(), static_cast<unsigned long long>(world.PointsDecayed()));
    if (kill_step_ms >= 0.0) {
        std::printf("  the step with every snake killed: %.3f ms\n", kill_step_ms);
    }
}

// The second pass: the whole server, with a simulated client for each bot.
void MeasureServer(const Settings& settings) {
    using namespace snake::test;
    const snake::GameOptions options = OptionsFor(settings);
    Arena arena(options, std::max<uint32_t>(settings.players, 1));
    std::vector<Bot> bots;
    for (uint32_t player = 0; player < settings.players; ++player) {
        arena.AddClient();
        bots.emplace_back(player);
    }
    arena.ConnectAll();
    const auto bots_play = [&] {
        for (std::size_t i = 0; i < arena.clients.size(); ++i) {
            const snake::Snake* snake = arena.GetWorld().FindSnake(arena.clients[i]->ConnectionId());
            if (snake != nullptr) {
                Arena::Steer(*arena.clients[i], bots[i].Decide(*snake, options.rules.half_size));
            }
        }
    };
    for (uint32_t tick = 0; tick < settings.warmup; ++tick) {
        bots_play();
        arena.Step();
    }
    Timings steps;
    uint64_t visible_total = 0;
    uint64_t visible_max = 0;
    uint64_t samples = 0;
    double kill_step_ms = -1.0;
    uint64_t kill_bytes = 0;
    int64_t kill_destroyed = 0;
    int64_t kill_created = 0;
    bool kill_measured = false;
    const uint64_t bytes_at_start = arena.network.Server().Stats().bytes_sent;
    for (uint32_t tick = 0; tick < settings.ticks; ++tick) {
        bots_play();
        const bool kill_now = settings.kill_all_at >= 0 && static_cast<int64_t>(tick) == settings.kill_all_at;
        std::size_t entities_before = 0;
        std::size_t food_before = 0;
        uint64_t bytes_before = 0;
        if (kill_now) {
            std::vector<uint32_t> ids;
            for (const auto& client : arena.clients) {
                ids.push_back(client->ConnectionId());
            }
            KillEveryone(arena.GetWorld(), settings, ids);
            entities_before = arena.game.HeadEntityCount() + arena.game.SegmentEntityCount();
            food_before = arena.game.FoodEntityCount();
            bytes_before = arena.network.Server().Stats().bytes_sent;
        }
        // The time of a tick is the host's: the clients and the network are the test's, not the server's.
        arena.network.Advance(++arena.now);
        for (const auto& client : arena.clients) {
            client->Poll();
        }
        const Clock::time_point begin = Clock::now();
        arena.host->Step();
        const double elapsed = Milliseconds(begin, Clock::now());
        steps.Add(elapsed);
        if (kill_now) {
            kill_measured = true;
            kill_step_ms = elapsed;
            kill_bytes = arena.network.Server().Stats().bytes_sent - bytes_before;
            kill_destroyed =
                static_cast<int64_t>(entities_before) -
                static_cast<int64_t>(arena.game.HeadEntityCount() + arena.game.SegmentEntityCount());
            kill_created =
                static_cast<int64_t>(arena.game.FoodEntityCount()) - static_cast<int64_t>(food_before);
        }
        for (const auto& client : arena.clients) {
            const uint64_t visible = client->VisibleCount();
            visible_total += visible;
            visible_max = std::max(visible_max, visible);
            ++samples;
        }
    }
    uint64_t overflow = 0;
    for (const auto& client : arena.clients) {
        overflow += arena.host->Replication().Relevancy().VisibleOverflow(client->ConnectionId());
    }
    const uint64_t bytes = arena.network.Server().Stats().bytes_sent - bytes_at_start;
    const double seconds = static_cast<double>(settings.ticks) * kTick;
    const double per_player_second =
        static_cast<double>(bytes) / static_cast<double>(settings.players) / seconds;
    std::printf("whole server (ServerHost::Step, %u clients):\n", settings.players);
    steps.Print("ServerHost::Step");
    std::printf("  headroom against the 33.3 ms tick: p99 %.1f ms, max %.1f ms\n",
                1000.0 / 30.0 - steps.Percentile(0.99), 1000.0 / 30.0 - steps.Max());
    std::printf("  sent: %.0f bytes a second to each player = %.1f kbps, %.1f bytes a tick\n",
                per_player_second, per_player_second * 8.0 / 1000.0, per_player_second * kTick);
    std::printf("  visible to a player: mean %.1f, max %llu; visible overflow %llu\n",
                samples == 0 ? 0.0 : static_cast<double>(visible_total) / static_cast<double>(samples),
                static_cast<unsigned long long>(visible_max), static_cast<unsigned long long>(overflow));
    std::printf("  entities: %zu heads, %zu segments, %zu pieces of food; match the world: %s\n",
                arena.game.HeadEntityCount(), arena.game.SegmentEntityCount(), arena.game.FoodEntityCount(),
                arena.game.EntitiesMatchWorld() ? "yes" : "NO");
    std::printf("  points of food that went over the limit: %llu\n",
                static_cast<unsigned long long>(arena.GetWorld().PointsDecayed()));
    std::printf("  protocol errors %llu\n",
                static_cast<unsigned long long>(arena.host->Replication().Stats().protocol_errors));
    if (kill_measured) {
        std::printf(
            "  the tick with every snake killed: %.3f ms, %llu bytes sent in it, %lld entities destroyed, "
            "%lld created (food)\n",
            kill_step_ms, static_cast<unsigned long long>(kill_bytes), static_cast<long long>(kill_destroyed),
            static_cast<long long>(kill_created));
    }
}

} // namespace

int main(int argc, char** argv) {
    Settings settings;
    if (!ParseSettings(argc, argv, &settings)) {
        return 2;
    }
    // Rules that cannot be played are refused here, with the words of the rules, and not with an exception
    // later.
    const std::string problem = OptionsFor(settings).rules.Validate();
    if (!problem.empty()) {
        std::fprintf(stderr, "snake_measure: %s\n", problem.c_str());
        return 2;
    }
    std::printf(
        "snake_measure: %u players, %u ticks after %u of warmup, score %u, half size %.0f m, seed %llu, "
        "max radius scale %.2f, max view scale %.2f, dropped food for %u ticks\n",
        settings.players, settings.ticks, settings.warmup, settings.score,
        static_cast<double>(settings.half_size), static_cast<unsigned long long>(settings.seed),
        static_cast<double>(settings.max_radius_scale), static_cast<double>(settings.max_view_scale),
        settings.dropped_ticks);
    MeasureRules(settings);
    MeasureServer(settings);
    return 0;
}
