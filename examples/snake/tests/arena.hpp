// SPDX-License-Identifier: Apache-2.0
// A server and its players, in one process: the snake game on a `ServerHost`, a simulated network and a
// client for each player, stepped the way a game loop would.
#pragma once

#include "server/game.hpp"
#include "tessera/net/client_replica.hpp"
#include "tessera/net/replication/property_codecs.hpp"
#include "tessera/net/transport/simulated_network.hpp"
#include "tessera/server/server_host.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace snake::test {

using Position = std::array<double, 3>;

/// Options for a test: no food lying around (the test puts its own), snakes that do not grow, and a fixed
/// seed.
inline GameOptions QuietOptions() {
    GameOptions options;
    options.rules.food_target = 0;
    options.rules.max_radius_scale = 1.0f;
    options.rules.max_view_scale = 1.0f;
    options.seed = 1;
    return options;
}

class Arena {
public:
    explicit Arena(GameOptions options = QuietOptions(), uint32_t max_players = 16,
                   uint32_t tick_rate_hz = 30)
        : network(tessera::net::NetworkConditions{}),
          log(tessera::server::LogLevel::Error, [](const std::string&) {}), game(std::move(options)) {
        config.tick_rate_hz = tick_rate_hz;
        config.max_players = max_players;
        schema = game.DescribeWorld().schema;
        host = std::make_unique<tessera::server::ServerHost>(config, game, network.Server(), log);
    }

    /// Starts the game now, so that its world exists.
    void Start() {
        host->Start();
    }

    World& GetWorld() {
        return game.GetWorld();
    }

    tessera::net::ClientReplica& AddClient() {
        clients.push_back(std::make_unique<tessera::net::ClientReplica>(*network.AddClient(), *schema));
        return *clients.back();
    }

    /// One tick the way a game loop runs it: the network moves, the clients read, the host steps.
    void Step(int count = 1) {
        for (int i = 0; i < count; ++i) {
            network.Advance(++now);
            for (const auto& client : clients) {
                client->Poll();
            }
            host->Step();
        }
    }

    /// The id of the head of the player `owner` as `client` sees it (null if it does not).
    tessera::net::EntityId HeadOf(const tessera::net::ClientReplica& client, uint32_t owner) const {
        const tessera::net::TypeSchema* type = schema->Find(schema::kHeadType);
        tessera::net::EntityId found = tessera::net::EntityId::Null();
        client.ForEachEntity([&](tessera::net::EntityId id, const uint32_t* words) {
            if (id.type() == schema::kHeadType &&
                tessera::net::IntegerValue(type->properties[2], words + type->properties[2].word_offset) ==
                    owner) {
                found = id;
            }
        });
        return found;
    }

    /// How many entities of a type `client` sees (and, for segments, of the player `owner` if one is given).
    std::size_t CountSeen(const tessera::net::ClientReplica& client, uint32_t type) const {
        std::size_t count = 0;
        client.ForEachEntity([&](tessera::net::EntityId id, const uint32_t*) { count += id.type() == type; });
        return count;
    }

    std::size_t SegmentsSeen(const tessera::net::ClientReplica& client, uint32_t owner) const {
        const tessera::net::TypeSchema* type = schema->Find(schema::kSegmentType);
        std::size_t count = 0;
        client.ForEachEntity([&](tessera::net::EntityId id, const uint32_t* words) {
            if (id.type() == schema::kSegmentType &&
                tessera::net::IntegerValue(type->properties[1], words + type->properties[1].word_offset) ==
                    owner) {
                ++count;
            }
        });
        return count;
    }

    /// The sum of the values of the food `client` sees.
    uint64_t FoodValueSeen(const tessera::net::ClientReplica& client) const {
        const tessera::net::TypeSchema* type = schema->Find(schema::kFoodType);
        uint64_t total = 0;
        client.ForEachEntity([&](tessera::net::EntityId id, const uint32_t* words) {
            if (id.type() == schema::kFoodType) {
                total += static_cast<uint64_t>(
                    tessera::net::IntegerValue(type->properties[1], words + type->properties[1].word_offset));
            }
        });
        return total;
    }

    /// The ids of the pieces of food `client` sees.
    std::vector<tessera::net::EntityId> FoodSeen(const tessera::net::ClientReplica& client) const {
        std::vector<tessera::net::EntityId> found;
        client.ForEachEntity([&](tessera::net::EntityId id, const uint32_t*) {
            if (id.type() == schema::kFoodType) {
                found.push_back(id);
            }
        });
        return found;
    }

    /// The `dropped_by` of a piece of food, as the client reads it: 0 for ordinary food, otherwise the number
    /// of the snake that left it plus one (-1 when the client does not have the piece).
    int64_t DroppedByOf(const tessera::net::ClientReplica& client, tessera::net::EntityId food) const {
        const tessera::net::TypeSchema* type = schema->Find(schema::kFoodType);
        const uint32_t* words = client.WordsOf(food);
        return words == nullptr
                   ? -1
                   : tessera::net::IntegerValue(type->properties[2], words + type->properties[2].word_offset);
    }

