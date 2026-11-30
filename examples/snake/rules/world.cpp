// SPDX-License-Identifier: Apache-2.0
#include "rules/world.hpp"

#include <bit>
#include <stdexcept>
#include <utility>

namespace snake {

namespace {

/// FNV-1a over the bytes of the numbers that are fed to it.
class Fnv {
public:
    void Add(uint64_t value) {
        for (int i = 0; i < 8; ++i) {
            hash_ ^= (value >> (8 * i)) & 0xFFu;
            hash_ *= 0x100000001B3ull;
        }
    }
    void Add(float value) {
        Add(static_cast<uint64_t>(std::bit_cast<uint32_t>(value)));
    }
    uint64_t Value() const noexcept {
        return hash_;
    }

private:
    uint64_t hash_ = 0xCBF29CE484222325ull;
};

} // namespace

World::World(const Rules& rules, uint64_t seed) : rules_(rules), rng_(seed) {
    const std::string problem = rules_.Validate();
    if (!problem.empty()) {
        throw std::invalid_argument(problem);
    }
    // The first food, in one go: x and z of one piece, then the next piece.
    foods_.reserve(rules_.food_target);
    events_.food_added.reserve(rules_.food_target);
    for (uint32_t i = 0; i < rules_.food_target; ++i) {
        const float x = rng_.Between(-rules_.half_size + 2.0f, rules_.half_size - 2.0f);
        const float z = rng_.Between(-rules_.half_size + 2.0f, rules_.half_size - 2.0f);
        AddFood(Vec2{x, z}, rules_.food_value);
        points_spawned_ += rules_.food_value;
    }
}

uint32_t World::AddFood(Vec2 position, uint32_t value) {
    const Food food{next_food_id_++, position, value};
    foods_.push_back(food);
    events_.food_added.push_back(food);
    return food.id;
}

Events World::TakeEvents() {
    Events taken = std::move(events_);
    events_ = Events{};
    return taken;
}

uint64_t World::Digest() const noexcept {
    Fnv hash;
    hash.Add(tick_);
    for (const Food& food : foods_) {
        hash.Add(static_cast<uint64_t>(food.id));
        hash.Add(food.position.x);
        hash.Add(food.position.z);
        hash.Add(static_cast<uint64_t>(food.value));
    }
    hash.Add(rng_.State());
    return hash.Value();
}

uint64_t World::TotalPoints() const noexcept {
    uint64_t total = 0;
    for (const Food& food : foods_) {
        total += food.value;
    }
    return total;
}

} // namespace snake
