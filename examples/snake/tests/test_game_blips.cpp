// SPDX-License-Identifier: Apache-2.0
// The blip of each snake: the coarse dot that every player sees, wherever the snake is, and the name that
// comes with it.
#include "arena.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using namespace snake;
using namespace snake::test;
using tessera::net::ClientReplica;
using tessera::net::EntityId;

namespace {

uint64_t NameCode(const char* text) {
    return EncodeName(text).value_or(0);
}

// Puts the snake of the player where the test wants it, and waits for the clients to see it.
void Place(Arena& arena, PlayerId player, Vec2 head, float heading, uint32_t score) {
    arena.GetWorld().PlaceSnake(player, head, heading, score);
    arena.Step(4);
}

} // namespace

TESSERA_TEST(a_blip_follows_every_snake_in_steps_of_four_meters) {
    Arena arena;
    ClientReplica& a = arena.AddClient();
    ClientReplica& b = arena.AddClient();
    ClientReplica& c = arena.AddClient();
    arena.Join(a);
    arena.Join(b);
    arena.Join(c);
    const uint32_t a_id = a.ConnectionId();
    const uint32_t b_id = b.ConnectionId();
    const uint32_t c_id = c.ConnectionId();
    // A walks along x from -1 m, so its rounded place goes from 0 to 4 once, when it passes 2 m. It is placed
    // last, so that it has not gone far when the count starts.
    Place(arena, b_id, Vec2{-30.0f, 1.0f}, 0.0f, 3);
    Place(arena, c_id, Vec2{30.0f, 7.5f}, 0.0f, 0);
    Place(arena, a_id, Vec2{-1.0f, 0.0f}, 0.0f, 90);
    TESSERA_CHECK(arena.game.BlipEntityCount() == 3);
    const EntityId blip = arena.BlipOf(b, a_id);
    TESSERA_CHECK(!blip.IsNull());
    std::vector<double> seen;
    for (int i = 0; i < 30; ++i) {
        arena.Step();
        seen.push_back(arena.PositionOf(b, arena.BlipOf(b, a_id))[0]);
    }
    int changes = 0;
    for (std::size_t i = 1; i < seen.size(); ++i) {
        changes += seen[i] != seen[i - 1];
    }
    TESSERA_CHECK(changes == 1);                  // 6 m of walking, one step of the blip
    TESSERA_CHECK(arena.BlipOf(b, a_id) == blip); // the same entity all along
    TESSERA_CHECK(seen.front() == 0.0 && seen.back() == 4.0);
    // Every snake has its blip with the rounded place, the owner and the score.
    for (const PlayerId player : {a_id, b_id, c_id}) {
        const Snake* snake = arena.GetWorld().FindSnake(player);
        const EntityId found = arena.BlipOf(c, player);
        TESSERA_CHECK(snake != nullptr && !found.IsNull());
        const Position position = arena.PositionOf(c, found);
        TESSERA_CHECK(position[0] == std::round(snake->head.x / 4.0f) * 4.0f);
        TESSERA_CHECK(position[1] == 0.0 && position[2] == std::round(snake->head.z / 4.0f) * 4.0f);
        TESSERA_CHECK(arena.BlipScoreOf(c, found) == static_cast<int64_t>(snake->score));
    }
    TESSERA_CHECK(arena.BlipScoreOf(a, arena.BlipOf(a, a_id)) == 90);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
}

TESSERA_TEST(a_client_far_from_everyone_still_sees_every_blip) {
    Arena arena;
    ClientReplica& a = arena.AddClient();
    ClientReplica& b = arena.AddClient();
    arena.Join(a);
    arena.Join(b);
    const uint32_t a_id = a.ConnectionId();
    const uint32_t b_id = b.ConnectionId();
    Place(arena, a_id, Vec2{-75.0f, 0.0f}, 0.0f, 30);
    Place(arena, b_id, Vec2{75.0f, 0.0f}, 0.0f, 30);
    arena.Step(10);
    for (ClientReplica* client : {&a, &b}) {
        const uint32_t mine = client->ConnectionId();
        const uint32_t other = mine == a_id ? b_id : a_id;
        // Both blips, wherever they are...
        TESSERA_CHECK(arena.CountSeen(*client, schema::kBlipType) == 2);
        TESSERA_CHECK(!arena.BlipOf(*client, mine).IsNull() && !arena.BlipOf(*client, other).IsNull());
        // ...and nothing else of the snake that is 150 m away.
        TESSERA_CHECK(arena.CountSeen(*client, schema::kHeadType) == 1);
        TESSERA_CHECK(!arena.HeadOf(*client, mine).IsNull() && arena.HeadOf(*client, other).IsNull());
        TESSERA_CHECK(arena.SegmentsSeen(*client, other) == 0);
        TESSERA_CHECK(arena.host->Replication().Relevancy().VisibleOverflow(client->ConnectionId()) == 0);
    }
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
}

