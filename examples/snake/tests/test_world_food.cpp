// SPDX-License-Identifier: Apache-2.0
// The food that lies in the world, and the digest that tells two worlds apart.
#include "rules/world.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string>

using snake::Rules;
using snake::Vec2;
using snake::World;

TESSERA_TEST(world_starts_with_the_food_target) {
    const Rules rules;
    const World world(rules, 1);
    TESSERA_CHECK(world.Foods().size() == rules.food_target);
    TESSERA_CHECK(world.PointsSpawned() == static_cast<uint64_t>(rules.food_target) * rules.food_value);
    TESSERA_CHECK(world.TotalPoints() == world.PointsSpawned());
    TESSERA_CHECK(world.PointsLost() == 0);
    TESSERA_CHECK(world.TickCount() == 0);
}

TESSERA_TEST(world_food_is_inside_the_margins) {
    const Rules rules;
    const World world(rules, 2);
    const float limit = rules.half_size - 2.0f;
    bool inside = true;
    for (const snake::Food& food : world.Foods()) {
        inside = inside && std::fabs(food.position.x) <= limit && std::fabs(food.position.z) <= limit;
    }
    TESSERA_CHECK(inside);
}

TESSERA_TEST(world_food_ids_are_unique_and_rising) {
    const World world(Rules{}, 3);
    std::set<uint32_t> ids;
    uint32_t last = 0;
    bool rising = true;
    for (const snake::Food& food : world.Foods()) {
        rising = rising && food.id > last;
        last = food.id;
        ids.insert(food.id);
    }
    TESSERA_CHECK(rising);
    TESSERA_CHECK(ids.size() == world.Foods().size());
    TESSERA_CHECK(!ids.empty() && *ids.begin() == 1);
}

TESSERA_TEST(world_first_events_list_the_initial_food) {
    const Rules rules;
    World world(rules, 4);
    const snake::Events first = world.TakeEvents();
    TESSERA_CHECK(first.food_added.size() == rules.food_target);
    TESSERA_CHECK(first.food_removed.empty());
    const snake::Events second = world.TakeEvents();
    TESSERA_CHECK(second.food_added.empty());
    TESSERA_CHECK(second.food_removed.empty());
}

TESSERA_TEST(world_refuses_bad_rules) {
    Rules rules;
    rules.speed = 0.0f;
    std::string message;
    try {
        const World world(rules, 1);
    } catch (const std::invalid_argument& error) {
        message = error.what();
    }
    TESSERA_CHECK(message == rules.Validate());
    TESSERA_CHECK(!message.empty());
}

TESSERA_TEST(world_same_seed_same_digest) {
    const World a(Rules{}, 7);
    const World b(Rules{}, 7);
    TESSERA_CHECK(a.Digest() == b.Digest());
    TESSERA_CHECK(a.Digest() != 0);
}

TESSERA_TEST(world_different_seed_different_digest) {
    const World a(Rules{}, 7);
    const World b(Rules{}, 8);
    TESSERA_CHECK(a.Digest() != b.Digest());
}

TESSERA_TEST(world_add_food_gives_an_id_an_event_and_points) {
    Rules rules;
    rules.food_target = 10;
    World world(rules, 5);
    world.TakeEvents();
    const uint64_t points = world.TotalPoints();
    const uint64_t spawned = world.PointsSpawned();
    const uint32_t id = world.AddFood(Vec2{1.0f, 2.0f}, 5);
    TESSERA_CHECK(id != 0);
    TESSERA_CHECK(world.Foods().size() == 11);
    const snake::Events events = world.TakeEvents();
    TESSERA_CHECK(events.food_added.size() == 1);
    if (events.food_added.size() == 1) {
        TESSERA_CHECK(events.food_added[0].id == id);
        TESSERA_CHECK(events.food_added[0].value == 5);
        TESSERA_CHECK(events.food_added[0].position.x == 1.0f && events.food_added[0].position.z == 2.0f);
    }
    const auto same_id = [id](const snake::Food& food) { return food.id == id; };
    const bool unique = std::count_if(world.Foods().begin(), world.Foods().end(), same_id) == 1;
    TESSERA_CHECK(unique);
    TESSERA_CHECK(world.TotalPoints() == points + 5);
    TESSERA_CHECK(world.PointsSpawned() == spawned);
}

TESSERA_TEST(world_digest_changes_with_the_food) {
    Rules rules;
    rules.food_target = 0;
    World a(rules, 6);
    World b(rules, 6);
    TESSERA_CHECK(a.Digest() == b.Digest());
    a.AddFood(Vec2{1.0f, 2.0f}, 1);
    b.AddFood(Vec2{1.0f, 3.0f}, 1);
    TESSERA_CHECK(a.Digest() != b.Digest());
    World c(rules, 6);
    World d(rules, 6);
    c.AddFood(Vec2{1.0f, 2.0f}, 1);
    d.AddFood(Vec2{1.0f, 2.0f}, 2);
    TESSERA_CHECK(c.Digest() != d.Digest());
    d = World(rules, 6);
    d.AddFood(Vec2{1.0f, 2.0f}, 1);
    TESSERA_CHECK(c.Digest() == d.Digest());
}
