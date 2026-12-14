// SPDX-License-Identifier: Apache-2.0
// The snake game on a server with simulated players: the schema and its limits, what each player sees, and
// what the input does.
#include "arena.hpp"
#include "test_support.hpp"

#include <cmath>
#include <cstdint>
#include <numbers>
#include <stdexcept>
#include <vector>

using namespace snake;
using namespace snake::test;
using tessera::net::ClientReplica;
using tessera::net::EntityId;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kHalfPi = kPi / 2.0f;

bool Near(double a, double b, double tolerance) {
    return std::fabs(a - b) <= tolerance;
}

// Puts the snake of the player where the test wants it, and waits for the clients to see it.
void Place(Arena& arena, PlayerId player, Vec2 head, float heading, uint32_t score) {
    arena.GetWorld().PlaceSnake(player, head, heading, score);
    arena.Step(4);
}

} // namespace

TESSERA_TEST(schema_matches_the_rules_limits) {
    const Rules rules;
    // The world and the room around it fit in the range of the positions.
    TESSERA_CHECK(rules.half_size + 20.0f <= schema::kHeadPositionRange);
    TESSERA_CHECK(rules.half_size + 20.0f <= schema::kSegmentPositionRange);
    TESSERA_CHECK(rules.half_size + 20.0f <= schema::kFoodPositionRange);
    // The numbers of the rules fit in the columns of the schema.
    TESSERA_CHECK(static_cast<int64_t>(rules.max_score) <= schema::kHeadScoreMax);
    // (Numbers that are known when the code is compiled are checked then.)
    static_assert(static_cast<int64_t>(kMaxPlayerId) <= schema::kHeadOwnerMax);
    static_assert(static_cast<int64_t>(kMaxPlayerId) <= schema::kSegmentOwnerMax);
    const uint32_t biggest_piece =
        (rules.max_score + rules.max_food_per_death - 1) / rules.max_food_per_death;
    TESSERA_CHECK(static_cast<int64_t>(biggest_piece) <= schema::kFoodValueMax);
    TESSERA_CHECK(static_cast<int64_t>(rules.food_value) >= schema::kFoodValueMin);
    static_assert(schema::kHeadHeadingBits == 10);
    // A camera 46 m by 26 m, the lag of the observer and a fifth of a second of movement are inside the
    // range.
    const float lag = 4.0f + rules.speed * 0.2f;
    TESSERA_CHECK(std::hypot(23.0f, 13.0f) + lag <= Game::kViewRange);
}

TESSERA_TEST(schema_hash_is_the_one_written_down) {
    static_assert(schema::kSchemaHash == 0x5142b36e47b0d438ull);
    Game game;
    TESSERA_CHECK(game.DescribeWorld().schema->Hash() == schema::kSchemaHash);
}

TESSERA_TEST(the_head_has_no_property_for_the_ack) {
    Game game;
    const tessera::net::TypeSchema* head = game.DescribeWorld().schema->Find(schema::kHeadType);
    TESSERA_CHECK(head != nullptr && head->properties.size() == 4);
}

TESSERA_TEST(describe_world_sets_the_relevancy_the_grid_and_the_budget) {
    Game game;
    const tessera::server::WorldSetup setup = game.DescribeWorld();
    for (const uint32_t type : {schema::kHeadType, schema::kSegmentType, schema::kFoodType}) {
        const tessera::net::TypeRelevancy& relevancy = setup.relevancy.types[type];
        TESSERA_CHECK(relevancy.mode == tessera::net::RelevancyMode::Spatial);
        TESSERA_CHECK(relevancy.range == 32.0f && relevancy.hysteresis_margin == 4.0f);
    }
    TESSERA_CHECK(setup.grid.cell_x == 32.0f && setup.grid.cell_y == 1000.0f && setup.grid.cell_z == 32.0f);
    TESSERA_CHECK(setup.replication.max_visible_per_connection == 8192);
    TESSERA_CHECK(setup.replication.rate_kbps == 256 && setup.replication.peak_kbps == 512);
    TESSERA_CHECK(setup.replication.type_weight[schema::kHeadType] == 4);
    TESSERA_CHECK(setup.replication.type_weight[schema::kSegmentType] == 1);
    TESSERA_CHECK(setup.replication.type_weight[schema::kFoodType] == 1);
}

