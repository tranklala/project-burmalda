#include "session.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace gamza::client {
namespace {

uint32_t nowMs() {
    return static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

constexpr Rgba kEmber{255, 151, 74, 255};
constexpr Rgba kBlood{210, 68, 55, 255};
constexpr Rgba kSoul{99, 234, 220, 255};
constexpr Rgba kRust{176, 92, 50, 255};

}  // namespace

Vec2 ClientWorld::localPosition(int localId) const {
    if (predictionReady) return predictedLocal;
    if (const proto::PlayerSnapshot* player = localPlayer(localId)) {
        return {player->x, player->z};
    }
    return predictedLocal;
}

const proto::PlayerSnapshot* ClientWorld::localPlayer(int id) const {
    for (const proto::PlayerSnapshot& player : snapshot.players) {
        if (player.id == id) return &player;
    }
    return nullptr;
}

const proto::PlayerSnapshot* ClientWorld::allyPlayer(int id) const {
    for (const proto::PlayerSnapshot& player : snapshot.players) {
        if (player.id != id) return &player;
    }
    return nullptr;
}

Session::Session(net::PacketStream&& stream, int playerId, uint32_t seed, uint16_t floor,
                 std::string name)
    : stream_(std::move(stream)),
      playerId_(playerId),
      playerName_(std::move(name)),
      world_() {
    world_.seed = seed;
    world_.floor = floor;
    world_.dungeon = generateDungeon(seed, floor);
    world_.hasDungeon = true;
    connected_ = true;
}

Session::~Session() { disconnect(); }

std::unique_ptr<Session> Session::connect(const std::string& host, uint16_t port,
                                          const std::string& playerName, std::string* error,
                                          int timeoutMs) {
    if (playerName.empty()) {
        if (error) *error = "enter a name before opening the gate";
        return nullptr;
    }
    std::string socketError;
    net::Socket socket = net::Socket::connectTcp(host, port, timeoutMs, &socketError);
    if (!socket.valid()) {
        if (error) {
            *error = "cannot reach " + host + ":" + std::to_string(port) + " - " + socketError;
        }
        return nullptr;
    }
    net::PacketStream stream(std::move(socket));
    if (!stream.queue(proto::encodeHello(playerName))) {
        if (error) *error = "cannot queue handshake";
        return nullptr;
    }
    bool closed = false;
    if (!stream.flush(closed, &socketError)) {
        if (error) *error = "handshake failed: " + socketError;
        return nullptr;
    }

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        if (stream.socket().waitReadable(45)) {
            std::vector<std::vector<uint8_t>> packets;
            std::string receiveError;
            if (!stream.receive(packets, closed, &receiveError)) {
                if (error) *error = "handshake failed: " + receiveError;
                return nullptr;
            }
            for (const auto& packet : packets) {
                proto::MsgType type{};
                if (!proto::messageType(packet, type)) continue;
                if (type == proto::MsgType::Reject) {
                    proto::Reject reject;
                    if (proto::decodeReject(packet, reject) && error) {
                        *error = reject.reason.empty() ? "the gate refused you" : reject.reason;
                    }
                    return nullptr;
                }
                if (type == proto::MsgType::Welcome) {
                    proto::Welcome welcome;
                    std::string decodeError;
                    if (!proto::decodeWelcome(packet, welcome, &decodeError)) {
                        if (error) *error = "invalid welcome: " + decodeError;
                        return nullptr;
                    }
                    auto session = std::unique_ptr<Session>(
                        new Session(std::move(stream), static_cast<int>(welcome.playerId),
                                    welcome.seed, welcome.floor, playerName));
                    return session;
                }
            }
        }
        if (closed) break;
        bool flushClosed = false;
        stream.flush(flushClosed, nullptr);
        if (flushClosed) break;
    }
    if (error) *error = "the gate did not answer in time";
    return nullptr;
}

void Session::fail(const std::string& message) {
    if (failed_) return;
    failed_ = true;
    connected_ = false;
    error_ = message;
    stream_.close();
}

void Session::disconnect() {
    if (connected_) {
        connected_ = false;
        stream_.close();
    }
}

void Session::toast(const std::string& message) {
    world_.toast = message;
    world_.toastTimer = 3.2f;
}

