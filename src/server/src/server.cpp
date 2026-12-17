#include "gamza/server.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <thread>
#include <utility>
#include <vector>

#include "gamza/net.h"
#include "gamza/protocol.h"
#include "gamza/sim.h"

namespace gamza::server {
namespace {

using Clock = std::chrono::steady_clock;

uint32_t chooseSeed(ServerConfig& config) {
    if (config.seed == 0) config.seed = randomSeed();
    return config.seed;
}

uint32_t monotonicMs() {
    return static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch())
            .count());
}

struct Client {
    Client(net::Socket&& socket, std::string peerAddress)
        : stream(std::move(socket)), peer(std::move(peerAddress)), created(Clock::now()) {}

    net::PacketStream stream;
    std::string peer;
    std::string name;
    int playerId = 0;
    bool welcomed = false;
    bool closed = false;
    Clock::time_point created;
};

}  // namespace

struct GameServer::Impl {
    explicit Impl(ServerConfig cfg)
        : config(std::move(cfg)), world(chooseSeed(config)) {}

    ServerConfig config;
    net::Socket listener;
    std::vector<std::unique_ptr<Client>> clients;
    SimWorld world;
    std::atomic<bool> stop{false};
    bool started = false;
    uint32_t tick = 0;
};

GameServer::GameServer(ServerConfig config) : impl_(std::make_unique<Impl>(std::move(config))) {}

GameServer::~GameServer() {
    requestStop();
    if (impl_) impl_->listener.close();
    net::shutdownSockets();
}

bool GameServer::start(std::string* error) {
    impl_->config.maxPlayers = std::max(1, std::min(kMaxPlayers, impl_->config.maxPlayers));
    impl_->listener = net::Socket::listenTcp(impl_->config.bindAddress, impl_->config.port, error);
    if (!impl_->listener.valid()) {
        if (error && error->empty()) *error = "cannot open listening socket";
        return false;
    }
    impl_->started = true;
    if (impl_->config.verbose) {
        std::cout << "[gamza-server] listening on " << impl_->config.bindAddress << ":"
                  << impl_->config.port << "\n"
                  << "[gamza-server] run seed " << impl_->config.seed
                  << ", dungeon floor " << impl_->world.floor() << ", max players "
                  << impl_->config.maxPlayers << "\n"
                  << "[gamza-server] share this address and TCP port; clients connect outbound\n"
                  << std::flush;
    }
    return true;
}

