#include "gamza/sim.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gamza::server {
namespace {

constexpr int kPlayerMaxHp = 120;
constexpr float kPlayerReviveSeconds = 2.4f;
constexpr float kPlayerBleedoutSeconds = 28.0f;
constexpr float kGateChannelSeconds = 1.2f;
constexpr float kWipeSeconds = 4.0f;
constexpr float kAttackRange = 2.35f;
constexpr float kAttackHalfAngle = 1.12f;

Vec2 forwardFromYaw(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }

Vec2 rotate(Vec2 v, float radians) {
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    return {v.x * c - v.y * s, v.x * s + v.y * c};
}

}  // namespace

SimWorld::SimWorld(uint32_t runSeed)
    : seed_(runSeed == 0 ? 1u : runSeed), floor_(1), rng_(static_cast<uint64_t>(runSeed) * 7919u + 17u) {
    resetFloor(1, seed_);
}

void SimWorld::reset(int floorNumber) {
    resetFloor(std::max(1, floorNumber), seed_);
}

SimWorld::MonsterStats SimWorld::statsFor(uint8_t type, int floorNumber) {
    MonsterStats stats{};
    switch (type) {
        case 1:
            stats = {115, 17, 1.85f, 0.44f, 1.55f, 0.62f, 0.78f, 9.0f};
            break;
        case 2:
            stats = {72, 12, 2.30f, 0.33f, 1.42f, 0.46f, 0.62f, 11.0f};
            break;
        case 0:
        default:
            stats = {38, 8, 2.90f, 0.26f, 1.15f, 0.34f, 0.50f, 10.0f};
            break;
    }
    const float floorScale = 1.0f + static_cast<float>(std::max(0, floorNumber - 1)) * 0.19f;
    stats.hp = std::max(1, static_cast<int>(std::lround(stats.hp * floorScale)));
    stats.damage += std::max(0, floorNumber - 1) * 2;
    stats.speed += std::min(0.6f, static_cast<float>(floorNumber - 1) * 0.035f);
    return stats;
}

void SimWorld::resetFloor(int floorNumber, uint32_t newSeed) {
    floor_ = std::max(1, floorNumber);
    seed_ = newSeed == 0 ? 1u : newSeed;
    cleared_ = false;
    wipeTimer_ = 0.0f;
    descendTimer_ = 0.0f;
    monsters_.clear();
    pickups_.clear();
    dungeon_ = generateDungeon(seed_, floor_);
    spawnMonsters();

    for (int i = 0; i < kMaxPlayers; ++i) {
        PlayerRuntime& player = players_[static_cast<std::size_t>(i)];
        if (!player.connected) continue;
        player.pos = spawnPointFor(i + 1);
        player.yaw = 0.0f;
        player.hp = kPlayerMaxHp;
        player.maxHp = kPlayerMaxHp;
        player.stamina = 100.0f;
        player.downed = false;
        player.reviveProgress = 0.0f;
        player.bleedout = 0.0f;
        player.attackCooldown = 0.0f;
        player.dodgeCooldown = 0.0f;
        player.dodgeTime = 0.0f;
        player.invulnerable = 1.5f;
        player.attackAnim = 0.0f;
        player.descendHold = 0.0f;
        player.walkPhase = 0.0f;
        player.currentSpeed = 0.0f;
        player.input = {};
        player.previousButtons = 0;
        player.attackQueued = false;
        player.dodgeQueued = false;
    }
}

void SimWorld::spawnMonsters() {
    for (const MonsterSpawn& spawn : dungeon_.monsterSpawns) {
        const MonsterStats stats = statsFor(spawn.type, floor_);
        MonsterRuntime monster;
        monster.id = nextMonsterId_++;
        monster.type = spawn.type;
        monster.pos = spawn.pos;
        monster.home = spawn.pos;
        monster.hp = stats.hp;
        monster.maxHp = stats.hp;
        monster.state = proto::MonsterIdle;
        monster.phase = rng_.nextFloat() * 6.28f;
        monsters_.push_back(monster);
    }
}

