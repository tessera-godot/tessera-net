// SPDX-License-Identifier: Apache-2.0
// Eating, scoring, growing, and the food the world makes again.
#include "rules/world.hpp"
#include "test_support.hpp"
#include "world_support.hpp"

#include <cstdint>
#include <vector>

using snake::Rules;
using snake::Snake;
using snake::Vec2;
using snake::World;
using snake::test::ExactRules;
using snake::test::kExactStep;

namespace {

// A world with one snake whose head is at the origin and looks along +x: it is at (1, 0) after one exact
// step.
World OneSnake(const Rules& rules, uint32_t score = 0) {
    World world(rules, 1);
    world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, score);
    world.TakeEvents();
    return world;
}

} // namespace

TESSERA_TEST(head_eats_food_inside_the_eat_distance) {
    World world = OneSnake(ExactRules());
    const uint32_t id = world.AddFood(Vec2{1.5f, 0.0f}, 1);
    world.TakeEvents();
    world.Step(kExactStep);
    const Snake* snake = world.FindSnake(1);
    TESSERA_CHECK(snake != nullptr && snake->head.x == 1.0f && snake->head.z == 0.0f);
    TESSERA_CHECK(world.Foods().empty());
    const snake::Events events = world.TakeEvents();
    TESSERA_CHECK(events.food_removed.size() == 1 && !events.food_removed.empty() &&
                  events.food_removed[0] == id);
}

TESSERA_TEST(food_just_outside_the_eat_distance_stays) {
    World world = OneSnake(ExactRules());
    world.AddFood(Vec2{1.8125f, 0.0f}, 1); // 0.8125 from the head, the distance is 0.75
    world.TakeEvents();
    world.Step(kExactStep);
    TESSERA_CHECK(world.Foods().size() == 1);
    TESSERA_CHECK(world.TakeEvents().food_removed.empty());
    TESSERA_CHECK(world.FindSnake(1) != nullptr && world.FindSnake(1)->score == 0);
}

TESSERA_TEST(food_at_exactly_the_eat_distance_is_eaten) {
    // Eating is "this close or closer" (<=), where dying is "closer than" (<): a head that is exactly at the
    // distance takes the food.
    World world = OneSnake(ExactRules());
    world.AddFood(Vec2{1.75f, 0.0f}, 1); // exactly 0.75 from the head
    world.Step(kExactStep);
    TESSERA_CHECK(world.Foods().empty());
    TESSERA_CHECK(world.FindSnake(1) != nullptr && world.FindSnake(1)->score == 1);
}

TESSERA_TEST(eating_adds_the_value_to_the_score) {
    for (const uint32_t value : {1u, 5u, 2048u}) {
        World world = OneSnake(ExactRules());
        world.AddFood(Vec2{1.0f, 0.0f}, value);
        world.Step(kExactStep);
        TESSERA_CHECK(world.FindSnake(1) != nullptr && world.FindSnake(1)->score == value);
        TESSERA_CHECK(world.TotalPoints() == value);
    }
}

TESSERA_TEST(the_body_grows_with_the_score) {
    World world = OneSnake(ExactRules());
    world.AddFood(Vec2{1.0f, 0.0f}, 3);
    world.Step(kExactStep);
    const Snake* snake = world.FindSnake(1);
    TESSERA_CHECK(snake != nullptr && snake->score == 3 && snake->body.size() == 2);
    if (snake != nullptr && snake->body.size() == 2) {
        // The new segment starts on top of the tail, and the body pulls it out as the head goes on.
        TESSERA_CHECK(snake->body[1].x == snake->body[0].x && snake->body[1].z == snake->body[0].z);
    }
    for (int i = 0; i < 3; ++i) {
        world.Step(kExactStep);
    }
    snake = world.FindSnake(1);
    TESSERA_CHECK(snake != nullptr && snake->body.size() == 2 && snake->body[1].x < snake->body[0].x);
}

TESSERA_TEST(two_foods_on_the_same_point_are_both_eaten) {
    World world = OneSnake(ExactRules());
    world.AddFood(Vec2{1.0f, 0.25f}, 2);
    world.AddFood(Vec2{1.0f, 0.25f}, 4);
    world.Step(kExactStep);
    TESSERA_CHECK(world.Foods().empty());
    TESSERA_CHECK(world.FindSnake(1) != nullptr && world.FindSnake(1)->score == 6);
    TESSERA_CHECK(world.TakeEvents().food_removed.size() == 2);
}