TESSERA_TEST(a_blip_carries_the_score_and_the_name) {
    Arena arena;
    ClientReplica& a = arena.AddClient();
    ClientReplica& b = arena.AddClient();
    arena.Join(a);
    arena.Join(b);
    const uint32_t a_id = a.ConnectionId();
    const uint32_t b_id = b.ConnectionId();
    Place(arena, a_id, Vec2{-75.0f, 0.0f}, 0.0f, 90);
    Place(arena, b_id, Vec2{75.0f, 0.0f}, 0.0f, 0);
    // Nobody has said a name yet.
    TESSERA_CHECK(arena.BlipScoreOf(b, arena.BlipOf(b, a_id)) == 90);
    TESSERA_CHECK(arena.BlipNameOf(b, arena.BlipOf(b, a_id)) == 0);
    Arena::SteerAndName(a, Turn::Straight, "Ana");
    arena.Step(4);
    // B is 150 m away and reads the name of A from the blip.
    const int64_t code = arena.BlipNameOf(b, arena.BlipOf(b, a_id));
    TESSERA_CHECK(code == static_cast<int64_t>(NameCode("Ana")));
    TESSERA_CHECK(DecodeName(static_cast<uint64_t>(code)) == "Ana");
    // The name of B is still nothing.
    TESSERA_CHECK(arena.BlipNameOf(a, arena.BlipOf(a, b_id)) == 0);
}

TESSERA_TEST(a_wrong_name_is_ignored_and_a_good_one_replaces_the_old) {
    Arena arena;
    ClientReplica& a = arena.AddClient();
    ClientReplica& b = arena.AddClient();
    arena.Join(a);
    arena.Join(b);
    const uint32_t a_id = a.ConnectionId();
    Place(arena, a_id, Vec2{-75.0f, 0.0f}, 0.0f, 0);
    Place(arena, b.ConnectionId(), Vec2{75.0f, 0.0f}, 0.0f, 0);
    // A name with a space in it is not a name, and the turn that came with it still counts.
    for (int i = 0; i < 5; ++i) {
        Arena::SteerAndName(a, Turn::Left, "a b");
        arena.Step();
    }
    TESSERA_CHECK(arena.BlipNameOf(b, arena.BlipOf(b, a_id)) == 0);
    TESSERA_CHECK(arena.GetWorld().FindSnake(a_id)->heading < -0.3f);
    // Too long, and bytes that are not characters.
    Arena::SteerAndName(a, Turn::Straight, "abcdefghijk");
    arena.Step(3);
    const std::vector<uint8_t> raw{0, kInputKindName, 0xC3, 0xA9};
    a.SendInput(raw);
    arena.Step(3);
    TESSERA_CHECK(arena.BlipNameOf(b, arena.BlipOf(b, a_id)) == 0);
    // A good name is kept, and a second good name replaces it.
    Arena::SteerAndName(a, Turn::Straight, "Bob_1");
    arena.Step(4);
    TESSERA_CHECK(arena.BlipNameOf(b, arena.BlipOf(b, a_id)) == static_cast<int64_t>(NameCode("Bob_1")));
    // A turn that comes with a good name counts as well.
    const float before = arena.GetWorld().FindSnake(a_id)->heading;
    for (int i = 0; i < 5; ++i) {
        Arena::SteerAndName(a, Turn::Right, "Zed");
        arena.Step();
    }
    TESSERA_CHECK(arena.GetWorld().FindSnake(a_id)->heading > before + 0.3f);
    arena.Step(3);
    TESSERA_CHECK(arena.BlipNameOf(b, arena.BlipOf(b, a_id)) == static_cast<int64_t>(NameCode("Zed")));
    // An input of one byte does not take the name away.
    Arena::Steer(a, Turn::Straight);
    arena.Step(4);
    TESSERA_CHECK(arena.BlipNameOf(b, arena.BlipOf(b, a_id)) == static_cast<int64_t>(NameCode("Zed")));
}

