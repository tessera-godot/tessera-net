// SPDX-License-Identifier: Apache-2.0
// A client for the terminal, to try the server without the engine: it draws what is around the head of its
// snake and turns on a line typed by the player (a left, d right, s straight, then Enter) or, with --bot, by
// itself.
//   snake_terminal --host=127.0.0.1 --port=7777 [--bot] [--seconds=20]
#include "rules/input.hpp"
#include "snake_schema.hpp"
#include "tessera/net/client_replica.hpp"
#include "tessera/net/replication/property_codecs.hpp"
#include "tessera/net/transport/enet_transport.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

using namespace tessera::net;
namespace sc = snake::schema;
struct Seen {
    uint32_t type;
    double x, z;
};

int main(int argc, char** argv) {
    EnetClientConfig connect;
    bool bot = false;
    double seconds = 0.0;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg.rfind("--host=", 0) == 0) {
            connect.server_address = arg.substr(7);
        } else if (arg.rfind("--port=", 0) == 0) {
            connect.server_port = static_cast<uint16_t>(std::atoi(arg.c_str() + 7));
        } else if (arg.rfind("--seconds=", 0) == 0) {
            seconds = std::atof(arg.c_str() + 10);
        } else if (arg == "--bot") {
            bot = true;
        } else {
            std::fprintf(stderr, "snake_terminal: unknown setting %s\n", arg.c_str());
            return 2;
        }
    }
    ReplicationSchema schema;
    std::string error;
    if (!sc::AddGeneratedTypes(schema, &error)) {
        std::fprintf(stderr, "snake_terminal: %s\n", error.c_str());
        return 1;
    }
    EnetClientTransport transport(connect);
    ClientReplica client(transport, schema);
    std::atomic<int> typed{0}; // a line is waited for on another thread
    if (!bot) {
        std::thread([&typed] {
            for (std::string line; std::getline(std::cin, line);) {
                typed = line == "a" ? -1 : (line == "d" ? 1 : 0);
            }
        }).detach();
    }
    const auto start = std::chrono::steady_clock::now();
    auto next = start;
    uint64_t ticks = 0;
    int64_t score = 0;
    while (seconds <= 0.0 ||
           std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < seconds) {
        client.Poll();
        if (client.State() == ClientState::Disconnected || client.State() == ClientState::Rejected) {
            break;
        }
        std::vector<Seen> seen;
        Seen me{0, 0, 0};
        double heading = 0;
        client.ForEachEntity([&](EntityId id, const uint32_t* words) {
            const auto& props = schema.Find(id.type())->properties;
            double p[3];
            DequantizePosition(props[0], words + props[0].word_offset, p);
            seen.push_back({id.type(), p[0], p[2]});
            if (id.type() == sc::kHeadType &&
                IntegerValue(props[2], words + props[2].word_offset) == client.ConnectionId()) {
                me = seen.back();
                heading = DequantizeAngle(props[1], words + props[1].word_offset);
                score = IntegerValue(props[3], words + props[3].word_offset);
            }
        });
        if (me.type != 0) {
            int turn = typed;
            const Seen* food = nullptr;
            for (const Seen& s : seen) {
                if (s.type == sc::kFoodType &&
                    (food == nullptr ||
                     std::hypot(s.x - me.x, s.z - me.z) < std::hypot(food->x - me.x, food->z - me.z))) {
                    food = &s;
                }
            }
            if (bot && food != nullptr) {
                const double difference =
                    std::remainder(std::atan2(food->z - me.z, food->x - me.x) - heading, 6.2831853);
                turn = difference > 0.1 ? 1 : (difference < -0.1 ? -1 : 0);
            }
            const uint8_t byte = snake::InputFromTurn(static_cast<snake::Turn>(turn));
            client.SendInput(std::span<const uint8_t>(&byte, 1));
            if (!bot && ticks % 5 == 0) {
                // A map of 64 by 32 characters, 1 m by 2 m each; heads are drawn last, so that they show.
                std::sort(seen.begin(), seen.end(),
                          [](const Seen& a, const Seen& b) { return a.type > b.type; });
                std::vector<std::string> rows(32, std::string(64, ' '));
                for (const Seen& s : seen) {
                    const long column = 32 + std::lround(s.x - me.x),
                               row = 16 + std::lround((s.z - me.z) / 2.0);
                    if (column >= 0 && column < 64 && row >= 0 && row < 32) {
                        rows[row][column] =
                            s.type == sc::kFoodType
                                ? '.'
                                : (s.type == sc::kSegmentType ? 'o'
                                                              : (s.x == me.x && s.z == me.z ? '@' : 'H'));
                    }
                }
                std::printf("score %lld\n", static_cast<long long>(score));
                for (const std::string& row : rows) {
                    std::printf("%s\n", row.c_str());
                }
            }
        }
        ++ticks;
        std::this_thread::sleep_until(next += std::chrono::milliseconds(33));
    }
    std::printf("snake_terminal: score %lld, %zu visible, %llu ticks\n", static_cast<long long>(score),
                client.VisibleCount(), static_cast<unsigned long long>(ticks));
    return 0;
}
