// SPDX-License-Identifier: Apache-2.0
// Which input the server last used for a player comes back to the client in every state buffer, without the
// game writing anything for it: the client of the framework says it (`ConfirmedInputSequence`).
#include "arena.hpp"
#include "test_support.hpp"

#include <cstdint>

using namespace snake;
using namespace snake::test;
using tessera::net::ClientReplica;

TESSERA_TEST(the_client_sees_the_confirmed_input_of_the_snake) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    arena.Join(client);
    uint32_t last = 0;
    for (int i = 0; i < 5; ++i) {
        last = Arena::Steer(client, Turn::Right);
    }
    TESSERA_CHECK(last == 5);
    arena.Step(3);
    TESSERA_CHECK(client.ConfirmedInputSequence() == 5);
}

TESSERA_TEST(confirmation_is_per_player) {
    Arena arena;
    ClientReplica& a = arena.AddClient();
    ClientReplica& b = arena.AddClient();
    arena.ConnectAll();
    for (int i = 0; i < 4; ++i) {
        Arena::Steer(a, Turn::Left);
    }
    for (int i = 0; i < 7; ++i) {
        Arena::Steer(b, Turn::Right);
    }
    arena.Step(3);
    TESSERA_CHECK(a.ConfirmedInputSequence() == 4);
    TESSERA_CHECK(b.ConfirmedInputSequence() == 7);
}

TESSERA_TEST(confirmation_goes_on_when_the_snake_dies_and_is_born_again) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    arena.Join(client);
    const uint32_t id = client.ConnectionId();
    arena.GetWorld().PlaceSnake(id, Vec2{0.0f, 0.0f}, 0.0f, 20);
    arena.Step(4);
    for (int i = 0; i < 3; ++i) {
        Arena::Steer(client, Turn::Left);
        arena.Step();
    }
    arena.Step(3);
    TESSERA_CHECK(client.ConfirmedInputSequence() == 3);
    TESSERA_CHECK(arena.GetWorld().Kill(id));
    arena.Step(5);
    arena.Step(static_cast<int>(arena.GetWorld().GetRules().respawn_ticks));
    TESSERA_CHECK(!arena.HeadOf(client, id).IsNull());
    const uint32_t last = Arena::Steer(client, Turn::Right);
    arena.Step(3);
    TESSERA_CHECK(last == 4);
    TESSERA_CHECK(client.ConfirmedInputSequence() == 4); // it goes on counting; it does not go back to 0
}