void Session::spawnBurst(float x, float z, Rgba color, int count, float speed) {
    for (int i = 0; i < count; ++i) {
        Particle particle;
        particle.x = x;
        particle.y = 0.8f + fxRng_.nextFloat() * 0.8f;
        particle.z = z;
        const float angle = fxRng_.nextFloat() * 6.28318f;
        const float velocity = speed * (0.35f + fxRng_.nextFloat() * 0.9f);
        particle.vx = std::cos(angle) * velocity;
        particle.vz = std::sin(angle) * velocity;
        particle.vy = 1.4f + fxRng_.nextFloat() * 2.6f;
        particle.maxLife = 0.35f + fxRng_.nextFloat() * 0.55f;
        particle.life = particle.maxLife;
        particle.size = 0.035f + fxRng_.nextFloat() * 0.055f;
        particle.color = color;
        world_.particles.push_back(particle);
    }
}

void Session::update(float dt, const InputState& input) {
    if (!connected_) return;
    world_.time += dt;
    sendAccumulator_ += dt;
    pingAccumulator_ += dt;

    if (sendAccumulator_ >= 1.0f / 30.0f) {
        sendAccumulator_ = 0.0f;
        sendInput(input, false);
    }
    if (pingAccumulator_ >= 1.0f) {
        pingAccumulator_ = 0.0f;
        pendingPingMs_ = nowMs();
        pingSentAt_ = pendingPingMs_;
        if (!stream_.queue(proto::encodePing(pendingPingMs_))) {
            fail("connection lost while pinging");
            return;
        }
    }

    std::vector<std::vector<uint8_t>> packets;
    bool closed = false;
    std::string receiveError;
    if (!stream_.receive(packets, closed, &receiveError)) {
        fail(receiveError.empty() ? "connection lost" : receiveError);
        return;
    }
    for (const auto& packet : packets) {
        proto::MsgType type{};
        if (!proto::messageType(packet, type)) continue;
        if (type == proto::MsgType::Snapshot) {
            proto::Snapshot snapshot;
            if (proto::decodeSnapshot(packet, snapshot)) {
                applySnapshot(snapshot);
            }
        } else if (type == proto::MsgType::Pong) {
            uint32_t clientTime = 0;
            uint32_t serverTime = 0;
            if (proto::decodePong(packet, clientTime, serverTime)) {
                const uint32_t sent = pendingPingMs_;
                if (sent != 0) {
                    const uint32_t roundTrip = nowMs() - sent;
                    world_.rttMs = static_cast<float>(roundTrip);
                    pendingPingMs_ = 0;
                }
                (void)clientTime;
                (void)serverTime;
            }
        } else if (type == proto::MsgType::Reject) {
            proto::Reject reject;
            if (proto::decodeReject(packet, reject)) fail(reject.reason);
            return;
        }
    }

    bool flushClosed = false;
    std::string sendError;
    if (!stream_.flush(flushClosed, &sendError)) {
        fail(sendError.empty() ? "connection lost" : sendError);
        return;
    }
    if (closed) {
        fail("the host closed the gate");
        return;
    }

    updateEffects(dt);
    updatePrediction(dt, input);
    previousButtons_ = input.buttons;

    noSnapshotTime_ += dt;
    world_.snapshotAge = noSnapshotTime_;
    if (noSnapshotTime_ > 8.0f) fail("no world updates from the host");
}

void Session::sendInput(const InputState& input, bool force) {
    (void)force;
    proto::Input message;
    message.sequence = sequence_++;
    message.moveX = input.moveX;
    message.moveZ = input.moveZ;
    message.yaw = input.yaw;
    message.buttons = input.buttons;
    if (!stream_.queue(proto::encodeInput(message))) {
        fail("connection lost while sending input");
    }
}