TESSERA_TEST(a_player_joins_and_sees_its_own_head) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    const EntityId head = arena.Join(client);
    TESSERA_CHECK(!head.IsNull());
    TESSERA_CHECK(arena.HeadOf(client, client.ConnectionId()) == head);
    TESSERA_CHECK(arena.ScoreOf(client, head) == 0);
    TESSERA_CHECK(arena.game.HeadEntityCount() == 1);
    TESSERA_CHECK(arena.game.SegmentEntityCount() == 1);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
    TESSERA_CHECK(arena.SegmentsSeen(client, client.ConnectionId()) == 1);
}

TESSERA_TEST(the_first_tick_after_joining_shows_the_new_snake) {
    // The callback that accepts a player only writes the player down; the entities come with the next tick.
    Arena arena;
    arena.Start();
    ClientReplica& client = arena.AddClient();
    int accepted_at = -1;
    for (int i = 0; i < 40 && accepted_at < 0; ++i) {
        arena.Step();
        if (arena.host->Replication().ConnectionCount() == 1) {
            accepted_at = i;
        }
    }
    TESSERA_CHECK(accepted_at >= 0);
    TESSERA_CHECK(arena.game.HeadEntityCount() == 0);
    arena.Step();
    TESSERA_CHECK(arena.game.HeadEntityCount() == 1);
    TESSERA_CHECK(client.ConnectionId() == 0);
}

TESSERA_TEST(an_input_turns_the_head_the_client_sees) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    arena.Join(client);
    const uint32_t id = client.ConnectionId();
    Place(arena, id, Vec2{0.0f, 0.0f}, 0.0f, 0);
    const EntityId head = arena.HeadOf(client, id);
    TESSERA_CHECK(!head.IsNull());
    for (int i = 0; i < 15; ++i) {
        Arena::Steer(client, Turn::Right);
        arena.Step();
    }
    const Snake* snake = arena.GetWorld().FindSnake(id);
    TESSERA_CHECK(snake != nullptr);
    if (snake == nullptr) {
        return;
    }
    // A turn is 0.1 rad a tick; the input takes a tick or two to arrive.
    TESSERA_CHECK(snake->heading > 1.2f && snake->heading <= 1.5f + 1e-3f);
    // What the client sees is the same, a tick or two later.
    const double seen = arena.HeadingOf(client, head);
    TESSERA_CHECK(Near(seen, snake->heading, 0.35));
    const Position position = arena.PositionOf(client, head);
    TESSERA_CHECK(Near(position[0], snake->head.x, 1.5) && Near(position[2], snake->head.z, 1.5));
    // The other way round.
    for (int i = 0; i < 15; ++i) {
        Arena::Steer(client, Turn::Left);
        arena.Step();
    }
    arena.Step(2);
    TESSERA_CHECK(arena.GetWorld().FindSnake(id)->heading < 0.3f);
}