TESSERA_TEST(a_blip_goes_with_its_snake_and_the_name_stays_for_the_next) {
    Arena arena;
    ClientReplica& a = arena.AddClient();
    ClientReplica& b = arena.AddClient();
    arena.Join(a);
    arena.Join(b);
    const uint32_t a_id = a.ConnectionId();
    Place(arena, a_id, Vec2{-75.0f, 0.0f}, 0.0f, 0);
    Place(arena, b.ConnectionId(), Vec2{75.0f, 0.0f}, 0.0f, 0);
    Arena::SteerAndName(a, Turn::Straight, "Ana");
    arena.Step(4);
    const EntityId first = arena.BlipOf(b, a_id);
    TESSERA_CHECK(!first.IsNull());
    // The snake dies: the blip is gone for everybody.
    TESSERA_CHECK(arena.GetWorld().Kill(a_id));
    arena.Step(4);
    TESSERA_CHECK(arena.BlipOf(b, a_id).IsNull() && arena.BlipOf(a, a_id).IsNull());
    TESSERA_CHECK(arena.game.BlipEntityCount() == 1);
    // The next snake of the same connection has the same name.
    arena.Step(static_cast<int>(arena.GetWorld().GetRules().respawn_ticks));
    const EntityId second = arena.BlipOf(b, a_id);
    TESSERA_CHECK(!second.IsNull() && second != first);
    TESSERA_CHECK(arena.BlipNameOf(b, second) == static_cast<int64_t>(NameCode("Ana")));
    // The connection leaves: the blip goes, and so does the name.
    a.Disconnect();
    arena.Step(10);
    TESSERA_CHECK(arena.BlipOf(b, a_id).IsNull());
    TESSERA_CHECK(arena.game.BlipEntityCount() == 1);
    // A player that comes with the same number (this cannot happen with a real connection, which is never
    // numbered twice, but the game must not depend on it) does not inherit the name.
    arena.game.OnPlayerConnected(a_id);
    arena.Step(4);
    const EntityId third = arena.BlipOf(b, a_id);
    TESSERA_CHECK(!third.IsNull());
    TESSERA_CHECK(arena.BlipNameOf(b, third) == 0);
    TESSERA_CHECK(arena.game.EntitiesMatchWorld());
}

TESSERA_TEST(a_blip_score_agrees_with_the_head_score_for_a_viewer_that_is_far) {
    // The client works out how wide a snake is from the score on its blip (the segments do not know whose
    // size they are), so the blip has to keep up with the head. Here the snake eats a piece of 3 points every
    // tick, and a client 200 m away, which sees only the blip, is compared with the client of the snake,
    // which sees the head.
    Arena arena;
    ClientReplica& eater = arena.AddClient();
    ClientReplica& viewer = arena.AddClient();
    arena.Join(eater);
    arena.Join(viewer);
    const uint32_t eater_id = eater.ConnectionId();
    Place(arena, eater_id, Vec2{-100.0f, 0.0f}, 0.0f, 0);
    Place(arena, viewer.ConnectionId(), Vec2{100.0f, 0.0f}, 0.0f, 0);
    TESSERA_CHECK(arena.HeadOf(viewer, eater_id).IsNull()); // far away: only the blip is seen
    const EntityId head = arena.HeadOf(eater, eater_id);
    const EntityId blip = arena.BlipOf(viewer, eater_id);
    TESSERA_CHECK(!head.IsNull() && !blip.IsNull());
    std::vector<int64_t> head_scores;
    std::vector<int64_t> blip_scores;
    for (int tick = 0; tick < 30; ++tick) {
        arena.GetWorld().AddFood(arena.GetWorld().FindSnake(eater_id)->head, 3);
        arena.Step();
        head_scores.push_back(arena.ScoreOf(eater, head));
        blip_scores.push_back(arena.BlipScoreOf(viewer, blip));
    }
    // How many ticks the blip is behind: the smallest delay at which it shows what the head showed.
    int longest_delay = 0;
    for (std::size_t tick = 0; tick < blip_scores.size(); ++tick) {
        int delay = -1;
        for (int back = 0; back <= 5 && static_cast<int>(tick) - back >= 0; ++back) {
            if (head_scores[tick - static_cast<std::size_t>(back)] == blip_scores[tick]) {
                delay = back;
                break;
            }
        }
        TESSERA_CHECK(delay >= 0); // a score the head has never had would be a wrong one
        longest_delay = std::max(longest_delay, delay);
    }
    std::printf("  (the blip is at most %d tick(s) behind the head; the last score is %lld on both)\n",
                longest_delay, static_cast<long long>(blip_scores.back()));
    TESSERA_CHECK(longest_delay <= 1);
    // The last piece is eaten in the last step but not seen yet: what the server did takes a tick to arrive.
    TESSERA_CHECK(head_scores.back() >= 87);
    TESSERA_CHECK(blip_scores.back() == head_scores.back());
}