void Session::applySnapshot(const proto::Snapshot& snapshot) {
    const bool floorChanged =
        !world_.hasDungeon || snapshot.seed != world_.seed || snapshot.floor != world_.floor;
    if (floorChanged) {
        world_.seed = snapshot.seed;
        world_.floor = snapshot.floor;
        world_.dungeon = generateDungeon(snapshot.seed, snapshot.floor);
        world_.hasDungeon = true;
        world_.players.clear();
        world_.monsters.clear();
        world_.predictionReady = false;
        world_.particles.clear();
        world_.damagePops.clear();
        world_.rings.clear();
    }

    const bool wasCleared = world_.snapshot.cleared != 0;
    world_.snapshot = snapshot;
    world_.hasSnapshot = true;
    noSnapshotTime_ = 0.0f;
    world_.snapshotAge = 0.0f;

    for (auto it = world_.players.begin(); it != world_.players.end();) {
        const bool present = std::any_of(snapshot.players.begin(), snapshot.players.end(),
                                         [&](const proto::PlayerSnapshot& p) {
                                             return p.id == it->first;
                                         });
        it = present ? std::next(it) : world_.players.erase(it);
    }
    for (const proto::PlayerSnapshot& player : snapshot.players) {
        EntityView& view = world_.players[player.id];
        if (view.interpolation >= 1.0f || view.current.x == 0.0f) {
            view.previous = {player.x, player.z};
            view.previousYaw = player.yaw;
        } else {
            view.previous = view.position();
            view.previousYaw = view.yaw();
        }
        view.current = {player.x, player.z};
        view.currentYaw = player.yaw;
        view.interpolation = 0.0f;
    }

    for (auto it = world_.monsters.begin(); it != world_.monsters.end();) {
        const bool present = std::any_of(snapshot.monsters.begin(), snapshot.monsters.end(),
                                         [&](const proto::MonsterSnapshot& m) {
                                             return m.id == it->first;
                                         });
        it = present ? std::next(it) : world_.monsters.erase(it);
    }
    for (const proto::MonsterSnapshot& monster : snapshot.monsters) {
        EntityView& view = world_.monsters[monster.id];
        if (view.interpolation >= 1.0f || view.current.x == 0.0f) {
            view.previous = {monster.x, monster.z};
            view.previousYaw = monster.yaw;
        } else {
            view.previous = view.position();
            view.previousYaw = view.yaw();
        }
        view.current = {monster.x, monster.z};
        view.currentYaw = monster.yaw;
        view.interpolation = 0.0f;
    }

    const proto::PlayerSnapshot* local = world_.localPlayer(playerId_);
    if (local) {
        const Vec2 serverPosition{local->x, local->z};
        if (!world_.predictionReady || (local->flags & proto::PlayerDowned) != 0 ||
            distance(world_.predictedLocal, serverPosition) > 1.6f) {
            world_.predictedLocal = serverPosition;
            world_.predictionReady = true;
        } else {
            world_.predictedLocal += (serverPosition - world_.predictedLocal) * 0.22f;
        }
        world_.localDowned = (local->flags & proto::PlayerDowned) != 0;
        if ((local->flags & proto::PlayerAttacking) != 0) {
            world_.localAttackAnim = std::max(world_.localAttackAnim, 0.16f);
        }
    } else {
        world_.localDowned = false;
        world_.predictionReady = false;
    }

    if (snapshot.cleared != 0 && !wasCleared) {
        world_.gateFlash = 1.0f;
        toast("THE GATE IS OPEN");
        world_.rings.push_back(
            {world_.dungeon.gate.x, 0.1f, world_.dungeon.gate.y, 1.0f, 1.6f, 0.8f, kSoul});
    }

    for (const proto::EventSnapshot& event : snapshot.events) processEvent(event);
}

void Session::processEvent(const proto::EventSnapshot& event) {
    const Vec2 local = world_.localPosition(playerId_);
    const float distToLocal = distance(local, {event.x, event.z});
    switch (event.type) {
        case proto::EventHit: {
            spawnBurst(event.x, event.z, event.flags & 1 ? kEmber : kRust,
                       event.flags & 1 ? 16 : 9, event.flags & 1 ? 3.4f : 2.2f);
            world_.damagePops.push_back(
                {event.x, 1.35f, event.z, 0.95f, event.value, (event.flags & 1) != 0});
            if (distToLocal < 4.0f) world_.shake = std::max(world_.shake, 0.07f);
            break;
        }
        case proto::EventMonsterDied: {
            spawnBurst(event.x, event.z, kRust, 20, 3.2f);
            world_.rings.push_back({event.x, 0.08f, event.z, 0.7f, 0.7f, 1.1f, kEmber});
            if (distToLocal < 4.5f) world_.shake = std::max(world_.shake, 0.12f);
            break;
        }
        case proto::EventPlayerHurt: {
            if (static_cast<int>(event.a) == playerId_) {
                world_.hurtFlash = 0.75f;
                world_.shake = 0.5f;
                spawnBurst(event.x, event.z, kBlood, 12, 2.8f);
            }
            break;
        }
        case proto::EventPlayerDowned: {
            world_.rings.push_back({event.x, 0.1f, event.z, 1.0f, 1.0f, 0.8f, kBlood});
            if (static_cast<int>(event.a) == playerId_) {
                toast("YOU FELL - WAIT FOR YOUR ALLY");
            } else {
                toast("YOUR ALLY HAS FALLEN");
            }
            break;
        }
        case proto::EventPlayerRevived: {
            spawnBurst(event.x, event.z, kSoul, 24, 3.0f);
            toast("A SOUL RETURNS");
            break;
        }
        case proto::EventGateOpen: {
            world_.gateFlash = 1.0f;
            toast("THE GATE IS OPEN");
            world_.rings.push_back({event.x, 0.1f, event.z, 1.2f, 1.6f, 1.2f, kSoul});
            break;
        }
        case proto::EventDescend: {
            toast("FLOOR " + std::to_string(event.value));
            break;
        }
        case proto::EventPickup: {
            toast("+" + std::to_string(event.value) + " VIGOR");
            spawnBurst(event.x, event.z, Rgba{112, 230, 150, 255}, 12, 2.0f);
            break;
        }
        case proto::EventWipe: {
            toast("THE DEPTHS REFORGE YOU");
            world_.hurtFlash = 0.5f;
            break;
        }
        case proto::EventPlayerRespawn: {
            toast("YOU RISE AGAIN");
            spawnBurst(event.x, event.z, kSoul, 18, 2.4f);
            break;
        }
        default: break;
    }
}

