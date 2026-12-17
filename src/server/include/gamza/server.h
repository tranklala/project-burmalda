#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace gamza::server {

struct ServerConfig {
    std::string bindAddress = "0.0.0.0";
    uint16_t port = 7777;
    uint32_t seed = 0;
    int maxPlayers = 2;
    bool verbose = true;
};

class GameServer {
public:
    explicit GameServer(ServerConfig config);
    ~GameServer();

    GameServer(const GameServer&) = delete;
    GameServer& operator=(const GameServer&) = delete;

    bool start(std::string* error = nullptr);
    void run();
    void requestStop();
    bool isRunning() const;
    uint16_t port() const;
    uint32_t seed() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace gamza::server
