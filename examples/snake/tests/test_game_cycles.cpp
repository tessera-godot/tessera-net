// SPDX-License-Identifier: Apache-2.0
// The whole life of a snake on the server: eating, dying, coming back, leaving, and many players at once.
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

constexpr float kHalfPi = std::numbers::pi_v<float> / 2.0f;

// Puts the snake of the player where the test wants it, and waits for the clients to see it.
void Place(Arena& arena, PlayerId player, Vec2 head, float heading, uint32_t score) {
    arena.GetWorld().PlaceSnake(player, head, heading, score);
    arena.Step(4);
}

// Every client sends a turn picked by its own random numbers, each tick.
class Steering {
public:
    explicit Steering(std::size_t clients) {
        for (std::size_t i = 0; i < clients; ++i) {
            minds_.emplace_back(1000 + i);
        }
    }
    void Send(Arena& arena) {
        for (std::size_t i = 0; i < arena.clients.size() && i < minds_.size(); ++i) {
            const uint32_t pick = minds_[i].Below(10);
            Arena::Steer(*arena.clients[i],
                         pick == 0 ? Turn::Left : (pick == 1 ? Turn::Right : Turn::Straight));
        }
    }

private:
    std::vector<Rng> minds_;
};

} // namespace

TESSERA_TEST(eating_raises_the_score_and_grows_the_body_the_client_sees) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    arena.Join(client);
    const uint32_t id = client.ConnectionId();
    Place(arena, id, Vec2{0.0f, 0.0f}, 0.0f, 0);
    arena.GetWorld().AddFood(Vec2{3.0f, 0.0f}, 3);
    const EntityId head = arena.HeadOf(client, id);
    arena.Step(25);
    TESSERA_CHECK(arena.HeadOf(client, id) == head); // eating does not make a new head
    TESSERA_CHECK(arena.ScoreOf(client, head) == 3);
    TESSERA_CHECK(arena.SegmentsSeen(client, id) == 2);
    TESSERA_CHECK(arena.CountSeen(client, schema::kFoodType) == 0);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
}

TESSERA_TEST(dying_removes_the_entities_and_food_appears) {
    Arena arena;
    ClientReplica& a = arena.AddClient();
    ClientReplica& b = arena.AddClient();
    arena.Join(a);
    arena.Join(b);
    const uint32_t a_id = a.ConnectionId();
    const uint32_t b_id = b.ConnectionId();
    // A has 4 segments and 9 points; B is 10 m away and sees all of it.
    arena.GetWorld().PlaceSnake(a_id, Vec2{0.0f, 0.0f}, 0.0f, 9);
    arena.GetWorld().PlaceSnake(b_id, Vec2{0.0f, 10.0f}, kHalfPi, 0);
    arena.Step(6);
    TESSERA_CHECK(!arena.HeadOf(b, a_id).IsNull());
    TESSERA_CHECK(arena.SegmentsSeen(b, a_id) == 4);
    TESSERA_CHECK(arena.CountSeen(b, schema::kFoodType) == 0);
    TESSERA_CHECK(arena.GetWorld().Kill(a_id));
    arena.Step(4);
    TESSERA_CHECK(arena.HeadOf(b, a_id).IsNull());
    TESSERA_CHECK(arena.SegmentsSeen(b, a_id) == 0);
    TESSERA_CHECK(arena.CountSeen(b, schema::kFoodType) == 4); // 9 points in four pieces: 3, 2, 2, 2
    TESSERA_CHECK(arena.FoodValueSeen(b) == 9);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
}

TESSERA_TEST(the_player_comes_back_as_a_new_snake) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    arena.Join(client);
    const uint32_t id = client.ConnectionId();
    Place(arena, id, Vec2{0.0f, 0.0f}, 0.0f, 20);
    const EntityId old_head = arena.HeadOf(client, id);
    TESSERA_CHECK(!old_head.IsNull());
    TESSERA_CHECK(arena.GetWorld().Kill(id));
    arena.Step(5);
    TESSERA_CHECK(arena.HeadOf(client, id).IsNull());
    arena.Step(static_cast<int>(arena.GetWorld().GetRules().respawn_ticks));
    const EntityId new_head = arena.HeadOf(client, id);
    TESSERA_CHECK(!new_head.IsNull() && new_head != old_head);
    TESSERA_CHECK(arena.ScoreOf(client, new_head) == 0);
    TESSERA_CHECK(arena.SegmentsSeen(client, id) == 1);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
}

TESSERA_TEST(leaving_removes_the_entities_and_drops_the_food) {
    Arena arena;
    ClientReplica& a = arena.AddClient();
    ClientReplica& b = arena.AddClient();
    arena.Join(a);
    arena.Join(b);
    const uint32_t a_id = a.ConnectionId();
    const uint32_t b_id = b.ConnectionId();
    arena.GetWorld().PlaceSnake(a_id, Vec2{0.0f, 0.0f}, 0.0f, 9);
    arena.GetWorld().PlaceSnake(b_id, Vec2{0.0f, 10.0f}, kHalfPi, 0);
    arena.Step(6);
    TESSERA_CHECK(arena.game.HeadEntityCount() == 2);
    a.Disconnect();
    arena.Step(10);
    TESSERA_CHECK(arena.HeadOf(b, a_id).IsNull());
    TESSERA_CHECK(arena.SegmentsSeen(b, a_id) == 0);
    TESSERA_CHECK(arena.FoodValueSeen(b) == 9);
    TESSERA_CHECK(arena.game.HeadEntityCount() == 1);
    TESSERA_CHECK(arena.GetWorld().FindSnake(a_id) == nullptr && !arena.GetWorld().IsWaiting(a_id));
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
}