Vec2 SimWorld::spawnPointFor(int id) const {
    Vec2 point = dungeon_.spawn;
    if (id == 1) point.x -= 0.42f;
    if (id == 2) point.x += 0.42f;
    if (circleBlocked(dungeon_, point, kPlayerRadius)) point = dungeon_.spawn;
    return point;
}

int SimWorld::addPlayer() {
    for (int i = 0; i < kMaxPlayers; ++i) {
        PlayerRuntime& player = players_[static_cast<std::size_t>(i)];
        if (player.connected) continue;
        player = PlayerRuntime{};
        player.connected = true;
        player.maxHp = kPlayerMaxHp;
        player.hp = kPlayerMaxHp;
        player.stamina = 100.0f;
        player.pos = spawnPointFor(i + 1);
        player.invulnerable = 2.0f;
        return i + 1;
    }
    return -1;
}

void SimWorld::removePlayer(int id) {
    if (id < 1 || id > kMaxPlayers) return;
    PlayerRuntime& player = players_[static_cast<std::size_t>(id - 1)];
    player.connected = false;
    player.downed = false;
    player.reviveProgress = 0.0f;
}

void SimWorld::setInput(int id, const proto::Input& input) {
    if (id < 1 || id > kMaxPlayers) return;
    PlayerRuntime& player = players_[static_cast<std::size_t>(id - 1)];
    if (!player.connected) return;
    if (input.sequence < player.input.sequence) return;
    const uint32_t pressed = input.buttons & ~player.previousButtons;
    if ((pressed & proto::ButtonAttack) != 0) player.attackQueued = true;
    if ((pressed & proto::ButtonDodge) != 0) player.dodgeQueued = true;
    player.input = input;
    player.previousButtons = input.buttons;
    player.sinceInput = 0.0f;
}

bool SimWorld::hasPlayer(int id) const {
    if (id < 1 || id > kMaxPlayers) return false;
    return players_[static_cast<std::size_t>(id - 1)].connected;
}

int SimWorld::playerCount() const {
    int count = 0;
    for (const PlayerRuntime& player : players_) count += player.connected ? 1 : 0;
    return count;
}

int SimWorld::livingPlayers() const {
    int count = 0;
    for (const PlayerRuntime& player : players_) {
        if (player.connected && !player.downed) ++count;
    }
    return count;
}

bool SimWorld::anyLivingMonster() const {
    return std::any_of(monsters_.begin(), monsters_.end(),
                       [](const MonsterRuntime& monster) { return monster.alive; });
}

void SimWorld::addEvent(uint8_t type, uint8_t flags, uint16_t a, int16_t value, Vec2 pos) {
    if (events_.size() >= proto::kMaxEventsWire) return;
    proto::EventSnapshot event;
    event.type = type;
    event.flags = flags;
    event.a = a;
    event.value = value;
    event.x = pos.x;
    event.z = pos.y;
    events_.push_back(event);
}

void SimWorld::tick(float dt) {
    if (dt <= 0.0f) return;
    dt = std::min(dt, 0.1f);
    for (int i = 0; i < kMaxPlayers; ++i) {
        PlayerRuntime& player = players_[static_cast<std::size_t>(i)];
        if (player.connected) updatePlayer(player, i + 1, dt);
    }
    updateMonsters(dt);
    updatePickups(dt);
    tickDescend(dt);
    checkWipe(dt);

    if (!cleared_ && !anyLivingMonster() && playerCount() > 0) {
        cleared_ = true;
        addEvent(proto::EventGateOpen, 0, 0, static_cast<int16_t>(floor_), dungeon_.gate);
    }
}

