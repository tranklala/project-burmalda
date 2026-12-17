// Authoritative, headless simulation. The server owns all gameplay decisions;
// clients only send inputs and render snapshots.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "gamza/core.h"
#include "gamza/protocol.h"

namespace gamza::server {

struct PlayerRuntime {
    bool connected = false;
    Vec2 pos;
    float yaw = 0.0f;
    int hp = 120;
    int maxHp = 120;
    float stamina = 100.0f;
    bool downed = false;
    float reviveProgress = 0.0f;
    float bleedout = 0.0f;
    float attackCooldown = 0.0f;
    float dodgeCooldown = 0.0f;
    float dodgeTime = 0.0f;
    Vec2 dodgeDirection;
    float invulnerable = 0.0f;
    float attackAnim = 0.0f;
    float hitFlash = 0.0f;
    float descendHold = 0.0f;
    float walkPhase = 0.0f;
    float currentSpeed = 0.0f;
    float sinceInput = 0.0f;
    proto::Input input;
    uint32_t previousButtons = 0;
    bool attackQueued = false;
    bool dodgeQueued = false;
};

struct MonsterRuntime {
    uint16_t id = 0;
    uint8_t type = 0;
    Vec2 pos;
    Vec2 home;
    float yaw = 0.0f;
    int hp = 1;
    int maxHp = 1;
    uint8_t state = proto::MonsterIdle;
    float stateTime = 0.0f;
    float attackCooldown = 0.0f;
    int targetId = 0;
    float hitFlash = 0.0f;
    float phase = 0.0f;
    bool alive = true;
};

struct PickupRuntime {
    uint16_t id = 0;
    uint8_t kind = 0;
    Vec2 pos;
    float life = 25.0f;
    float phase = 0.0f;
};

class SimWorld {
public:
    explicit SimWorld(uint32_t runSeed);

    void reset(int floorNumber);
    int addPlayer();
    void removePlayer(int id);
    void setInput(int id, const proto::Input& input);
    void tick(float dt);

    proto::Snapshot buildSnapshot(uint32_t tick, uint32_t nowMs);
    const Dungeon& dungeon() const { return dungeon_; }
    uint32_t seed() const { return seed_; }
    int floor() const { return floor_; }
    int playerCount() const;
    bool hasPlayer(int id) const;
    bool cleared() const { return cleared_; }

private:
    struct MonsterStats {
        int hp;
        int damage;
        float speed;
        float radius;
        float attackRange;
        float windup;
        float recover;
        float aggroRange;
    };

    static MonsterStats statsFor(uint8_t type, int floorNumber);
    void resetFloor(int floorNumber, uint32_t newSeed);
    void spawnMonsters();
    void updatePlayer(PlayerRuntime& player, int id, float dt);
    void updateMonsters(float dt);
    void updatePickups(float dt);
    void tickDescend(float dt);
    void checkWipe(float dt);
    void performAttack(PlayerRuntime& player, int id);
    void damagePlayer(PlayerRuntime& player, int id, int damage);
    void addEvent(uint8_t type, uint8_t flags, uint16_t a, int16_t value, Vec2 pos);
    Vec2 spawnPointFor(int id) const;
    bool anyLivingMonster() const;
    int livingPlayers() const;

    uint32_t seed_ = 1;
    int floor_ = 1;
    bool cleared_ = false;
    float wipeTimer_ = 0.0f;
    float descendTimer_ = 0.0f;
    uint16_t nextMonsterId_ = 1;
    uint16_t nextPickupId_ = 1;
    Rng rng_;
    Dungeon dungeon_;
    std::array<PlayerRuntime, kMaxPlayers> players_{};
    std::vector<MonsterRuntime> monsters_;
    std::vector<PickupRuntime> pickups_;
    std::vector<proto::EventSnapshot> events_;
};

}  // namespace gamza::server
