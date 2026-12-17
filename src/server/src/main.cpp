#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

#include "gamza/net.h"
#include "gamza/server.h"

namespace {

uint32_t parseUnsigned(const char* text, uint32_t fallback) {
    if (!text || !*text) return fallback;
    char* end = nullptr;
    const unsigned long value = std::strtoul(text, &end, 10);
    if (end == text || *end != '\0') return fallback;
    return static_cast<uint32_t>(value);
}

void printUsage() {
    std::cout
        << "Ashen Depths dedicated server\n\n"
        << "Usage: gamza_server [options]\n"
        << "  --port N          TCP port (default 7777, env GAMZA_SERVER_PORT)\n"
        << "  --bind ADDRESS    bind address (default 0.0.0.0, env GAMZA_BIND)\n"
        << "  --seed N          deterministic run seed (env GAMZA_SEED)\n"
        << "  --max-players N   1..2 (env GAMZA_MAX_PLAYERS)\n"
        << "  --quiet           only log connections and major events\n"
        << "  --help            this text\n\n"
        << "Cross-network play: expose this TCP port on the host (port forwarding,\n"
        << "a cloud VM, or a TCP tunnel) and enter its public address in the client.\n";
}

}  // namespace

int main(int argc, char** argv) {
    gamza::server::ServerConfig config;
    config.port = static_cast<uint16_t>(parseUnsigned(std::getenv("GAMZA_SERVER_PORT"), 7777));
    if (const char* bind = std::getenv("GAMZA_BIND")) config.bindAddress = bind;
    config.seed = parseUnsigned(std::getenv("GAMZA_SEED"), 0);
    config.maxPlayers = static_cast<int>(parseUnsigned(std::getenv("GAMZA_MAX_PLAYERS"), 2));
    config.verbose = true;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto next = [&](const char* name) -> const char* {
            if (i + 1 >= argc) {
                std::cerr << "missing value for " << name << "\n";
                std::exit(2);
            }
            return argv[++i];
        };
        if (arg == "--port") {
            config.port = static_cast<uint16_t>(parseUnsigned(next("--port"), config.port));
        } else if (arg == "--bind") {
            config.bindAddress = next("--bind");
        } else if (arg == "--seed") {
            config.seed = parseUnsigned(next("--seed"), config.seed);
        } else if (arg == "--max-players") {
            config.maxPlayers = static_cast<int>(parseUnsigned(next("--max-players"), 2));
        } else if (arg == "--quiet") {
            config.verbose = false;
        } else if (arg == "--help" || arg == "-h") {
            printUsage();
            return 0;
        } else {
            std::cerr << "unknown option: " << arg << "\n";
            printUsage();
            return 2;
        }
    }

    std::string error;
    gamza::server::GameServer server(config);
    if (!server.start(&error)) {
        std::cerr << "[gamza-server] failed to start: " << error << "\n";
        return 1;
    }
    server.run();
    return 0;
}
