// SPDX-License-Identifier: Apache-2.0
// The server side of the snake game: a game for `ServerHost`, built the way server/example/example_game.hpp
// is. It asks the rules (`World`) what happens each tick, and makes the entities of the heads, the segments
// and the food follow, so that the replication layer can send them. The schema comes from schema.json.
#pragma once

#include "rules/input.hpp"
#include "rules/world.hpp"
#include "server/tick_pace.hpp"
#include "snake_schema.hpp"
#include "tessera/net/entity_table.hpp"
#include "tessera/net/relevancy/relevancy_types.hpp"
#include "tessera/net/replication/property_schema.hpp"
#include "tessera/net/spatial_grid.hpp"
#include "tessera/server/game_logic.hpp"

#include <array>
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
    /// When above zero, the game writes a line about how fast its ticks run this often, in seconds.
    uint32_t pace_interval_seconds = 0;
};

class Game final : public tessera::server::IGameLogic {
public:
    /// The window of the camera of a snake that has not grown, in meters from the head to each side: 46 m
    /// wide and 26 m high. A snake that has grown sees a window that many times larger
    /// (`Rules::ViewScaleFor`).
    static constexpr float kWindowHalfWidth = 23.0f;
    static constexpr float kWindowHalfHeight = 13.0f;
    /// What an observer may lag behind its place before the relevancy engine looks again
    /// (`observer_tolerance`), and what a snake moves in a fifth of a second (6 m/s).
    static constexpr float kViewTolerance = 4.0f;
    static constexpr float kViewLag = 1.2f;
    /// How far a player sees, in meters: half the diagonal of a screen 46 m wide and 26 m high (26.4 m), plus
    /// what the observer may lag and what a snake moves in a fifth of a second.
    static constexpr float kViewRange = 32.0f;
    /// The distance from an observer to which everything is in view for sure, once the lag is taken away.
    static constexpr float kGuaranteedRange = kViewRange - kViewTolerance - kViewLag;
    /// The most observers a player has: the head, or four around it for a snake that has grown.
    static constexpr uint32_t kMaxObservers = 4;
    /// The places a player sees from.
    struct ViewObservers {
        std::array<tessera::net::Observer, kMaxObservers> items{};
        std::size_t count = 0;
    };
    /// Where a player with a snake whose head is at `head` and whose view is `view_scale` times the window
    /// sees from. Everything in that window is within `kGuaranteedRange` of one of the observers: one
    /// observer on the head while that is enough, and otherwise two or four, spread above and below and to
    /// the sides of the head.
    static ViewObservers ObserversFor(Vec2 head, float view_scale);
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

    /// What the head of a player carries to say which input the server last used: 1 to 255, going round, and
    /// 0 only before the first input. The number of an input is the one the client got when it sent it.
    static constexpr uint8_t AckOf(uint32_t sequence) noexcept {
        return sequence == 0 ? uint8_t{0} : static_cast<uint8_t>((sequence - 1) % 255 + 1);
    }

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

    uint8_t AckFor(PlayerId player) const;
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
    // The `AckOf` of the last input of each connection that came in since the last tick, and the one that is
    // on its head: the first is taken in at the start of a tick, so that the second only changes there.
    std::map<PlayerId, uint8_t> incoming_acks_;
    std::map<PlayerId, uint8_t> acks_;
    std::vector<tessera::net::PendingMove> moves_;
    uint64_t ticks_ = 0;
    std::optional<TickPace> pace_; // made when the game starts, once the tick rate is known
};

} // namespace snake