TESSERA_TEST(bad_input_is_ignored) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    arena.Join(client);
    const uint32_t id = client.ConnectionId();
    Place(arena, id, Vec2{0.0f, 0.0f}, 0.0f, 0);
    const auto turn_after = [&](std::span<const uint8_t> bytes) {
        client.SendInput(bytes);
        arena.Step(2);
        return arena.GetWorld().FindSnake(id)->turn;
    };
    // An empty input says nothing: the turn stays what it was.
    TESSERA_CHECK(turn_after(std::span<const uint8_t>()) == Turn::Straight);
    const uint8_t minus_128 = 0x80;
    const uint8_t plus_127 = 0x7F;
    const uint8_t four[4] = {0x01, 0xFF, 0xFF, 0xFF};
    TESSERA_CHECK(turn_after(std::span<const uint8_t>(&minus_128, 1)) == Turn::Left);
    TESSERA_CHECK(turn_after(std::span<const uint8_t>()) == Turn::Left); // still what it was
    TESSERA_CHECK(turn_after(std::span<const uint8_t>(&plus_127, 1)) == Turn::Right);
    TESSERA_CHECK(turn_after(std::span<const uint8_t>(four, 4)) == Turn::Right); // only the first byte counts
    TESSERA_CHECK(arena.host->Replication().Stats().protocol_errors == 0);
}

TESSERA_TEST(food_inside_the_range_is_sent_and_outside_it_is_not) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    arena.Join(client);
    Place(arena, client.ConnectionId(), Vec2{0.0f, 0.0f}, 0.0f, 0);
    arena.GetWorld().AddFood(Vec2{0.0f, 20.0f}, 7);
    arena.GetWorld().AddFood(Vec2{0.0f, 60.0f}, 9);
    arena.Step(6);
    TESSERA_CHECK(arena.CountSeen(client, schema::kFoodType) == 1);
    TESSERA_CHECK(arena.FoodValueSeen(client) == 7);
    TESSERA_CHECK(arena.game.FoodEntityCount() == 2);
}

TESSERA_TEST(the_other_player_is_seen_when_near_and_not_when_far) {
    Arena arena;
    ClientReplica& a = arena.AddClient();
    ClientReplica& b = arena.AddClient();
    arena.Join(a);
    arena.Join(b);
    const uint32_t a_id = a.ConnectionId();
    const uint32_t b_id = b.ConnectionId();
    // 20 m apart, both going along z: each sees the head of the other.
    arena.GetWorld().PlaceSnake(a_id, Vec2{0.0f, 0.0f}, kHalfPi, 0);
    arena.GetWorld().PlaceSnake(b_id, Vec2{20.0f, 0.0f}, kHalfPi, 0);
    arena.Step(8);
    TESSERA_CHECK(!arena.HeadOf(a, b_id).IsNull() && !arena.HeadOf(b, a_id).IsNull());
    // 60 m apart: neither does.
    arena.GetWorld().PlaceSnake(b_id, Vec2{60.0f, 0.0f}, kHalfPi, 0);
    arena.Step(8);
    TESSERA_CHECK(arena.HeadOf(a, b_id).IsNull() && arena.HeadOf(b, a_id).IsNull());
    TESSERA_CHECK(!arena.HeadOf(a, a_id).IsNull() && !arena.HeadOf(b, b_id).IsNull());
    // B starts 34 m away, just out of range, and walks towards the line of A: it comes into view.
    arena.GetWorld().PlaceSnake(b_id, Vec2{34.0f, 0.0f}, kPi, 0);
    arena.Step(4);
    TESSERA_CHECK(arena.HeadOf(a, b_id).IsNull());
    arena.Step(40);
    TESSERA_CHECK(!arena.HeadOf(a, b_id).IsNull());
}

TESSERA_TEST(rules_that_do_not_fit_the_schema_are_refused) {
    const auto refused = [](const GameOptions& options) {
        try {
            Game game(options);
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    TESSERA_CHECK(!refused(GameOptions{}));
    GameOptions one_segment;
    one_segment.rules.max_segments =
        1; // a snake of 65,535 points could leave one piece worth more than 4,095
    TESSERA_CHECK(refused(one_segment));
    GameOptions big_world;
    big_world.rules.half_size = 300.0f; // beyond the range of the positions
    big_world.rules.spawn_margin = 24.0f;
    TESSERA_CHECK(refused(big_world));
    GameOptions bad_rules;
    bad_rules.rules.speed = 0.0f;
    TESSERA_CHECK(refused(bad_rules));
}
