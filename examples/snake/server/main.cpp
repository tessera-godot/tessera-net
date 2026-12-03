// SPDX-License-Identifier: Apache-2.0
// The snake server on a real UDP port. `snake_server --help` lists the settings. The shape is the one of
// server/example/main.cpp: read the configuration, open a transport, build a `ServerHost` around the game,
// run it.
#include "server/game.hpp"
#include "server/stop_signals.hpp"
#include "tessera/net/transport/enet_transport.hpp"
#include "tessera/server/log.hpp"
#include "tessera/server/server_config.hpp"
#include "tessera/server/server_host.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

using namespace tessera::server;

namespace {

// Passes the stop signals to the host for as long as it lives; they are removed on every way out of the
// scope, an exception included, before the host goes away.
class StopSignalsScope {
public:
    explicit StopSignalsScope(ServerHost& host) {
        snake::InstallStopSignals(host);
    }
    ~StopSignalsScope() {
        snake::RemoveStopSignals();
    }
    StopSignalsScope(const StopSignalsScope&) = delete;
    StopSignalsScope& operator=(const StopSignalsScope&) = delete;
};

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string_view> args;
    std::string bind;
    snake::GameOptions options;
    double stop_after_seconds = 0.0;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--help") {
            std::fputs(ConfigHelp().c_str(), stdout);
            std::fputs("\n  --seed=<n>        the seed of the world\n  --bind=<address>  listen on this "
                       "address only\n"
                       "  --stop-after=<s>  stop by itself after this many seconds\n"
                       "\nCtrl+C or SIGTERM stops it after the tick in progress.\n",
                       stdout);
            return 0;
        } else if (arg.starts_with("--seed=")) {
            options.seed = std::strtoull(argv[i] + 7, nullptr, 10);
        } else if (arg.starts_with("--bind=")) {
            bind = argv[i] + 7;
        } else if (arg.starts_with("--stop-after=")) {
            stop_after_seconds = std::atof(argv[i] + 13);
        } else {
            args.push_back(arg);
        }
    }
    ServerConfig config;
    try {
        config = ResolveConfig(args);
        if (config.max_players > 4095) {
            throw ConfigError("max_players", "the ENet transport takes at most 4095");
        }
    } catch (const ConfigError& error) {
        std::fprintf(stderr, "error: %s\n", error.what());
        return 2;
    }
    try {
        Logger log(config.log_level, StdoutSink());
        tessera::net::EnetServerTransport transport({bind, config.port, config.max_players});
        options.stop_after_ticks = static_cast<uint64_t>(stop_after_seconds * config.tick_rate_hz);
        options.pace_interval_seconds = config.summary_interval_s;
        snake::Game game(options);
        ServerHost host(config, game, transport, log, [&transport] { transport.Flush(); });
        const StopSignalsScope signals(host);
        log.Info("listening on port " + std::to_string(transport.Port()));
        return host.Run();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "error: %s\n", error.what());
        return 1;
    }
}