void Session::updateEffects(float dt) {
    for (Particle& particle : world_.particles) {
        particle.life -= dt;
        particle.x += particle.vx * dt;
        particle.y += particle.vy * dt;
        particle.z += particle.vz * dt;
        if (particle.gravity) particle.vy -= 8.5f * dt;
        particle.vx *= (1.0f - 2.0f * dt);
        particle.vz *= (1.0f - 2.0f * dt);
    }
    std::erase_if(world_.particles, [](const Particle& p) { return p.life <= 0.0f; });

    for (DamagePop& pop : world_.damagePops) {
        pop.life -= dt;
        pop.y += dt * 0.75f;
    }
    std::erase_if(world_.damagePops, [](const DamagePop& p) { return p.life <= 0.0f; });

    for (RingFx& ring : world_.rings) {
        ring.life -= dt;
        ring.radius += dt * 2.4f;
    }
    std::erase_if(world_.rings, [](const RingFx& r) { return r.life <= 0.0f; });

    world_.shake = std::max(0.0f, world_.shake - dt * 2.2f);
    world_.hurtFlash = std::max(0.0f, world_.hurtFlash - dt * 1.7f);
    world_.gateFlash = std::max(0.0f, world_.gateFlash - dt * 0.6f);
    world_.toastTimer = std::max(0.0f, world_.toastTimer - dt);
    world_.localAttackAnim = std::max(0.0f, world_.localAttackAnim - dt);

    for (auto& [id, view] : world_.players) {
        (void)id;
        view.interpolation = std::min(1.0f, view.interpolation + dt / 0.075f);
    }
    for (auto& [id, view] : world_.monsters) {
        (void)id;
        view.interpolation = std::min(1.0f, view.interpolation + dt / 0.075f);
    }
}

void Session::updatePrediction(float dt, const InputState& input) {
    if (!world_.hasSnapshot || !world_.predictionReady || world_.localDowned) return;
    Vec2 wish{input.moveX, input.moveZ};
    const float wishLength = length(wish);
    if (wishLength > 1.0f) wish = wish * (1.0f / wishLength);
    const bool moving = wishLength > 0.06f;
    const bool sprinting = (input.buttons & proto::ButtonSprint) != 0 && moving;
    const float speed = sprinting ? playerSprintSpeed() : playerWalkSpeed();
    const Vec2 forward{std::sin(input.yaw), std::cos(input.yaw)};
    const Vec2 right{-std::cos(input.yaw), std::sin(input.yaw)};
    const Vec2 worldWish = forward * wish.y + right * wish.x;
    if (moving) {
        world_.predictedLocal = moveWithCollision(world_.dungeon, world_.predictedLocal,
                                                  worldWish * (speed * dt), kPlayerRadius);
        world_.localWalkPhase += dt * (speed + 2.0f);
        world_.localSpeed = speed;
    } else {
        world_.localSpeed = 0.0f;
    }
    if ((input.buttons & proto::ButtonAttack) != 0 &&
        (previousButtons_ & proto::ButtonAttack) == 0) {
        world_.localAttackAnim = 0.22f;
    }
}

}  // namespace gamza::client