TESSERA_TEST(joining_and_leaving_in_the_same_tick_leaves_nothing_behind) {
    Arena arena;
    arena.Start();
    // A player that comes and goes before the tick that would have given it a snake.
    arena.game.OnPlayerConnected(5);
    arena.game.OnPlayerDisconnected(5);
    arena.Step(5);
    TESSERA_CHECK(arena.game.HeadEntityCount() == 0);
    TESSERA_CHECK(arena.game.SegmentEntityCount() == 0);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
    TESSERA_CHECK(arena.GetWorld().Players().empty());
    // A player that goes and comes back in the same tick (a connection number used again) starts over.
    arena.GetWorld().PlaceSnake(6, Vec2{0.0f, 0.0f}, 0.0f, 30);
    arena.Step(2);
    TESSERA_CHECK(arena.game.HeadEntityCount() == 1 && arena.game.SegmentEntityCount() == 11);
    arena.game.OnPlayerDisconnected(6);
    arena.game.OnPlayerConnected(6);
    arena.Step(3);
    TESSERA_CHECK(arena.game.HeadEntityCount() == 1 && arena.game.SegmentEntityCount() == 1);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
    // The food of the snake that went is lying around: 30 points in 11 pieces (3, 3, 3, 3, 3, 3, 3, 3, 2, 2,
    // 2).
    TESSERA_CHECK(arena.game.FoodEntityCount() == 11);
}

TESSERA_TEST(entities_match_the_world_after_many_ticks) {
    GameOptions options = QuietOptions();
    options.rules.food_target = 300;
    options.seed = 7;
    Arena arena(options, 16);
    for (int i = 0; i < 8; ++i) {
        arena.AddClient();
    }
    arena.ConnectAll();
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
    Steering steering(8);
    int mismatches = 0;
    for (int tick = 0; tick < 300; ++tick) {
        steering.Send(arena);
        arena.Step();
        mismatches += arena.game.EntitiesMatchWorld() ? 0 : 1;
    }
    TESSERA_CHECK(mismatches == 0);
    TESSERA_CHECK(arena.host->Replication().Stats().protocol_errors == 0);
    TESSERA_CHECK(arena.GetWorld().Players().size() == 8);
}

TESSERA_TEST(mass_death_in_one_tick_makes_the_capped_food) {
    {
        Arena arena(QuietOptions(), 32);
        for (int i = 0; i < 32; ++i) {
            arena.AddClient();
        }
        arena.ConnectAll();
        // 32 snakes of 21 segments on a grid 60 m apart, far from each other.
        for (uint32_t i = 0; i < 32; ++i) {
            const float x = -150.0f + 60.0f * static_cast<float>(i % 6);
            const float z = -150.0f + 60.0f * static_cast<float>(i / 6);
            arena.GetWorld().PlaceSnake(arena.clients[i]->ConnectionId(), Vec2{x, z}, 0.0f, 60);
        }
        arena.Step(6);
        TESSERA_CHECK(arena.game.HeadEntityCount() == 32);
        TESSERA_CHECK(arena.game.SegmentEntityCount() == 32 * 21);
        TESSERA_CHECK(arena.game.FoodEntityCount() == 0);
        for (uint32_t i = 0; i < 32; ++i) {
            arena.GetWorld().Kill(arena.clients[i]->ConnectionId());
        }
        arena.Step(1);
        TESSERA_CHECK(arena.game.FoodEntityCount() == 32 * 21);
        TESSERA_CHECK(arena.game.HeadEntityCount() == 0);
        TESSERA_CHECK(arena.game.SegmentEntityCount() == 0);
        TESSERA_CHECK(arena.game.EntitiesMatchWorld());
        arena.Step(4);
        std::uint64_t overflow = 0;
        for (const auto& client : arena.clients) {
            overflow += arena.host->Replication().Relevancy().VisibleOverflow(client->ConnectionId());
        }
        TESSERA_CHECK(overflow == 0);
    }
    {
        // A snake with 128 segments and 381 points leaves the most food one death can: 32 pieces.
        Arena arena;
        ClientReplica& client = arena.AddClient();
        arena.Join(client);
        Place(arena, client.ConnectionId(), Vec2{0.0f, 0.0f}, 0.0f, 381);
        TESSERA_CHECK(arena.game.SegmentEntityCount() == 128);
        arena.GetWorld().Kill(client.ConnectionId());
        arena.Step(2);
        TESSERA_CHECK(arena.game.FoodEntityCount() == 32);
        TESSERA_CHECK(arena.game.EntitiesMatchWorld());
    }
}

