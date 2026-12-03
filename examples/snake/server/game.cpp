// SPDX-License-Identifier: Apache-2.0
#include "server/game.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

namespace snake {

namespace {

using tessera::net::EntityId;

// Makes an entity in a table with its position, and tells the grid and the relevancy engine. A part with a
// null id comes back when the table is full.
template <class Table>
auto CreateIn(Table& table, tessera::server::ServerContext& context, Vec2 position, EntityId* id,
              tessera::net::SlotLocation* where) -> bool {
    *id = table.Create();
    if (id->IsNull()) {
        context.log.Warn("snake game: a table of entities is full");
        return false;
    }
    const auto found = table.Find(*id);
    *where = tessera::net::SlotLocation{found->page, found->slot};
    auto& columns = table.Columns(found->page);
    columns.position_x[found->slot] = position.x;
    columns.position_y[found->slot] = 0.0f;
    columns.position_z[found->slot] = position.z;
    table.MarkDirty(*id);
    context.grid.Insert(*id, position.x, 0.0f, position.z);
    context.replication.Relevancy().OnEntityCreated(*id);
    return true;
}

// Takes an entity out of the world in the order the engines need: out of the grid, then out of the table,
// then the news to the relevancy engine.
template <class Table> void DestroyIn(Table& table, tessera::server::ServerContext& context, EntityId id) {
    context.grid.Remove(id);
    table.Destroy(id);
    context.replication.Relevancy().OnEntityDestroyed(id);
}

// The blip is not in the grid, because everybody sees it wherever it is: it only has to be told to the
// relevancy engine. Its position is rounded to the step of the blip.
float RoundToStep(float meters) {
    return std::round(meters / Game::kBlipStep) * Game::kBlipStep;
}

} // namespace

Game::Game(GameOptions options) : options_(std::move(options)) {
    std::string error;
    if (!schema::AddGeneratedTypes(schema_, &error)) {
        throw std::logic_error("snake game: the schema does not build: " + error);
    }
    // What the rules can make has to fit in the columns of the schema, or the numbers would be cut on the way
    // out.
    const Rules& rules = options_.rules;
    const std::string problem = rules.Validate();
    if (!problem.empty()) {
        throw std::invalid_argument("snake game: " + problem);
    }
    const uint32_t pieces = std::max<uint32_t>(1, std::min(rules.max_segments, rules.max_food_per_death));
    const uint64_t biggest_piece = (static_cast<uint64_t>(rules.max_score) + pieces - 1) / pieces;
    if (static_cast<int64_t>(rules.max_score) > schema::kHeadScoreMax) {
        throw std::invalid_argument("snake game: max_score does not fit in the score of the schema");
    }
    if (static_cast<int64_t>(biggest_piece) > schema::kFoodValueMax ||
        static_cast<int64_t>(rules.food_value) > schema::kFoodValueMax) {
        throw std::invalid_argument(
            "snake game: a piece of food of a dead snake could be worth more than the value of "
            "the schema holds (raise max_food_per_death or lower max_score)");
    }
    static_assert(schema::kBlipNameMax >= static_cast<int64_t>((uint64_t{1} << (6 * kNameMaxChars)) - 1),
                  "the name of a blip has to hold ten characters of six bits");
    // The piece of food of a dead snake says whose it was with the owner plus one.
    static_assert(schema::kFoodDroppedByMax >= static_cast<int64_t>(kMaxPlayerId) + 1,
                  "the owner of a piece of food, plus one, has to fit in the column of the schema");
    if (static_cast<double>(rules.half_size) + 20.0 > static_cast<double>(schema::kHeadPositionRange)) {
        throw std::invalid_argument(
            "snake game: the world does not fit in the range of the positions of the schema");
    }
}

Game::ViewObservers Game::ObserversFor(Vec2 head, float view_scale) {
    ViewObservers view;
    const float half_width = kWindowHalfWidth * view_scale;
    const float half_height = kWindowHalfHeight * view_scale;
    // One observer on the head is enough while the corner of the window is within the guaranteed range of it.
    if (std::hypot(half_width, half_height) <= kGuaranteedRange) {
        view.items[0] = tessera::net::Observer{head.x, 0.0f, head.z};
        view.count = 1;
        return view;
    }
    // Otherwise they stand above and below the head, and to its sides as far as it takes for the corner of
    // the window to be exactly at the guaranteed range of the nearest one (and not at all to the sides when
    // the window is tall but narrow enough that above and below is all it needs).
    const float up = half_height * 0.5f;
    const float side = std::max(0.0f, half_width - std::sqrt(kGuaranteedRange * kGuaranteedRange - up * up));
    const std::size_t columns = side > 0.0f ? 2 : 1;
    for (const float dz : {-up, up}) {
        for (std::size_t column = 0; column < columns; ++column) {
            const float dx = columns == 1 ? 0.0f : (column == 0 ? -side : side);
            view.items[view.count++] = tessera::net::Observer{head.x + dx, 0.0f, head.z + dz};
        }
    }
    return view;
}

tessera::server::WorldSetup Game::DescribeWorld() {
    tessera::server::WorldSetup setup;
    setup.schema = &schema_;
    // Everybody sees what is near their own head: the head and the body of the other snakes, and the food.
    for (const uint32_t type : {schema::kHeadType, schema::kSegmentType, schema::kFoodType}) {
        setup.relevancy.types[type] =
            tessera::net::TypeRelevancy{tessera::net::RelevancyMode::Spatial, kViewRange, kViewMargin};
    }
    // A snake that has grown sees from up to four places around its head (see `ObserversFor`): the engine
    // allows them, and it lets a player lag behind its observers by this much before it looks again.
    setup.relevancy.max_observers_per_connection = kMaxObservers;
    setup.relevancy.observer_tolerance = kViewTolerance;
    // The world is flat: the cells are as wide as the range, and so tall that there is one layer.
    setup.grid = tessera::net::GridConfig{kGridCell, 1000.0f, kGridCell};
    setup.replication.max_visible_per_connection = kMaxVisible;
    // What a player is sent each second, and what wins when that is not enough: the heads.
    setup.replication.rate_kbps = options_.rate_kbps;
    setup.replication.peak_kbps = options_.peak_kbps;
    setup.replication.type_weight[schema::kHeadType] = kHeadWeight;
    // Everybody sees every blip, where it is, so the blip does not use the grid (its entity is never put in
    // it): the minimap shows the whole world, and so does the scoreboard.
    setup.relevancy.types[schema::kBlipType] =
        tessera::net::TypeRelevancy{tessera::net::RelevancyMode::AlwaysRelevant, 0.0f, 0.0f};
    setup.replication.type_weight[schema::kBlipType] = kBlipWeight;
    return setup;
}

void Game::OnStart(tessera::server::ServerContext& context) {
    // A head moves 2 * speed * dt closer to a segment each tick, which has to stay under the distance that
    // kills, or a head could jump over a body without ever being near enough to a segment.
    const double dt = 1.0 / static_cast<double>(context.tick_rate_hz);
    if (dt > static_cast<double>(options_.rules.MaxSafeStep()) * (1.0 + 1e-6)) {
        throw std::invalid_argument("snake game: the tick rate is too low for these rules (" +
                                    std::to_string(context.tick_rate_hz) +
                                    " Hz; a head could jump over a body)");
    }
    context_ = &context;
    pace_.emplace(dt);
    world_ = std::make_unique<World>(options_.rules, options_.seed);
    heads_ = schema::MakeHeadTable(context.shard_id);
    segments_ = schema::MakeSegmentTable(context.shard_id);
    foods_ = schema::MakeFoodTable(context.shard_id);
    blips_ = schema::MakeBlipTable(context.shard_id);
    // The first food, which the world made when it was built.
    ApplyEvents();
    context.log.Info("snake game: " + std::to_string(foods_->AliveCount()) + " pieces of food");
}

void Game::OnTick(double dt_seconds) {
    // 1. What the callbacks queued: players that came and went. The entities are made and removed in this
    // function (the ones of the snakes that were born or died, after the step of the world below) and never
    // in a callback.
    const TickPace::Clock::time_point started = TickPace::Clock::now(); // for the line about the pace
    for (const Command& command : commands_) {
        if (command.kind == Command::Kind::Join) {
            world_->AddPlayer(command.player);
        } else {
            world_->RemovePlayer(command.player);
            turns_.erase(command.player);
            names_.erase(command.player);
            incoming_acks_.erase(command.player);
            acks_.erase(command.player);
        }
    }
    commands_.clear();
    // 2. The turns that came in since the last tick.
    for (const auto& [player, turn] : turns_) {
        world_->SetTurn(player, turn);
    }
    turns_.clear();
    for (const auto& [player, ack] : incoming_acks_) {
        acks_[player] = ack;
    }
    incoming_acks_.clear();
    // 3. The rules.
    world_->Step(dt_seconds);
    // 4 and 5. The entities follow the world.
    ApplyEvents();
    UpdateEntities();
    // 6. Quantize what changed, so that the network phase can send it.
    context_->replication.Refresh(*heads_);
    context_->replication.Refresh(*segments_);
    context_->replication.Refresh(*foods_);
    context_->replication.Refresh(*blips_);
    // 7.
    ++ticks_;
    if (options_.stop_after_ticks > 0 && ticks_ >= options_.stop_after_ticks) {
        context_->request_stop();
    }
    // The time this tick took, and the line about the pace when it is due.
    const TickPace::Clock::time_point ended = TickPace::Clock::now();
    pace_->Record(started, ended);
    if (const std::optional<std::string> line =
            pace_->TakeLine(ended, std::chrono::seconds(options_.pace_interval_seconds))) {
        context_->log.Info(*line);
    }
}

void Game::OnPlayerConnected(tessera::net::ConnectionId player) {
    commands_.push_back(Command{Command::Kind::Join, player});
}

void Game::OnPlayerDisconnected(tessera::net::ConnectionId player) {
    commands_.push_back(Command{Command::Kind::Leave, player});
}

void Game::OnPlayerInput(tessera::net::ConnectionId player, uint32_t sequence,
                         std::span<const uint8_t> bytes) {
    // The host calls this once for each new input, in order: the head tells the client which one was the
    // last, whatever the bytes say.
    incoming_acks_[player] = AckOf(sequence);
    // The bytes come from the client: an input that says nothing is ignored, and any other first byte is a
    // turn...
    if (const std::optional<Turn> turn = TurnFromInput(bytes)) {
        turns_[player] = *turn;
    }
    // ...and a name that is not one is ignored, whatever else the input says.
    if (const std::optional<uint64_t> name = NameFromInput(bytes)) {
        names_[player] = *name;
    }
}

void Game::OnShutdown() {
    if (context_ != nullptr) {
        context_->log.Info("snake game stopped");
    }
}

void Game::ApplyEvents() {
    const Events events = world_->TakeEvents();
    // Snakes that were born again (or put somewhere by a test) and snakes that died lose their old
    // entities...
    for (const PlayerId player : events.born) {
        DestroyEntities(player);
    }
    for (const Death& death : events.died) {
        DestroyEntities(death.owner);
    }
    // ...and the ones that are alive get new ones.
    for (const PlayerId player : events.born) {
        if (world_->FindSnake(player) != nullptr && !entities_.contains(player)) {
            CreateEntities(player);
        }
    }
    // Food: new pieces first, so that a piece that was made and eaten between two ticks comes and goes.
    for (const Food& food : events.food_added) {
        CreateFood(food);
    }
    // ...then the pieces that stopped standing out, and last the pieces that went.
    for (const uint32_t id : events.food_faded) {
        FadeFood(id);
    }
    for (const uint32_t id : events.food_removed) {
        DestroyFood(id);
    }
}

void Game::CreateEntities(PlayerId player) {
    const Snake* snake = world_->FindSnake(player);
    Entities created;
    if (!CreateIn(*heads_, *context_, snake->head, &created.head.id, &created.head.where)) {
        return;
    }
    auto& head = heads_->Columns(created.head.where.page);
    head.heading[created.head.where.slot] = snake->heading;
    head.owner[created.head.where.slot] = static_cast<uint16_t>(player);
    head.score[created.head.where.slot] = static_cast<uint16_t>(snake->score);
    // A snake that is born again keeps the number of the last input of its player.
    head.ack[created.head.where.slot] = AckFor(player);
    CreateBlip(player, *snake, created);
    entities_.emplace(player, std::move(created));
    // The segments come in UpdateEntities, which makes as many as the body has.
}

void Game::CreateBlip(PlayerId player, const Snake& snake, Entities& entities) {
    Part& part = entities.blip;
    part.id = blips_->Create();
    if (part.id.IsNull()) {
        context_->log.Warn("snake game: a table of entities is full");
        return;
    }
    const auto found = blips_->Find(part.id);
    part.where = tessera::net::SlotLocation{found->page, found->slot};
    auto& columns = blips_->Columns(found->page);
    columns.position_x[found->slot] = RoundToStep(snake.head.x);
    columns.position_y[found->slot] = 0.0f;
    columns.position_z[found->slot] = RoundToStep(snake.head.z);
    columns.owner[found->slot] = static_cast<uint16_t>(player);
    columns.score[found->slot] = static_cast<uint16_t>(snake.score);
    const auto name = names_.find(player);
    columns.name[found->slot] = name == names_.end() ? 0 : name->second;
    blips_->MarkDirty(part.id);
    context_->replication.Relevancy().OnEntityCreated(part.id);
}

void Game::DestroyEntities(PlayerId player) {
    const auto found = entities_.find(player);
    if (found == entities_.end()) {
        return;
    }
    for (const Part& part : found->second.segments) {
        DestroyIn(*segments_, *context_, part.id);
    }
    DestroyIn(*heads_, *context_, found->second.head.id);
    if (!found->second.blip.id.IsNull()) {
        blips_->Destroy(found->second.blip.id);
        context_->replication.Relevancy().OnEntityDestroyed(found->second.blip.id);
    }
    entities_.erase(found);
}

void Game::CreateFood(const Food& food) {
    Part part;
    if (!CreateIn(*foods_, *context_, food.position, &part.id, &part.where)) {
        return;
    }
    const uint32_t value = std::min<uint32_t>(food.value, static_cast<uint32_t>(schema::kFoodValueMax));
    auto& columns = foods_->Columns(part.where.page);
    columns.value[part.where.slot] = static_cast<uint16_t>(value);
    columns.dropped_by[part.where.slot] = food.dropped_by;
    food_parts_.emplace(food.id, part);
}

void Game::FadeFood(uint32_t id) {
    const auto found = food_parts_.find(id);
    if (found == food_parts_.end()) {
        return; // it is gone already
    }
    foods_->Columns(found->second.where.page).dropped_by[found->second.where.slot] = 0;
    foods_->MarkDirty(found->second.id);
}

void Game::DestroyFood(uint32_t id) {
    const auto found = food_parts_.find(id);
    if (found == food_parts_.end()) {
        return;
    }
    DestroyIn(*foods_, *context_, found->second.id);
    food_parts_.erase(found);
}

void Game::UpdateEntities() {
    moves_.clear();
    for (auto& [player, entities] : entities_) {
        const Snake* snake = world_->FindSnake(player);
        if (snake == nullptr) {
            continue; // cannot be: the entities of a snake that died were taken away with the events
        }
        // The head: where it is, which way it looks, and the score.
        auto& head = heads_->Columns(entities.head.where.page);
        const uint32_t slot = entities.head.where.slot;
        const uint16_t score = static_cast<uint16_t>(snake->score);
        const uint8_t ack = AckFor(player);
        if (head.position_x[slot] != snake->head.x || head.position_z[slot] != snake->head.z ||
            head.heading[slot] != snake->heading || head.score[slot] != score || head.ack[slot] != ack) {
            head.position_x[slot] = snake->head.x;
            head.position_z[slot] = snake->head.z;
            head.heading[slot] = snake->heading;
            head.score[slot] = score;
            head.ack[slot] = ack;
            heads_->MarkDirty(entities.head.id);
            moves_.push_back(tessera::net::PendingMove{entities.head.id, snake->head.x, 0.0f, snake->head.z});
        }
        // The blip: only when what it shows has changed (the place only when the rounded one has).
        if (!entities.blip.id.IsNull()) {
            auto& blip = blips_->Columns(entities.blip.where.page);
            const uint32_t blip_slot = entities.blip.where.slot;
            const float blip_x = RoundToStep(snake->head.x);
            const float blip_z = RoundToStep(snake->head.z);
            const auto name = names_.find(player);
            const uint64_t name_code = name == names_.end() ? 0 : name->second;
            if (blip.position_x[blip_slot] != blip_x || blip.position_z[blip_slot] != blip_z ||
                blip.score[blip_slot] != score || blip.name[blip_slot] != name_code) {
                blip.position_x[blip_slot] = blip_x;
                blip.position_z[blip_slot] = blip_z;
                blip.score[blip_slot] = score;
                blip.name[blip_slot] = name_code;
                blips_->MarkDirty(entities.blip.id);
            }
        }
        // The body: as many segments as the snake has, and each where it is.
        while (entities.segments.size() > snake->body.size()) {
            DestroyIn(*segments_, *context_, entities.segments.back().id);
            entities.segments.pop_back();
        }
        while (entities.segments.size() < snake->body.size()) {
            Part part;
            const Vec2 where = snake->body[entities.segments.size()];
            if (!CreateIn(*segments_, *context_, where, &part.id, &part.where)) {
                break;
            }
            segments_->Columns(part.where.page).owner[part.where.slot] = static_cast<uint16_t>(player);
            entities.segments.push_back(part);
        }
        for (std::size_t i = 0; i < entities.segments.size(); ++i) {
            const Part& part = entities.segments[i];
            auto& columns = segments_->Columns(part.where.page);
            if (columns.position_x[part.where.slot] != snake->body[i].x ||
                columns.position_z[part.where.slot] != snake->body[i].z) {
                columns.position_x[part.where.slot] = snake->body[i].x;
                columns.position_z[part.where.slot] = snake->body[i].z;
                segments_->MarkDirty(part.id);
                moves_.push_back(
                    tessera::net::PendingMove{part.id, snake->body[i].x, 0.0f, snake->body[i].z});
            }
        }
        // The player sees what is near its own head, and a snake that has grown sees more. Cheap: the engine
        // only looks again after an observer moved a few meters.
        const ViewObservers view = ObserversFor(snake->head, options_.rules.ViewScaleFor(snake->score));
        context_->replication.Relevancy().SetObservers(
            player, std::span<const tessera::net::Observer>(view.items.data(), view.count));
    }
    context_->grid.ApplyMoves(moves_);
}

uint8_t Game::AckFor(PlayerId player) const {
    const auto found = acks_.find(player);
    return found == acks_.end() ? uint8_t{0} : found->second;
}

std::size_t Game::HeadEntityCount() const noexcept {
    return heads_ ? heads_->AliveCount() : 0;
}

std::size_t Game::SegmentEntityCount() const noexcept {
    return segments_ ? segments_->AliveCount() : 0;
}

std::size_t Game::FoodEntityCount() const noexcept {
    return foods_ ? foods_->AliveCount() : 0;
}

std::size_t Game::BlipEntityCount() const noexcept {
    return blips_ ? blips_->AliveCount() : 0;
}

bool Game::EntitiesMatchWorld() const {
    if (!world_ || !heads_) {
        return false;
    }
    std::size_t snakes = 0;
    std::size_t segments = 0;
    for (const PlayerId player : world_->Players()) {
        const Snake* snake = world_->FindSnake(player);
        if (snake == nullptr) {
            if (entities_.contains(player)) {
                return false;
            }
            continue;
        }
        ++snakes;
        segments += snake->body.size();
        const auto found = entities_.find(player);
        if (found == entities_.end() || found->second.segments.size() != snake->body.size() ||
            !heads_->IsAlive(found->second.head.id)) {
            return false;
        }
        const auto& head = heads_->Columns(found->second.head.where.page);
        const uint32_t slot = found->second.head.where.slot;
        if (head.position_x[slot] != snake->head.x || head.position_z[slot] != snake->head.z ||
            head.owner[slot] != player || head.score[slot] != snake->score ||
            head.ack[slot] != AckFor(player)) {
            return false;
        }
        // ...and one blip, at the rounded place, with the score and the name of the player.
        const Part& blip_part = found->second.blip;
        if (blip_part.id.IsNull() || !blips_->IsAlive(blip_part.id)) {
            return false;
        }
        const auto& blip = blips_->Columns(blip_part.where.page);
        const auto name = names_.find(player);
        if (blip.position_x[blip_part.where.slot] != RoundToStep(snake->head.x) ||
            blip.position_z[blip_part.where.slot] != RoundToStep(snake->head.z) ||
            blip.owner[blip_part.where.slot] != player || blip.score[blip_part.where.slot] != snake->score ||
            blip.name[blip_part.where.slot] != (name == names_.end() ? 0 : name->second)) {
            return false;
        }
        for (std::size_t i = 0; i < snake->body.size(); ++i) {
            const Part& part = found->second.segments[i];
            const auto& columns = segments_->Columns(part.where.page);
            if (!segments_->IsAlive(part.id) || columns.position_x[part.where.slot] != snake->body[i].x ||
                columns.position_z[part.where.slot] != snake->body[i].z) {
                return false;
            }
        }
    }
    if (entities_.size() != snakes || heads_->AliveCount() != snakes || segments_->AliveCount() != segments ||
        blips_->AliveCount() != snakes) {
        return false;
    }
    // Nothing is left in the grid that is not an entity, and every entity is in it.
    if (context_->grid.EntityCount() != snakes + segments + world_->Foods().size()) {
        return false;
    }
    if (foods_->AliveCount() != world_->Foods().size() || food_parts_.size() != world_->Foods().size()) {
        return false;
    }
    for (const Food& food : world_->Foods()) {
        const auto found = food_parts_.find(food.id);
        if (found == food_parts_.end() || !foods_->IsAlive(found->second.id)) {
            return false;
        }
        const auto& columns = foods_->Columns(found->second.where.page);
        if (columns.position_x[found->second.where.slot] != food.position.x ||
            columns.position_z[found->second.where.slot] != food.position.z ||
            columns.dropped_by[found->second.where.slot] != food.dropped_by) {
            return false;
        }
    }
    return true;
}

} // namespace snake
