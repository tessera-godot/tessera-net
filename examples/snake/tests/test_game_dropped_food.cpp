// SPDX-License-Identifier: Apache-2.0
// The food that a dead snake leaves, as the players see it: whose it was for a while, and then food like any
// other.
#include "arena.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

using namespace snake;
using namespace snake::test;
using tessera::net::ClientReplica;
using tessera::net::EntityId;

namespace {

constexpr float kHalfPi = std::numbers::pi_v<float> / 2.0f;

GameOptions ShortHighlightOptions(uint32_t ticks) {
    GameOptions options = QuietOptions();
    options.rules.dropped_food_ticks = ticks;
    return options;
}

// The pieces of food that `client` sees, in the order of their ids, each with its `dropped_by`.
std::vector<std::pair<EntityId, int64_t>> Pieces(const Arena& arena, const ClientReplica& client) {
    std::vector<std::pair<EntityId, int64_t>> pieces;
    for (const EntityId id : arena.FoodSeen(client)) {
        pieces.emplace_back(id, arena.DroppedByOf(client, id));
    }
    std::sort(pieces.begin(), pieces.end(),
              [](const auto& a, const auto& b) { return a.first.raw() < b.first.raw(); });
    return pieces;
}

} // namespace

TESSERA_TEST(a_dropped_piece_reaches_a_client_with_its_owner_and_then_fades) {
    Arena arena(ShortHighlightOptions(30));
    ClientReplica& a = arena.AddClient();
    ClientReplica& b = arena.AddClient();
    arena.Join(a);
    arena.Join(b);
    const uint32_t a_id = a.ConnectionId();
    const uint32_t b_id = b.ConnectionId();
    // A has 11 segments and 30 points, and B, 10 m away and going away from it, sees all of it.
    arena.GetWorld().PlaceSnake(a_id, Vec2{0.0f, 0.0f}, 0.0f, 30);
    arena.GetWorld().PlaceSnake(b_id, Vec2{0.0f, 10.0f}, kHalfPi, 0);
    arena.Step(6);
    TESSERA_CHECK(arena.CountSeen(b, schema::kFoodType) == 0);
    TESSERA_CHECK(arena.GetWorld().Kill(a_id));
    arena.Step(4);
    const auto marked = Pieces(arena, b);
    TESSERA_CHECK(marked.size() == 11);
    for (const auto& [id, dropped_by] : marked) {
        TESSERA_CHECK(dropped_by == static_cast<int64_t>(a_id) + 1);
    }
    TESSERA_CHECK(arena.FoodValueSeen(b) == 30);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
    // The highlight ends 30 ticks after the death: the same entities, the same points, no mark.
    arena.Step(30);
    const auto plain = Pieces(arena, b);
    TESSERA_CHECK(plain.size() == marked.size());
    for (std::size_t i = 0; i < plain.size() && i < marked.size(); ++i) {
        TESSERA_CHECK(plain[i].first == marked[i].first); // not destroyed and made again
        TESSERA_CHECK(plain[i].second == 0);
    }
    TESSERA_CHECK(arena.FoodValueSeen(b) == 30);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
}

TESSERA_TEST(a_client_that_arrives_late_sees_a_piece_as_it_is_now) {
    Arena arena(ShortHighlightOptions(120));
    ClientReplica& a = arena.AddClient();
    arena.Join(a);
    const uint32_t a_id = a.ConnectionId();
    arena.GetWorld().PlaceSnake(a_id, Vec2{0.0f, 0.0f}, 0.0f, 30);
    arena.Step(4);
    arena.GetWorld().Kill(a_id);
    arena.Step(2);
    // A second client comes while the pieces still stand out, and goes next to them.
    ClientReplica& b = arena.AddClient();
    arena.Join(b);
    arena.GetWorld().PlaceSnake(b.ConnectionId(), Vec2{-5.0f, 10.0f}, kHalfPi, 0);
    arena.Step(4);
    const auto during = Pieces(arena, b);
    TESSERA_CHECK(during.size() == 11);
    for (const auto& piece : during) {
        TESSERA_CHECK(piece.second == static_cast<int64_t>(a_id) + 1);
    }
    // A third one comes after the end of the highlight.
    arena.Step(130);
    ClientReplica& c = arena.AddClient();
    arena.Join(c);
    arena.GetWorld().PlaceSnake(c.ConnectionId(), Vec2{-5.0f, 10.0f}, kHalfPi, 0);
    arena.Step(4);
    const auto after = Pieces(arena, c);
    TESSERA_CHECK(after.size() == 11);
    for (const auto& piece : after) {
        TESSERA_CHECK(piece.second == 0);
    }
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
}

TESSERA_TEST(the_entities_match_the_world_while_pieces_fade) {
    Arena arena(ShortHighlightOptions(20));
    std::vector<ClientReplica*> clients;
    for (int i = 0; i < 3; ++i) {
        clients.push_back(&arena.AddClient());
    }
    for (ClientReplica* client : clients) {
        arena.Join(*client);
    }
    std::vector<uint32_t> ids;
    for (ClientReplica* client : clients) {
        ids.push_back(client->ConnectionId());
    }
    arena.GetWorld().PlaceSnake(ids[0], Vec2{0.0f, 0.0f}, 0.0f, 30);
    arena.GetWorld().PlaceSnake(ids[1], Vec2{0.0f, 10.0f}, kHalfPi, 12);
    arena.GetWorld().PlaceSnake(ids[2], Vec2{-20.0f, -10.0f}, -kHalfPi, 60);
    for (int tick = 0; tick < 50; ++tick) {
        if (tick == 5) {
            arena.GetWorld().Kill(ids[0]);
        } else if (tick == 15) {
            arena.GetWorld().Kill(ids[1]);
        } else if (tick == 25) {
            arena.GetWorld().Kill(ids[2]);
        }
        arena.Step();
        TESSERA_CHECK(arena.game.EntitiesMatchWorld());
    }
    // Every piece of the three has faded by now, and the world and the entities agree on that.
    for (const Food& food : arena.GetWorld().Foods()) {
        TESSERA_CHECK(food.dropped_by == 0 || food.fades_at > arena.GetWorld().TickCount());
    }
}