TESSERA_TEST(one_hundred_twenty_eight_players_play_for_a_while) {
    GameOptions options = QuietOptions();
    options.rules.food_target = 1000;
    options.seed = 9;
    Arena arena(options, 128);
    for (int i = 0; i < 128; ++i) {
        arena.AddClient();
    }
    arena.ConnectAll();
    TESSERA_CHECK(arena.host->Replication().ConnectionCount() == 128);
    Steering steering(128);
    for (int tick = 0; tick < 90; ++tick) {
        steering.Send(arena);
        arena.Step();
    }
    std::uint64_t overflow = 0;
    for (const auto& client : arena.clients) {
        overflow += arena.host->Replication().Relevancy().VisibleOverflow(client->ConnectionId());
    }
    TESSERA_CHECK(overflow == 0);
    TESSERA_CHECK(arena.host->Replication().Stats().protocol_errors == 0);
    TESSERA_CHECK(arena.GetWorld().Players().size() == 128);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
    // They all see themselves.
    int blind = 0;
    for (const auto& client : arena.clients) {
        const uint32_t id = client->ConnectionId();
        const bool alive = arena.GetWorld().FindSnake(id) != nullptr;
        blind += (alive && arena.HeadOf(*client, id).IsNull()) ? 1 : 0;
    }
    TESSERA_CHECK(blind == 0);
}

TESSERA_TEST(a_tick_rate_that_could_tunnel_is_refused_and_stop_after_stops) {
    {
        // 10 Hz is a step of 0.1 s: two bodies close in by 1.2 m, more than the distance that kills.
        Arena arena(QuietOptions(), 16, 10);
        bool refused = false;
        try {
            arena.host->Step();
        } catch (const std::invalid_argument&) {
            refused = true;
        }
        TESSERA_CHECK(refused);
    }
    {
        // A body with holes in it needs a shorter step, and 12 Hz is too slow for it.
        GameOptions options = QuietOptions();
        options.rules.spacing = 1.95f;
        Arena arena(options, 16, 12);
        bool refused = false;
        try {
            arena.host->Step();
        } catch (const std::invalid_argument&) {
            refused = true;
        }
        TESSERA_CHECK(refused);
    }
    {
        Arena arena(QuietOptions(), 16, 12); // the lowest that works
        arena.Step(2);
        TESSERA_CHECK(!arena.host->StopRequested());
    }
    {
        GameOptions options = QuietOptions();
        options.stop_after_ticks = 5;
        Arena arena(options);
        arena.Step(4);
        TESSERA_CHECK(!arena.host->StopRequested());
        arena.Step(1);
        TESSERA_CHECK(arena.host->StopRequested());
    }
}

TESSERA_TEST(food_cap_removes_the_entities_too) {
    GameOptions options = QuietOptions();
    options.rules.food_cap = 5;
    Arena arena(options);
    ClientReplica& client = arena.AddClient();
    arena.Join(client);
    Place(arena, client.ConnectionId(), Vec2{0.0f, 0.0f}, 2.0f * kHalfPi, 0);
    for (int i = 0; i < 12; ++i) {
        arena.GetWorld().AddFood(Vec2{static_cast<float>(i), 2.0f}, 1);
    }
    arena.Step(6);
    // Seven pieces went, and so did their entities; the client near them sees the five that stayed.
    TESSERA_CHECK(arena.GetWorld().Foods().size() == 5);
    TESSERA_CHECK(arena.game.FoodEntityCount() == 5);
    TESSERA_CHECK(arena.CountSeen(client, schema::kFoodType) == 5);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
}

TESSERA_TEST(a_coiled_snake_keeps_every_segment_moving_for_the_client) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    arena.Join(client);
    const uint32_t id = client.ConnectionId();
    Place(arena, id, Vec2{0.0f, 0.0f}, 0.0f, 60);
    auto positions = [&]() {
        std::vector<std::pair<uint64_t, Position>> found;
        client.ForEachEntity([&](EntityId entity, const uint32_t*) {
            if (entity.type() == schema::kSegmentType) {
                found.emplace_back(entity.raw(), arena.PositionOf(client, entity));
            }
        });
        return found;
    };
    for (int tick = 0; tick < 400; ++tick) {
        Arena::Steer(client, Turn::Right);
        arena.Step();
    }
    const auto before = positions();
    for (int tick = 0; tick < 60; ++tick) {
        Arena::Steer(client, Turn::Right);
        arena.Step();
    }
    const auto after = positions();
    TESSERA_CHECK(before.size() == 21 && after.size() == 21);
    std::size_t still = 0;
    for (std::size_t i = 0; i < before.size() && i < after.size(); ++i) {
        const double dx = before[i].second[0] - after[i].second[0];
        const double dz = before[i].second[2] - after[i].second[2];
        if (before[i].first == after[i].first && std::hypot(dx, dz) < 0.05) {
            ++still;
        }
    }
    // After two seconds of a circle of 2 m, no segment is where it was (a few may meet it again at a quarter
    // turn).
    TESSERA_CHECK(still <= 2);
}
