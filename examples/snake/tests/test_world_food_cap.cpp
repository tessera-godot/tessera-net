// SPDX-License-Identifier: Apache-2.0
// The limit on the food that lies in the world: the oldest pieces go first, and the points they held are
// counted.
#include "rules/world.hpp"
#include "test_support.hpp"
#include "world_support.hpp"

#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

using namespace snake;
using namespace snake::test;

namespace {

std::set<uint32_t> FoodIds(const World& world) {
    std::set<uint32_t> ids;
    for (const Food& food : world.Foods()) {
        ids.insert(food.id);
    }
    return ids;
}

} // namespace

TESSERA_TEST(food_cap_trims_the_oldest_pieces_first) {
    Rules rules = QuietRules();
    rules.food_cap = 4;
    World world(rules, 1);
    for (int i = 0; i < 10; ++i) {
        world.AddFood(Vec2{static_cast<float>(i), 50.0f}, 1);
    }
    world.TakeEvents();
    world.Step(kTick);
    TESSERA_CHECK((FoodIds(world) == std::set<uint32_t>{7, 8, 9, 10}));
    const Events events = world.TakeEvents();
    TESSERA_CHECK((events.food_removed == std::vector<uint32_t>{1, 2, 3, 4, 5, 6}));
    // The pieces that stay are still in the order they came.
    TESSERA_CHECK(world.Foods().size() == 4 && world.Foods().front().id == 7 &&
                  world.Foods().back().id == 10);
}

TESSERA_TEST(food_cap_counts_the_points_it_drops) {
    Rules rules = QuietRules();
    rules.food_cap = 2;
    World world(rules, 2);
    world.AddFood(Vec2{0.0f, 50.0f}, 1);
    world.AddFood(Vec2{5.0f, 50.0f}, 2);
    world.AddFood(Vec2{10.0f, 50.0f}, 3);
    TESSERA_CHECK(world.TotalPoints() == 6);
    world.Step(kTick);
    TESSERA_CHECK(world.Foods().size() == 2);
    TESSERA_CHECK(world.PointsDecayed() == 1);
    TESSERA_CHECK(world.TotalPoints() == 5);
    // A snake with 9 points that dies leaves four pieces; two of them are over the limit and go. Everything
    // the game made is somewhere: in the world, lost at the largest score, or decayed.
    World second(rules, 3);
    second.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 9);
    TESSERA_CHECK(second.TotalPoints() + second.PointsLost() + second.PointsDecayed() ==
                  second.PointsSpawned());
    TESSERA_CHECK(second.Kill(1));
    second.Step(kTick);
    TESSERA_CHECK(second.Foods().size() == 2);
    TESSERA_CHECK(second.PointsDecayed() > 0);
    TESSERA_CHECK(second.TotalPoints() + second.PointsLost() + second.PointsDecayed() ==
                  second.PointsSpawned());
}

TESSERA_TEST(food_below_the_cap_is_left_alone) {
    Rules rules = QuietRules();
    rules.food_cap = 10;
    World world(rules, 4);
    for (int i = 0; i < 10; ++i) {
        world.AddFood(Vec2{static_cast<float>(i), 50.0f}, 1);
    }
    world.TakeEvents();
    world.Step(kTick);
    TESSERA_CHECK(world.Foods().size() == 10);
    TESSERA_CHECK(world.PointsDecayed() == 0);
    TESSERA_CHECK(world.TakeEvents().food_removed.empty());
}

TESSERA_TEST(food_cap_applies_after_a_death_in_the_same_step) {
    Rules rules = QuietRules();
    rules.food_cap = 40;
    World world(rules, 5);
    for (int i = 0; i < 20; ++i) {
        world.AddFood(Vec2{static_cast<float>(i), 150.0f}, 1);
    }
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 96);
    world.TakeEvents();
    // The head goes beyond the border, so that the step itself kills the snake and drops its food.
    TESSERA_CHECK(world.Teleport(1, Vec2{250.0f, 0.0f}));
    world.Step(kTick);
    const Events events = world.TakeEvents();
    TESSERA_CHECK(events.died.size() == 1 && events.died[0].pieces == 32);
    // 20 + 32 pieces, 40 allowed: the 12 oldest go, and all of the pieces of the death stay.
    TESSERA_CHECK(world.Foods().size() == 40);
    std::set<uint32_t> expected;
    for (uint32_t id = 13; id <= 52; ++id) {
        expected.insert(id);
    }
    TESSERA_CHECK(FoodIds(world) == expected);
    TESSERA_CHECK(events.food_removed.size() == 12);
    TESSERA_CHECK(world.PointsDecayed() == 12);
}

TESSERA_TEST(rules_refuse_a_cap_below_the_target) {
    Rules rules;
    rules.food_cap = rules.food_target - 1;
    const std::string message = rules.Validate();
    TESSERA_CHECK(message.compare(0, 9, "food_cap:") == 0);
    rules.food_cap = rules.food_target;
    TESSERA_CHECK(rules.Validate().empty());
    rules.food_cap = UINT32_MAX;
    TESSERA_CHECK(rules.Validate().empty());
}