void SimWorld::updatePlayer(PlayerRuntime& player, int id, float dt) {
    player.attackCooldown = std::max(0.0f, player.attackCooldown - dt);
    player.dodgeCooldown = std::max(0.0f, player.dodgeCooldown - dt);
    player.invulnerable = std::max(0.0f, player.invulnerable - dt);
    player.attackAnim = std::max(0.0f, player.attackAnim - dt);
    player.hitFlash = std::max(0.0f, player.hitFlash - dt);
    player.sinceInput += dt;

    if (player.downed) {
        player.currentSpeed = 0.0f;
        player.bleedout -= dt;
        if (player.bleedout <= 0.0f) {
            player.downed = false;
            player.hp = kPlayerMaxHp / 2;
            player.reviveProgress = 0.0f;
            player.invulnerable = 2.5f;
            player.pos = spawnPointFor(id);
            addEvent(proto::EventPlayerRespawn, 0, static_cast<uint16_t>(id),
                     static_cast<int16_t>(player.hp), player.pos);
        }
        player.attackQueued = false;
        player.dodgeQueued = false;
        return;
    }

    Vec2 wish{player.input.moveX, player.input.moveZ};
    const float wishLength = length(wish);
    if (wishLength > 1.0f) wish = wish * (1.0f / wishLength);
    const bool wantsMove = wishLength > 0.05f;
    const bool sprinting = (player.input.buttons & proto::ButtonSprint) != 0 && wantsMove &&
                           player.stamina > 1.0f;
    const float speed = sprinting ? playerSprintSpeed() : playerWalkSpeed();

    if (sprinting) {
        player.stamina = std::max(0.0f, player.stamina - 22.0f * dt);
    } else {
        player.stamina = std::min(100.0f, player.stamina + 17.0f * dt);
    }

    if (player.dodgeQueued && player.dodgeCooldown <= 0.0f && player.stamina >= 20.0f) {
        player.dodgeDirection = wantsMove ? normalized(wish) : forwardFromYaw(player.yaw);
        player.dodgeTime = 0.22f;
        player.dodgeCooldown = 0.58f;
        player.invulnerable = std::max(player.invulnerable, 0.28f);
        player.stamina -= 20.0f;
    }
    player.dodgeQueued = false;

    const Vec2 forward = forwardFromYaw(player.input.yaw);
    const Vec2 right{-std::cos(player.input.yaw), std::sin(player.input.yaw)};
    const Vec2 worldWish = forward * wish.y + right * wish.x;

    Vec2 delta;
    if (player.dodgeTime > 0.0f) {
        player.dodgeTime = std::max(0.0f, player.dodgeTime - dt);
        delta = player.dodgeDirection * (13.0f * dt);
        player.currentSpeed = 13.0f;
        player.walkPhase += dt * 16.0f;
    } else {
        delta = worldWish * (speed * dt);
        player.currentSpeed = wantsMove ? speed : 0.0f;
        if (wantsMove) player.walkPhase += dt * (speed + 2.0f);
    }

    player.pos = moveWithCollision(dungeon_, player.pos, delta, kPlayerRadius);
    player.yaw = wrapAngle(player.input.yaw);

    if (player.attackQueued && player.attackCooldown <= 0.0f) {
        performAttack(player, id);
        player.attackCooldown = 0.40f;
        player.attackAnim = 0.22f;
    }
    player.attackQueued = false;

    if ((player.input.buttons & proto::ButtonInteract) != 0) {
        for (int i = 0; i < kMaxPlayers; ++i) {
            PlayerRuntime& ally = players_[static_cast<std::size_t>(i)];
            if (!ally.connected || !ally.downed || i + 1 == id) continue;
            if (distance(player.pos, ally.pos) > 2.0f) continue;
            ally.reviveProgress = std::min(1.0f, ally.reviveProgress + dt / kPlayerReviveSeconds);
            if (ally.reviveProgress >= 1.0f) {
                ally.downed = false;
                ally.hp = std::max(1, ally.maxHp / 2);
                ally.bleedout = 0.0f;
                ally.reviveProgress = 0.0f;
                ally.invulnerable = 2.0f;
                addEvent(proto::EventPlayerRevived, 0, static_cast<uint16_t>(i + 1),
                         static_cast<int16_t>(ally.hp), ally.pos);
            }
        }
    }
}

