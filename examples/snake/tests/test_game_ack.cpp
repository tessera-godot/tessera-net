// SPDX-License-Identifier: Apache-2.0
// The head of each player says which input the server last used: the number comes back to the client in the
// state it already gets.
#include "arena.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <vector>

using namespace snake;
using namespace snake::test;
using tessera::net::ClientReplica;
using tessera::net::EntityId;

TESSERA_TEST(ack_of_follows_the_table) {
    TESSERA_CHECK(Game::AckOf(0) == 0);
    TESSERA_CHECK(Game::AckOf(1) == 1);
    TESSERA_CHECK(Game::AckOf(2) == 2);
    TESSERA_CHECK(Game::AckOf(255) == 255);
    TESSERA_CHECK(Game::AckOf(256) == 1);
    TESSERA_CHECK(Game::AckOf(257) == 2);
    TESSERA_CHECK(Game::AckOf(510) == 255);
    TESSERA_CHECK(Game::AckOf(511) == 1);
    TESSERA_CHECK(Game::AckOf(4294967295u) == 255);
    // An input that was sent is never 0, which is kept for "nothing yet".
    bool never_zero = true;
    for (uint32_t sequence = 1; sequence <= 100000; ++sequence) {
        never_zero = never_zero && Game::AckOf(sequence) != 0;
    }
    TESSERA_CHECK(never_zero);
}

TESSERA_TEST(head_carries_the_last_used_input) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    const EntityId head = arena.Join(client);
    uint32_t last = 0;
    for (int i = 0; i < 5; ++i) {
        last = Arena::Steer(client, Turn::Right);
    }
    TESSERA_CHECK(last == 5);
    arena.Step(3);
    TESSERA_CHECK(arena.AckOf(client, head) == 5);
    TESSERA_CHECK(arena.AckOf(client, head) == Game::AckOf(last));
}

TESSERA_TEST(ack_moves_with_each_input) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    const EntityId head = arena.Join(client);
    std::vector<uint32_t> sent;
    int64_t previous = arena.AckOf(client, head);
    int changes = 0;
    for (int i = 0; i < 10; ++i) {
        sent.push_back(Arena::Steer(client, i % 2 == 0 ? Turn::Left : Turn::Right));
        arena.Step();
        const int64_t seen = arena.AckOf(client, head);
        // It is the number of one of the last inputs (or 0 at the start): an input is used by the next tick, and
        // what that tick writes is read by the client a step later.
        const bool recent = seen == 0 || seen == Game::AckOf(sent.back()) ||
                            (sent.size() >= 2 && seen == Game::AckOf(sent[sent.size() - 2])) ||
                            (sent.size() >= 3 && seen == Game::AckOf(sent[sent.size() - 3]));
        TESSERA_CHECK(recent);
        changes += seen != previous ? 1 : 0;
        previous = seen;
    }
    // Ten inputs, one for each tick: the number moved on at nearly every step, two steps behind.
    TESSERA_CHECK(changes >= 7);
    TESSERA_CHECK(previous >= 7);
}

TESSERA_TEST(ack_survives_a_new_snake) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    arena.Join(client);
    const uint32_t id = client.ConnectionId();
    arena.GetWorld().PlaceSnake(id, Vec2{0.0f, 0.0f}, 0.0f, 20);
    arena.Step(4);
    uint32_t last = 0;
    for (int i = 0; i < 3; ++i) {
        last = Arena::Steer(client, Turn::Left);
        arena.Step();
    }
    arena.Step(3);
    TESSERA_CHECK(last == 3);
    TESSERA_CHECK(arena.AckOf(client, arena.HeadOf(client, id)) == 3);
    TESSERA_CHECK(arena.GetWorld().Kill(id));
    arena.Step(5);
    TESSERA_CHECK(arena.HeadOf(client, id).IsNull());
    arena.Step(static_cast<int>(arena.GetWorld().GetRules().respawn_ticks));
    const EntityId new_head = arena.HeadOf(client, id);
    TESSERA_CHECK(!new_head.IsNull());
    // The new snake has not been given an input yet, and the number is the one of the player, not 0.
    TESSERA_CHECK(arena.AckOf(client, new_head) == 3);
    last = Arena::Steer(client, Turn::Right);
    arena.Step(3);
    TESSERA_CHECK(last == 4);
    TESSERA_CHECK(arena.AckOf(client, new_head) == 4);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
}