TESSERA_TEST(contested_food_goes_to_the_nearest_head) {
    // Two heads a meter apart, side by side, and a piece of food between them, within reach of both.
    for (const float z : {0.375f, 0.625f}) {
        World world(ExactRules(), 1);
        world.PlaceSnake(1, Vec2{0.0f, 0.0f}, 0.0f, 0);
        world.PlaceSnake(2, Vec2{0.0f, 1.0f}, 0.0f, 0);
        world.AddFood(Vec2{1.0f, z}, 1);
        world.Step(kExactStep);
        const Snake* first = world.FindSnake(1);
        const Snake* second = world.FindSnake(2);
        TESSERA_CHECK(first != nullptr && second != nullptr);
        if (first != nullptr && second != nullptr) {
            TESSERA_CHECK(first->score == (z < 0.5f ? 1u : 0u));
            TESSERA_CHECK(second->score == (z < 0.5f ? 0u : 1u));
        }
    }
}

TESSERA_TEST(contested_food_with_equal_distance_goes_to_the_lowest_id) {
    World world(ExactRules(), 1);
    // The higher id is placed first, and the food is exactly half way between the two heads.
    world.PlaceSnake(7, Vec2{0.0f, 0.0f}, 0.0f, 0);
    world.PlaceSnake(2, Vec2{0.0f, 1.0f}, 0.0f, 0);
    world.AddFood(Vec2{1.0f, 0.5f}, 1);
    world.Step(kExactStep);
    TESSERA_CHECK(world.FindSnake(2) != nullptr && world.FindSnake(2)->score == 1);
    TESSERA_CHECK(world.FindSnake(7) != nullptr && world.FindSnake(7)->score == 0);
}

TESSERA_TEST(score_saturates_at_the_maximum_and_counts_the_loss) {
    const Rules rules = ExactRules();
    World world = OneSnake(rules, rules.max_score - 2);
    world.AddFood(Vec2{1.0f, 0.0f}, 10);
    world.Step(kExactStep);
    TESSERA_CHECK(world.FindSnake(1) != nullptr && world.FindSnake(1)->score == rules.max_score);
    TESSERA_CHECK(world.PointsLost() == 8);
}

TESSERA_TEST(the_body_stops_growing_at_the_maximum) {
    World world = OneSnake(ExactRules(), 380);
    TESSERA_CHECK(world.FindSnake(1) != nullptr && world.FindSnake(1)->body.size() == 127);
    world.AddFood(Vec2{1.0f, 0.0f}, 100);
    world.Step(kExactStep);
    TESSERA_CHECK(world.FindSnake(1) != nullptr && world.FindSnake(1)->score == 480);
    TESSERA_CHECK(world.FindSnake(1) != nullptr && world.FindSnake(1)->body.size() == 128);
}

TESSERA_TEST(food_is_made_again_up_to_the_target) {
    Rules rules = ExactRules();
    rules.food_target = 5;
    World world(rules, 21);
    TESSERA_CHECK(world.Foods().size() == 5);
    // Three snakes, each a meter behind a piece of the first food, eat three pieces in one step.
    const std::vector<snake::Food> first(world.Foods().begin(), world.Foods().end());
    for (uint32_t i = 0; i < 3; ++i) {
        world.PlaceSnake(i + 1, Vec2{first[i].position.x - 1.0f, first[i].position.z}, 0.0f, 0);
    }
    const uint64_t spawned = world.PointsSpawned();
    world.TakeEvents();
    world.Step(kExactStep);
    const snake::Events events = world.TakeEvents();
    TESSERA_CHECK(events.food_removed.size() == 3);
    TESSERA_CHECK(events.food_added.size() == 3);
    TESSERA_CHECK(world.Foods().size() == 5);
    TESSERA_CHECK(world.PointsSpawned() == spawned + 3 * rules.food_value);
}

TESSERA_TEST(food_is_made_at_most_a_few_each_tick) {
    Rules rules = ExactRules();
    rules.food_target = 100;
    rules.food_spawn_per_tick = 4;
    rules.half_size = 1000.0f; // room for the snakes to go on without dying, which would leave food behind
    World world(rules, 22);
    // One snake a meter behind each piece of the first food: all of it is eaten in one step.
    const std::vector<snake::Food> first(world.Foods().begin(), world.Foods().end());
    for (uint32_t i = 0; i < 100; ++i) {
        world.PlaceSnake(i + 1, Vec2{first[i].position.x - 1.0f, first[i].position.z}, 0.0f, 0);
    }
    const uint64_t spawned = world.PointsSpawned();
    world.TakeEvents();
    world.Step(kExactStep);
    TESSERA_CHECK(world.TakeEvents().food_removed.size() == 100);
    TESSERA_CHECK(world.Foods().size() == 4);
    TESSERA_CHECK(world.PointsSpawned() == spawned + 4 * rules.food_value);
    for (int step = 2; step <= 24; ++step) {
        world.Step(kExactStep);
        TESSERA_CHECK(world.Foods().size() == static_cast<std::size_t>(4 * step));
    }
    world.Step(kExactStep);
    TESSERA_CHECK(world.Foods().size() == 100);
    world.Step(kExactStep);
    TESSERA_CHECK(world.Foods().size() == 100);
}