void SimWorld::performAttack(PlayerRuntime& player, int id) {
    (void)id;
    const Vec2 forward = forwardFromYaw(player.yaw);
    for (MonsterRuntime& monster : monsters_) {
        if (!monster.alive) continue;
        const MonsterStats stats = statsFor(monster.type, floor_);
        if (!inMeleeArc(player.pos, forward, monster.pos, kAttackRange, kAttackHalfAngle,
                        stats.radius)) {
            continue;
        }
        if (!lineOfSight(dungeon_, player.pos, monster.pos)) continue;
        bool critical = false;
        const int damage = rollMeleeDamage(rng_, floor_, &critical);
        monster.hp -= damage;
        monster.hitFlash = 0.16f;
        const Vec2 push = normalized(monster.pos - player.pos) * 0.42f;
        monster.pos = moveWithCollision(dungeon_, monster.pos, push, stats.radius);
        addEvent(proto::EventHit, critical ? 1 : 0, monster.id,
                 static_cast<int16_t>(damage), monster.pos);
        if (monster.hp <= 0) {
            monster.alive = false;
            addEvent(proto::EventMonsterDied, monster.type, monster.id, 0, monster.pos);
            if (rng_.chance(0.42f)) {
                PickupRuntime pickup;
                pickup.id = nextPickupId_++;
                pickup.kind = 0;
                pickup.pos = monster.pos;
                pickup.phase = rng_.nextFloat() * 6.28f;
                pickups_.push_back(pickup);
            }
        }
    }
    monsters_.erase(std::remove_if(monsters_.begin(), monsters_.end(),
                                   [](const MonsterRuntime& monster) { return !monster.alive; }),
                    monsters_.end());
}

void SimWorld::damagePlayer(PlayerRuntime& player, int id, int damage) {
    if (!player.connected || player.downed || player.invulnerable > 0.0f) return;
    player.hp -= damage;
    player.hitFlash = 0.2f;
    addEvent(proto::EventPlayerHurt, 0, static_cast<uint16_t>(id),
             static_cast<int16_t>(damage), player.pos);
    if (player.hp <= 0) {
        player.hp = 0;
        player.downed = true;
        player.reviveProgress = 0.0f;
        player.bleedout = kPlayerBleedoutSeconds;
        player.dodgeTime = 0.0f;
        addEvent(proto::EventPlayerDowned, 0, static_cast<uint16_t>(id), 0, player.pos);
    }
}

