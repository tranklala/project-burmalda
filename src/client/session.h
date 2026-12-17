#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "gamza/core.h"
#include "gamza/net.h"
#include "gamza/protocol.h"

namespace gamza::client {

struct Rgba {
    unsigned char r = 255;
    unsigned char g = 255;
    unsigned char b = 255;
    unsigned char a = 255;
};

struct EntityView {
    Vec2 previous;
    Vec2 current;
    float previousYaw = 0.0f;
    float currentYaw = 0.0f;
    float interpolation = 1.0f;

    Vec2 position() const {
        const float t = smoothStep(interpolation);
        return previous + (current - previous) * t;
    }
    float yaw() const { return angleLerp(previousYaw, currentYaw, smoothStep(interpolation)); }
};

struct Particle {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float vz = 0.0f;
    float life = 0.0f;
    float maxLife = 1.0f;
    float size = 0.05f;
    Rgba color;
    bool gravity = true;
};

struct DamagePop {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float life = 0.0f;
    int value = 0;
    bool critical = false;
};

struct RingFx {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float life = 0.0f;
    float maxLife = 1.0f;
    float radius = 1.0f;
    Rgba color;
};

struct InputState {
    float moveX = 0.0f;
    float moveZ = 0.0f;
    float yaw = 0.0f;
    uint32_t buttons = 0;
};

struct ClientWorld {
    Dungeon dungeon;
    bool hasDungeon = false;
    uint32_t seed = 0;
    uint16_t floor = 1;
    proto::Snapshot snapshot;
    bool hasSnapshot = false;
    std::unordered_map<uint16_t, EntityView> monsters;
    std::unordered_map<uint8_t, EntityView> players;
    std::vector<Particle> particles;
    std::vector<DamagePop> damagePops;
    std::vector<RingFx> rings;
    Vec2 predictedLocal;
    bool predictionReady = false;
    float localAttackAnim = 0.0f;
    float localWalkPhase = 0.0f;
    float localSpeed = 0.0f;
    bool localDowned = false;
    float hurtFlash = 0.0f;
    float shake = 0.0f;
    float gateFlash = 0.0f;
    float toastTimer = 0.0f;
    std::string toast;
    float rttMs = 0.0f;
    float snapshotAge = 0.0f;
    float time = 0.0f;

    Vec2 localPosition(int localId) const;
    const proto::PlayerSnapshot* localPlayer(int id) const;
    const proto::PlayerSnapshot* allyPlayer(int id) const;
    int remainingMonsters() const { return static_cast<int>(snapshot.monsters.size()); }
};

class Session {
public:
    static std::unique_ptr<Session> connect(const std::string& host, uint16_t port,
                                            const std::string& playerName,
                                            std::string* error = nullptr,
                                            int timeoutMs = 6000);
    ~Session();

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    void update(float dt, const InputState& input);
    void disconnect();
    bool connected() const { return connected_; }
    bool failed() const { return failed_; }
    const std::string& error() const { return error_; }
    int playerId() const { return playerId_; }
    const ClientWorld& world() const { return world_; }
    const std::string& playerName() const { return playerName_; }

private:
    Session(net::PacketStream&& stream, int playerId, uint32_t seed, uint16_t floor,
            std::string name);

    void fail(const std::string& message);
    void applySnapshot(const proto::Snapshot& snapshot);
    void processEvent(const proto::EventSnapshot& event);
    void updateEffects(float dt);
    void updatePrediction(float dt, const InputState& input);
    void sendInput(const InputState& input, bool force);
    void spawnBurst(float x, float z, Rgba color, int count, float speed);
    void toast(const std::string& message);

    net::PacketStream stream_;
    int playerId_ = 0;
    std::string playerName_;
    ClientWorld world_;
    bool connected_ = false;
    bool failed_ = false;
    std::string error_;
    uint32_t sequence_ = 1;
    float sendAccumulator_ = 0.0f;
    uint32_t previousButtons_ = 0;
    float pingAccumulator_ = 0.0f;
    uint32_t pendingPingMs_ = 0;
    uint32_t pingSentAt_ = 0;
    float noSnapshotTime_ = 0.0f;
    Rng fxRng_{0x51F15EEDu};
};

}  // namespace gamza::client