void GameServer::run() {
    if (!impl_->started) return;
    auto last = Clock::now();
    float accumulator = 0.0f;
    uint32_t lastSnapshotTick = 0;
    constexpr float kFixedDt = 1.0f / 30.0f;

    while (!impl_->stop.load(std::memory_order_relaxed)) {
        const auto now = Clock::now();
        float frame = std::chrono::duration<float>(now - last).count();
        last = now;
        frame = std::min(frame, 0.25f);
        accumulator += frame;

        // Accept new connections. A client is only a full participant after a
        // valid Hello, but it still reserves a slot while handshaking.
        for (int accepted = 0; accepted < 8; ++accepted) {
            if (!impl_->listener.waitReadable(0)) break;
            std::string peer;
            std::string acceptError;
            net::Socket socket = impl_->listener.accept(&peer, &acceptError);
            if (!socket.valid()) break;
            if (static_cast<int>(impl_->clients.size()) >= impl_->config.maxPlayers) {
                proto::Reject reject;
                reject.code = proto::RejectCode::ServerFull;
                reject.reason = "the dungeon already has two souls";
                net::sendPacketBlocking(socket, proto::encodeReject(reject), 400);
                if (impl_->config.verbose) {
                    std::cout << "[gamza-server] rejected " << peer << ": full\n" << std::flush;
                }
                continue;
            }
            if (impl_->config.verbose) {
                std::cout << "[gamza-server] connection from " << peer << "\n" << std::flush;
            }
            impl_->clients.push_back(std::make_unique<Client>(std::move(socket), peer));
        }

        // Read and process packets.
        for (auto& clientPtr : impl_->clients) {
            Client& client = *clientPtr;
            if (client.closed) continue;
            std::vector<std::vector<uint8_t>> packets;
            bool closed = false;
            std::string netError;
            if (!client.stream.receive(packets, closed, &netError)) {
                client.closed = true;
                if (impl_->config.verbose && !netError.empty()) {
                    std::cout << "[gamza-server] receive error from " << client.peer << ": "
                              << netError << "\n" << std::flush;
                }
            }
            if (closed) client.closed = true;

            for (const std::vector<uint8_t>& packet : packets) {
                proto::MsgType type{};
                if (!proto::messageType(packet, type)) {
                    client.closed = true;
                    break;
                }
                if (client.playerId == 0) {
                    if (type != proto::MsgType::Hello) {
                        client.closed = true;
                        break;
                    }
                    std::string name;
                    std::string decodeError;
                    if (!proto::decodeHello(packet, name, &decodeError)) {
                        proto::Reject reject;
                        reject.code = proto::RejectCode::BadVersion;
                        reject.reason = decodeError.empty() ? "bad hello" : decodeError;
                        net::sendPacketBlocking(client.stream.socket(),
                                               proto::encodeReject(reject), 400);
                        client.closed = true;
                        break;
                    }
                    const int id = impl_->world.addPlayer();
                    if (id < 0) {
                        proto::Reject reject;
                        reject.code = proto::RejectCode::ServerFull;
                        reject.reason = "the dungeon already has two souls";
                        net::sendPacketBlocking(client.stream.socket(),
                                               proto::encodeReject(reject), 400);
                        client.closed = true;
                        break;
                    }
                    client.playerId = id;
                    client.name = name;
                    client.welcomed = true;
                    proto::Welcome welcome;
                    welcome.playerId = static_cast<uint32_t>(id);
                    welcome.seed = impl_->world.seed();
                    welcome.floor = static_cast<uint16_t>(impl_->world.floor());
                    welcome.maxPlayers = static_cast<uint8_t>(impl_->config.maxPlayers);
                    welcome.spawn = impl_->world.dungeon().spawn;
                    client.stream.queue(proto::encodeWelcome(welcome));
                    if (impl_->config.verbose) {
                        std::cout << "[gamza-server] " << client.peer << " joined as player "
                                  << id << " (" << name << ")\n" << std::flush;
                    }
                    continue;
                }

                if (type == proto::MsgType::Input) {
                    proto::Input input;
                    if (proto::decodeInput(packet, input)) {
                        impl_->world.setInput(client.playerId, input);
                    }
                } else if (type == proto::MsgType::Ping) {
                    uint32_t clientTime = 0;
                    if (proto::decodePing(packet, clientTime)) {
                        client.stream.queue(proto::encodePong(clientTime, monotonicMs()));
                    }
                }
            }

            if (!client.welcomed && Clock::now() - client.created > std::chrono::seconds(6)) {
                client.closed = true;
            }
        }

        // Fixed-step simulation. If the machine stalls, drop time rather than
        // spiral; the game is co-op, not a lockstep simulation.
        int steps = 0;
        while (accumulator >= kFixedDt && steps < 8) {
            impl_->world.tick(kFixedDt);
            accumulator -= kFixedDt;
            ++impl_->tick;
            ++steps;
        }
        if (steps == 8) accumulator = 0.0f;

        if (impl_->tick - lastSnapshotTick >= 2) {
            lastSnapshotTick = impl_->tick;
            const proto::Snapshot snapshot = impl_->world.buildSnapshot(impl_->tick, monotonicMs());
            const std::vector<uint8_t> encoded = proto::encodeSnapshot(snapshot);
            for (auto& clientPtr : impl_->clients) {
                if (clientPtr->welcomed && !clientPtr->closed) {
                    if (!clientPtr->stream.queue(encoded)) clientPtr->closed = true;
                }
            }
        }

        for (auto& clientPtr : impl_->clients) {
            if (clientPtr->closed) continue;
            bool closed = false;
            std::string netError;
            if (!clientPtr->stream.flush(closed, &netError)) {
                clientPtr->closed = true;
            }
            if (closed) clientPtr->closed = true;
        }

        impl_->clients.erase(
            std::remove_if(impl_->clients.begin(), impl_->clients.end(),
                           [&](const std::unique_ptr<Client>& client) {
                               if (!client->closed) return false;
                               if (client->playerId != 0) {
                                   impl_->world.removePlayer(client->playerId);
                                   if (impl_->config.verbose) {
                                       std::cout << "[gamza-server] player " << client->playerId
                                                 << " left\n" << std::flush;
                                   }
                               }
                               return true;
                           }),
            impl_->clients.end());

        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }

    if (impl_->config.verbose) {
        std::cout << "[gamza-server] shutting down\n" << std::flush;
    }
    impl_->clients.clear();
    impl_->listener.close();
}

void GameServer::requestStop() {
    if (impl_) impl_->stop.store(true, std::memory_order_relaxed);
}

bool GameServer::isRunning() const { return impl_ && impl_->started && !impl_->stop.load(); }

uint16_t GameServer::port() const { return impl_ ? impl_->config.port : 0; }

uint32_t GameServer::seed() const { return impl_ ? impl_->config.seed : 0; }

}  // namespace gamza::server