void SimWorld::updateMonsters(float dt) {
    for (MonsterRuntime& monster : monsters_) {
        if (!monster.alive) continue;
        monster.attackCooldown = std::max(0.0f, monster.attackCooldown - dt);
        monster.hitFlash = std::max(0.0f, monster.hitFlash - dt);
        monster.phase += dt;
        const MonsterStats stats = statsFor(monster.type, floor_);

        PlayerRuntime* target = nullptr;
        float bestDistance = std::numeric_limits<float>::max();
        if (monster.targetId >= 1 && monster.targetId <= kMaxPlayers) {
            PlayerRuntime& candidate = players_[static_cast<std::size_t>(monster.targetId - 1)];
            if (candidate.connected && !candidate.downed &&
                distance(candidate.pos, monster.pos) < 18.0f) {
                target = &candidate;
                bestDistance = distance(candidate.pos, monster.pos);
            }
        }
        if (!target) {
            for (PlayerRuntime& candidate : players_) {
                if (!candidate.connected || candidate.downed) continue;
                const float dist = distance(candidate.pos, monster.pos);
                if (dist < stats.aggroRange && dist < bestDistance) {
                    bestDistance = dist;
                    target = &candidate;
                }
            }
            monster.targetId = target ? static_cast<int>(target - players_.data()) + 1 : 0;
        }

        if (!target) {
            monster.state = proto::MonsterIdle;
            continue;
        }

        const Vec2 toTarget = target->pos - monster.pos;
        const float dist = length(toTarget);
        monster.yaw = std::atan2(toTarget.x, toTarget.y);

        if (monster.state == proto::MonsterWindup) {
            monster.stateTime -= dt;
            if (monster.stateTime <= 0.0f) {
                if (target->connected && !target->downed && dist <= stats.attackRange + 0.45f &&
                    lineOfSight(dungeon_, monster.pos, target->pos)) {
                    damagePlayer(*target, monster.targetId, stats.damage);
                }
                monster.state = proto::MonsterRecover;
                monster.stateTime = stats.recover;
                monster.attackCooldown = stats.recover;
            }
            continue;
        }
        if (monster.state == proto::MonsterRecover) {
            monster.stateTime -= dt;
            if (monster.stateTime <= 0.0f) monster.state = proto::MonsterChase;
            continue;
        }

        if (dist <= stats.attackRange && monster.attackCooldown <= 0.0f &&
            lineOfSight(dungeon_, monster.pos, target->pos)) {
            monster.state = proto::MonsterWindup;
            monster.stateTime = stats.windup;
            monster.attackCooldown = stats.windup + stats.recover;
            continue;
        }

        monster.state = proto::MonsterChase;
        Vec2 desired = normalized(toTarget);
        // Keep a little personal space so packs do not collapse into one point.
        for (const MonsterRuntime& other : monsters_) {
            if (&other == &monster || !other.alive) continue;
            const Vec2 away = monster.pos - other.pos;
            const float awayLength = length(away);
            if (awayLength > 0.01f && awayLength < 0.9f) {
                desired += normalized(away) * (1.0f - awayLength / 0.9f);
            }
        }
        desired = normalized(desired);
        const Vec2 before = monster.pos;
        monster.pos = moveWithCollision(dungeon_, monster.pos, desired * (stats.speed * dt),
                                        stats.radius);
        const float moved = distance(before, monster.pos);
        if (moved < stats.speed * dt * 0.25f) {
            // Very small steering fallback: slide around the corner.
            const float angles[] = {0.85f, -0.85f, 1.55f, -1.55f};
            float bestMoved = moved;
            Vec2 bestPos = monster.pos;
            for (float angle : angles) {
                const Vec2 trial = moveWithCollision(dungeon_, before,
                                                     rotate(desired, angle) * (stats.speed * dt),
                                                     stats.radius);
                const float trialMoved = distance(before, trial);
                if (trialMoved > bestMoved) {
                    bestMoved = trialMoved;
                    bestPos = trial;
                }
            }
            monster.pos = bestPos;
        }
    }
    monsters_.erase(std::remove_if(monsters_.begin(), monsters_.end(),
                                   [](const MonsterRuntime& monster) { return !monster.alive; }),
                    monsters_.end());
}

void SimWorld::updatePickups(float dt) {
    for (PickupRuntime& pickup : pickups_) {
        pickup.life -= dt;
        pickup.phase += dt;
    }
    for (std::size_t p = 0; p < pickups_.size();) {
        bool collected = false;
        if (pickups_[p].life > 0.0f) {
            for (PlayerRuntime& player : players_) {
                if (!player.connected || player.downed) continue;
                if (distance(player.pos, pickups_[p].pos) > 0.72f) continue;
                if (player.hp >= player.maxHp) continue;
                const int heal = std::min(30, player.maxHp - player.hp);
                player.hp += heal;
                addEvent(proto::EventPickup, pickups_[p].kind, 0, static_cast<int16_t>(heal),
                         pickups_[p].pos);
                collected = true;
                break;
            }
        }
        if (collected || pickups_[p].life <= 0.0f) {
            pickups_.erase(pickups_.begin() + static_cast<std::ptrdiff_t>(p));
        } else {
            ++p;
        }
    }
}