    /// The id of the blip of the player `owner` as `client` sees it (null if it does not see one).
    tessera::net::EntityId BlipOf(const tessera::net::ClientReplica& client, uint32_t owner) const {
        const tessera::net::TypeSchema* type = schema->Find(schema::kBlipType);
        tessera::net::EntityId found = tessera::net::EntityId::Null();
        client.ForEachEntity([&](tessera::net::EntityId id, const uint32_t* words) {
            if (id.type() == schema::kBlipType &&
                tessera::net::IntegerValue(type->properties[1], words + type->properties[1].word_offset) ==
                    owner) {
                found = id;
            }
        });
        return found;
    }

    /// A property of a blip, as the integer the client reads (-1 when the client does not have the blip).
    int64_t BlipInteger(const tessera::net::ClientReplica& client, tessera::net::EntityId blip,
                        std::size_t property) const {
        const tessera::net::TypeSchema* type = schema->Find(schema::kBlipType);
        const uint32_t* words = client.WordsOf(blip);
        return words == nullptr ? -1
                                : tessera::net::IntegerValue(type->properties[property],
                                                             words + type->properties[property].word_offset);
    }

    int64_t BlipScoreOf(const tessera::net::ClientReplica& client, tessera::net::EntityId blip) const {
        return BlipInteger(client, blip, 2);
    }

    /// The name a blip carries, as the number the rules pack it in (-1 when the client does not have the
    /// blip).
    int64_t BlipNameOf(const tessera::net::ClientReplica& client, tessera::net::EntityId blip) const {
        return BlipInteger(client, blip, 3);
    }

    Position PositionOf(const tessera::net::ClientReplica& client, tessera::net::EntityId id) const {
        const tessera::net::TypeSchema* type = schema->Find(id.type());
        const uint32_t* words = client.WordsOf(id);
        Position position{std::nan(""), std::nan(""), std::nan("")};
        if (type != nullptr && words != nullptr) {
            tessera::net::DequantizePosition(type->properties[0], words + type->properties[0].word_offset,
                                             position.data());
        }
        return position;
    }

    double HeadingOf(const tessera::net::ClientReplica& client, tessera::net::EntityId id) const {
        const tessera::net::TypeSchema* type = schema->Find(schema::kHeadType);
        const uint32_t* words = client.WordsOf(id);
        return words == nullptr ? std::nan("")
                                : tessera::net::DequantizeAngle(type->properties[1],
                                                                words + type->properties[1].word_offset);
    }

    int64_t ScoreOf(const tessera::net::ClientReplica& client, tessera::net::EntityId id) const {
        const tessera::net::TypeSchema* type = schema->Find(schema::kHeadType);
        const uint32_t* words = client.WordsOf(id);
        return words == nullptr
                   ? -1
                   : tessera::net::IntegerValue(type->properties[3], words + type->properties[3].word_offset);
    }

    /// The input the server says it last used, as `client` reads it on a head (-1 when it does not have it).
    int64_t AckOf(const tessera::net::ClientReplica& client, tessera::net::EntityId id) const {
        const tessera::net::TypeSchema* type = schema->Find(schema::kHeadType);
        const uint32_t* words = client.WordsOf(id);
        return words == nullptr
                   ? -1
                   : tessera::net::IntegerValue(type->properties[4], words + type->properties[4].word_offset);
    }

    /// Connects `client` and waits until it sees its own head, then a few ticks more. Returns that head.
    tessera::net::EntityId Join(tessera::net::ClientReplica& client) {
        for (int i = 0; i < 60; ++i) {
            Step();
            if (client.State() == tessera::net::ClientState::Connected &&
                !HeadOf(client, client.ConnectionId()).IsNull()) {
                break;
            }
        }
        Step(3);
        return HeadOf(client, client.ConnectionId());
    }

    /// Steps until every client is connected, and a few ticks more so that each has its snake.
    void ConnectAll() {
        for (int i = 0; i < 200 && host->Replication().ConnectionCount() < clients.size(); ++i) {
            Step();
        }
        Step(4);
    }

    /// Sends the turn as the input of one tick, and says the number the input got.
    static uint32_t Steer(tessera::net::ClientReplica& client, Turn turn) {
        const uint8_t byte = InputFromTurn(turn);
        return client.SendInput(std::span<const uint8_t>(&byte, 1));
    }

    /// Sends the turn and then a name, the way the client of the game does.
    static void SteerAndName(tessera::net::ClientReplica& client, Turn turn, std::string_view name) {
        std::vector<uint8_t> bytes{InputFromTurn(turn), kInputKindName};
        bytes.insert(bytes.end(), name.begin(), name.end());
        client.SendInput(bytes);
    }

    tessera::net::SimulatedNetwork network;
    tessera::server::Logger log;
    Game game;
    tessera::server::ServerConfig config; // spelled out: `net` has a `ServerConfig` too
    const tessera::net::ReplicationSchema* schema = nullptr;
    std::unique_ptr<tessera::server::ServerHost> host;
    std::vector<std::unique_ptr<tessera::net::ClientReplica>> clients;
    uint64_t now = 0;
};

} // namespace snake::test