TESSERA_TEST(ack_is_per_player) {
    Arena arena;
    ClientReplica& a = arena.AddClient();
    ClientReplica& b = arena.AddClient();
    arena.ConnectAll();
    const uint32_t a_id = a.ConnectionId();
    const uint32_t b_id = b.ConnectionId();
    // Both stand where they see each other.
    arena.GetWorld().PlaceSnake(a_id, Vec2{0.0f, 0.0f}, 0.0f, 0);
    arena.GetWorld().PlaceSnake(b_id, Vec2{0.0f, 6.0f}, 0.0f, 0);
    arena.Step(4);
    uint32_t a_last = 0;
    uint32_t b_last = 0;
    for (int i = 0; i < 4; ++i) {
        a_last = Arena::Steer(a, Turn::Left);
    }
    for (int i = 0; i < 7; ++i) {
        b_last = Arena::Steer(b, Turn::Right);
    }
    arena.Step(3);
    TESSERA_CHECK(a_last == 4 && b_last == 7);
    TESSERA_CHECK(arena.AckOf(a, arena.HeadOf(a, a_id)) == 4);
    TESSERA_CHECK(arena.AckOf(b, arena.HeadOf(b, b_id)) == 7);
    // Each sees the number of the other on the head of the other.
    TESSERA_CHECK(arena.AckOf(a, arena.HeadOf(a, b_id)) == 7);
    TESSERA_CHECK(arena.AckOf(b, arena.HeadOf(b, a_id)) == 4);
}

TESSERA_TEST(ack_starts_at_zero) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    const EntityId head = arena.Join(client);
    TESSERA_CHECK(!head.IsNull());
    TESSERA_CHECK(arena.AckOf(client, head) == 0);
}

TESSERA_TEST(ack_counts_an_input_that_says_nothing) {
    Arena arena;
    ClientReplica& client = arena.AddClient();
    const EntityId head = arena.Join(client);
    Arena::Steer(client, Turn::Right);
    // An input with no bytes has no turn, and the server still used it.
    uint32_t last = 0;
    for (int i = 0; i < 2; ++i) {
        last = client.SendInput(std::span<const uint8_t>());
    }
    arena.Step(3);
    TESSERA_CHECK(last == 3);
    TESSERA_CHECK(arena.AckOf(client, head) == 3);
}

namespace {

// A player that sent `inputs` inputs and left, then a new connection that takes its number: what the head of
// the new one says. `leave_with_the_last_input` sends the last input and leaves before the next tick.
int64_t AckOfTheNextPlayer(bool leave_with_the_last_input) {
    Arena arena;
    ClientReplica& first = arena.AddClient();
    arena.Join(first);
    const uint32_t id = first.ConnectionId();
    for (int i = 0; i < 3; ++i) {
        Arena::Steer(first, Turn::Left);
        arena.Step();
    }
    arena.Step(3);
    if (leave_with_the_last_input) {
        Arena::Steer(first, Turn::Left);
    }
    first.Disconnect();
    arena.Step(10);
    ClientReplica& second = arena.AddClient();
    const EntityId head = arena.Join(second);
    if (second.ConnectionId() != id || head.IsNull()) {
        return -2; // the number was not reused: the test says nothing
    }
    return arena.AckOf(second, head);
}

} // namespace

TESSERA_TEST(a_connection_that_takes_a_number_again_starts_at_zero) {
    TESSERA_CHECK(AckOfTheNextPlayer(false) == 0);
}

TESSERA_TEST(an_input_that_comes_with_the_leaving_is_forgotten_too) {
    TESSERA_CHECK(AckOfTheNextPlayer(true) == 0);
}