void SimWorld::tickDescend(float dt) {
    if (!cleared_) {
        descendTimer_ = 0.0f;
        return;
    }
    bool nearGate = false;
    for (const PlayerRuntime& player : players_) {
        if (!player.connected || player.downed) continue;
        if (distance(player.pos, dungeon_.gate) <= 1.35f) {
            nearGate = true;
            break;
        }
    }
    if (!nearGate) {
        descendTimer_ = 0.0f;
        return;
    }
    descendTimer_ += dt;
    if (descendTimer_ < kGateChannelSeconds) return;

    const Vec2 oldGate = dungeon_.gate;
    const int nextFloor = floor_ + 1;
    const uint32_t nextSeed = hash32(seed_ ^ (static_cast<uint32_t>(nextFloor) * 0x9e3779b9u));
    resetFloor(nextFloor, nextSeed);
    addEvent(proto::EventDescend, 0, 0, static_cast<int16_t>(nextFloor), oldGate);
    descendTimer_ = 0.0f;
}

void SimWorld::checkWipe(float dt) {
    const int connected = playerCount();
    if (connected == 0) {
        wipeTimer_ = 0.0f;
        return;
    }
    if (livingPlayers() > 0) {
        wipeTimer_ = 0.0f;
        return;
    }
    wipeTimer_ += dt;
    if (wipeTimer_ < kWipeSeconds) return;
    const Vec2 oldGate = dungeon_.gate;
    resetFloor(floor_, seed_);
    addEvent(proto::EventWipe, 0, 0, 0, oldGate);
    wipeTimer_ = 0.0f;
}

proto::Snapshot SimWorld::buildSnapshot(uint32_t tick, uint32_t nowMs) {
    proto::Snapshot snapshot;
    snapshot.tick = tick;
    snapshot.seed = seed_;
    snapshot.serverTimeMs = nowMs;
    snapshot.floor = static_cast<uint16_t>(floor_);
    snapshot.cleared = cleared_ ? 1 : 0;

    for (int i = 0; i < kMaxPlayers; ++i) {
        const PlayerRuntime& player = players_[static_cast<std::size_t>(i)];
        if (!player.connected) continue;
        proto::PlayerSnapshot out;
        out.id = static_cast<uint8_t>(i + 1);
        out.flags = 0;
        if (player.downed) out.flags |= proto::PlayerDowned;
        if (player.attackAnim > 0.0f) out.flags |= proto::PlayerAttacking;
        if (player.dodgeTime > 0.0f) out.flags |= proto::PlayerDodging;
        if (player.currentSpeed > playerWalkSpeed() + 0.1f) out.flags |= proto::PlayerSprinting;
        if (player.invulnerable > 0.0f) out.flags |= proto::PlayerInvulnerable;
        out.stamina = static_cast<uint8_t>(clampf(player.stamina, 0.0f, 100.0f));
        out.revivePercent = static_cast<uint8_t>(
            clampf(player.reviveProgress * 100.0f, 0.0f, 100.0f));
        out.x = player.pos.x;
        out.z = player.pos.y;
        out.yaw = player.yaw;
        out.hp = static_cast<uint16_t>(std::max(0, player.hp));
        out.maxHp = static_cast<uint16_t>(std::max(1, player.maxHp));
        snapshot.players.push_back(out);
    }

    for (const MonsterRuntime& monster : monsters_) {
        if (!monster.alive) continue;
        proto::MonsterSnapshot out;
        out.id = monster.id;
        out.type = monster.type;
        out.state = monster.state;
        out.x = monster.pos.x;
        out.z = monster.pos.y;
        out.yaw = monster.yaw;
        out.hp = static_cast<uint16_t>(std::max(0, monster.hp));
        out.maxHp = static_cast<uint16_t>(std::max(1, monster.maxHp));
        snapshot.monsters.push_back(out);
    }

    for (const PickupRuntime& pickup : pickups_) {
        proto::PickupSnapshot out;
        out.id = pickup.id;
        out.kind = pickup.kind;
        out.x = pickup.pos.x;
        out.z = pickup.pos.y;
        snapshot.pickups.push_back(out);
    }

    snapshot.events = events_;
    events_.clear();
    return snapshot;
}

}  // namespace gamza::server
