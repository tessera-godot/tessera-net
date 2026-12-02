// SPDX-License-Identifier: Apache-2.0
// The server side of the snake game: a game for `ServerHost`, built the way server/example/example_game.hpp
// is. It asks the rules (`World`) what happens each tick, and makes the entities of the heads, the segments
// and the food follow, so that the replication layer can send them. The schema comes from schema.json.
#pragma once

#include "rules/input.hpp"
#include "rules/world.hpp"
#include "snake_schema.hpp"
#include "tessera/net/entity_table.hpp"
#include "tessera/net/replication/property_schema.hpp"
#include "tessera/net/spatial_grid.hpp"
#include "tessera/server/game_logic.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace snake {

struct GameOptions {
    Rules rules;
    uint64_t seed = 1;
    /// What a player is sent: an average per second and a peak over ten seconds, in kilobits. 0 for no limit.
    uint32_t rate_kbps = 256;
    uint32_t peak_kbps = 512;
    /// When above zero, the game asks the host to stop after this many ticks.
    uint64_t stop_after_ticks = 0;
};

class Game final : public tessera::server::IGameLogic {
public:
    /// How far a player sees, in meters: half the diagonal of a screen 46 m wide and 26 m high, plus what the
    /// observer may lag (`observer_tolerance`, 4 m) and what a snake moves in a fifth of a second.
    static constexpr float kViewRange = 32.0f;
    /// A thing that is in view stays in view this much further out.
    static constexpr float kViewMargin = 4.0f;
    /// The grid is flat, and a cell is about as wide as the range.
    static constexpr float kGridCell = 32.0f;
    static constexpr uint32_t kMaxVisible = 8192;
    /// The most a player is sent, as `GameOptions` has it to begin with.
    static constexpr uint32_t kRateKbps = 256;
    static constexpr uint32_t kPeakKbps = 512;
    /// A head wins over the rest when the budget is short.
    static constexpr uint8_t kHeadWeight = 4;
    /// The blip of a snake is a coarse dot that everybody sees, for the minimap and the scoreboard: it is
    /// rounded to this many meters (the step of its position in the schema), so that it changes only when the
    /// snake has moved a few meters.
    static constexpr float kBlipStep = 4.0f;
    static_assert(kBlipStep == schema::kBlipPositionStep);
    /// ...and the first thing to go when the budget is short.
    static constexpr uint8_t kBlipWeight = 1;

    explicit Game(GameOptions options = {});

    tessera::server::WorldSetup DescribeWorld() override;
    void OnStart(tessera::server::ServerContext& context) override;
    void OnTick(double dt_seconds) override;
    void OnPlayerConnected(tessera::net::ConnectionId player) override;
    void OnPlayerDisconnected(tessera::net::ConnectionId player) override;
    void OnPlayerInput(tessera::net::ConnectionId player, uint32_t sequence,
                       std::span<const uint8_t> bytes) override;
    void OnShutdown() override;

    /// The rules and what is in the world. Only after the host started the game.
    World& GetWorld() noexcept {
        return *world_;
    }

    /// How many entities there are of each kind (for tests and the measuring program).
    std::size_t HeadEntityCount() const noexcept;
    std::size_t SegmentEntityCount() const noexcept;
    std::size_t FoodEntityCount() const noexcept;
    /// One for each snake that is alive.
    std::size_t BlipEntityCount() const noexcept;
    /// True when the entities are exactly what the world says: one head and as many segments as the body for
    /// each snake, one piece of food for each piece, all in the same places, and nothing else.
    bool EntitiesMatchWorld() const;

private:
    // An entity of one of the tables, and where its columns are, so that the columns can be written each tick
    // without looking the entity up.
    struct Part {
        tessera::net::EntityId id = tessera::net::EntityId::Null();
        tessera::net::SlotLocation where{0, 0};
    };
    // The entities of one snake: the head, a blip, and a segment for each piece of the body.
    struct Entities {
        Part head;
        Part blip;
        std::vector<Part> segments;
    };
    // What a connection asked for in the callbacks, done at the start of the next tick.
    struct Command {
        enum class Kind : uint8_t { Join, Leave };
        Kind kind;
        PlayerId player;
    };

    void ApplyEvents();
    void CreateEntities(PlayerId player);
    void DestroyEntities(PlayerId player);
    void UpdateEntities();
    void CreateBlip(PlayerId player, const Snake& snake, Entities& entities);
    void CreateFood(const Food& food);
    void FadeFood(uint32_t id);
    void DestroyFood(uint32_t id);

    GameOptions options_;
    tessera::net::ReplicationSchema schema_;
    std::unique_ptr<World> world_;
    tessera::server::ServerContext* context_ = nullptr;
    std::unique_ptr<tessera::net::EntityTable<schema::HeadColumns>> heads_;
    std::unique_ptr<tessera::net::EntityTable<schema::SegmentColumns>> segments_;
    std::unique_ptr<tessera::net::EntityTable<schema::FoodColumns>> foods_;
    std::unique_ptr<tessera::net::EntityTable<schema::BlipColumns>> blips_;
    // Neither of these is walked in an order that matters to the game: the snakes by id for the sake of the
    // tests, the food by the grid and the tables.
    std::map<PlayerId, Entities> entities_;
    std::unordered_map<uint32_t, Part> food_parts_;
    std::vector<Command> commands_;
    std::map<PlayerId, Turn> turns_; // the last turn a player asked for, until the next tick uses it
    // The name each connection gave, packed as the rules do it. It stays for as long as the connection does,
    // through the deaths of the snake of the player.
    std::map<PlayerId, uint64_t> names_;
    std::vector<tessera::net::PendingMove> moves_;
    uint64_t ticks_ = 0;
};

} // namespace snake
