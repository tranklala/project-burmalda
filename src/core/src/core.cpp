#include "gamza/core.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <queue>
#include <string>

namespace gamza {
namespace {

constexpr float kEpsilon = 1.0e-6f;

int floorToCell(float v) { return static_cast<int>(std::floor(v)); }

void carveRect(Dungeon& d, int x0, int y0, int x1, int y1) {
    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            if (x > 1 && y > 1 && x < d.width - 2 && y < d.height - 2) {
                d.setCell(x, y, Cell::Floor);
            }
        }
    }
}

void carveCorridor(Dungeon& d, Rng& rng, Vec2 a, Vec2 b) {
    const int ax = static_cast<int>(a.x);
    const int ay = static_cast<int>(a.y);
    const int bx = static_cast<int>(b.x);
    const int by = static_cast<int>(b.y);
    if (rng.chance(0.5f)) {
        carveRect(d, ax, ay, bx, ay);
        carveRect(d, bx, ay, bx, by);
    } else {
        carveRect(d, ax, ay, ax, by);
        carveRect(d, ax, by, bx, by);
    }
}

bool cellIsSpawnable(const Dungeon& d, int x, int y) {
    if (!d.isWalkable(x, y)) return false;
    // Keep one cell away from the outer wall so monsters cannot hug geometry.
    return x > 1 && y > 1 && x < d.width - 2 && y < d.height - 2;
}

bool roomFits(const std::vector<Room>& rooms, const Room& candidate, int padding) {
    for (const Room& r : rooms) {
        if (candidate.x - padding < r.x + r.w && candidate.x + candidate.w + padding > r.x &&
            candidate.y - padding < r.y + r.h && candidate.y + candidate.h + padding > r.y) {
            return false;
        }
    }
    return true;
}

std::vector<Vec2> reachableCells(const Dungeon& d, Vec2 start) {
    std::vector<uint8_t> seen(static_cast<std::size_t>(d.width) * d.height, 0);
    std::vector<Vec2> result;
    const int sx = floorToCell(start.x);
    const int sy = floorToCell(start.y);
    if (!d.isWalkable(sx, sy)) return result;
    std::queue<std::pair<int, int>> q;
    q.push({sx, sy});
    seen[static_cast<std::size_t>(sy) * d.width + sx] = 1;
    constexpr int dx[4] = {1, -1, 0, 0};
    constexpr int dy[4] = {0, 0, 1, -1};
    while (!q.empty()) {
        auto [x, y] = q.front();
        q.pop();
        result.push_back({x + 0.5f, y + 0.5f});
        for (int i = 0; i < 4; ++i) {
            const int nx = x + dx[i];
            const int ny = y + dy[i];
            if (nx < 0 || ny < 0 || nx >= d.width || ny >= d.height) continue;
            const std::size_t index = static_cast<std::size_t>(ny) * d.width + nx;
            if (seen[index] || !d.isWalkable(nx, ny)) continue;
            seen[index] = 1;
            q.push({nx, ny});
        }
    }
    return result;
}

}  // namespace

float length(Vec2 v) { return std::sqrt(v.x * v.x + v.y * v.y); }

float distance(Vec2 a, Vec2 b) { return length(b - a); }

float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }

Vec2 normalized(Vec2 v) {
    const float len = length(v);
    if (len < kEpsilon) return {0.0f, 0.0f};
    return {v.x / len, v.y / len};
}

float clampf(float value, float lo, float hi) {
    return std::max(lo, std::min(hi, value));
}

float wrapAngle(float radians) {
    while (radians > kPi) radians -= 2.0f * kPi;
    while (radians < -kPi) radians += 2.0f * kPi;
    return radians;
}

float angleLerp(float from, float to, float t) {
    const float delta = wrapAngle(to - from);
    return wrapAngle(from + delta * clampf(t, 0.0f, 1.0f));
}

float smoothStep(float t) {
    t = clampf(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

uint32_t hash32(uint32_t x) {
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x;
}

uint32_t randomSeed() {
    const auto now = std::chrono::high_resolution_clock::now().time_since_epoch();
    const auto ticks = static_cast<uint64_t>(now.count());
    return hash32(static_cast<uint32_t>(ticks)) ^ hash32(static_cast<uint32_t>(ticks >> 32)) ^
           hash32(static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
}

Rng::Rng(uint64_t seed) : state(seed + 0x9e3779b97f4a7c15ULL) {}

uint32_t Rng::nextU32() {
    state = state * 6364136223846793005ULL + 1442695040888963407ULL;
    const uint32_t x = static_cast<uint32_t>(((state >> 18u) ^ state) >> 27u);
    const uint32_t rot = static_cast<uint32_t>(state >> 59u);
    return (x >> rot) | (x << ((-static_cast<int>(rot)) & 31));
}

float Rng::nextFloat() {
    return static_cast<float>(nextU32() & 0x00ffffffu) / 16777216.0f;
}

int Rng::range(int minInclusive, int maxInclusive) {
    if (maxInclusive < minInclusive) std::swap(minInclusive, maxInclusive);
    const uint32_t span = static_cast<uint32_t>(maxInclusive - minInclusive + 1);
    return minInclusive + static_cast<int>(nextU32() % span);
}

bool Rng::chance(float probability) {
    return nextFloat() < clampf(probability, 0.0f, 1.0f);
}

Dungeon generateDungeon(uint32_t seed, int floorNumber) {
    Dungeon d;
    d.width = kDungeonWidth;
    d.height = kDungeonHeight;
    d.floor = std::max(1, floorNumber);
    d.seed = seed;
    d.cells.assign(static_cast<std::size_t>(d.width) * d.height,
                   static_cast<uint8_t>(Cell::Wall));

    Rng rng(static_cast<uint64_t>(seed) * 0x9e3779b97f4a7c15ULL +
            static_cast<uint64_t>(d.floor) * 0xbf58476d1ce4e5b9ULL);

    const int targetRooms = std::min(14, 8 + std::min(d.floor, 4) + rng.range(0, 2));
    for (int attempt = 0; attempt < 500 && static_cast<int>(d.rooms.size()) < targetRooms;
         ++attempt) {
        const int w = rng.range(5, 9);
        const int h = rng.range(5, 8);
        const int x = rng.range(2, d.width - w - 2);
        const int y = rng.range(2, d.height - h - 2);
        Room room{x, y, w, h};
        if (!roomFits(d.rooms, room, 1)) continue;
        d.rooms.push_back(room);
    }

    // Degenerate-but-safe fallback: even a hostile RNG must never leave the
    // game without a room to spawn in.
    if (d.rooms.empty()) {
        d.rooms.push_back({4, 4, 7, 7});
    }
    if (d.rooms.size() < 2) {
        const Room first = d.rooms.front();
        d.rooms.push_back({std::min(d.width - 12, first.x + 12),
                           std::min(d.height - 12, first.y + 12), 6, 6});
    }

    // The first room is always the safe room; every later room is connected in
    // a random L-shaped chain, then a few extra loops are carved.
    for (const Room& room : d.rooms) {
        carveRect(d, room.x, room.y, room.x + room.w - 1, room.y + room.h - 1);
    }
    for (std::size_t i = 1; i < d.rooms.size(); ++i) {
        carveCorridor(d, rng, d.rooms[i - 1].center(), d.rooms[i].center());
    }
    const int loops = 2 + (d.floor % 2);
    for (int i = 0; i < loops && d.rooms.size() > 3; ++i) {
        const int a = rng.range(0, static_cast<int>(d.rooms.size()) - 1);
        const int b = rng.range(0, static_cast<int>(d.rooms.size()) - 1);
        if (a != b) carveCorridor(d, rng, d.rooms[a].center(), d.rooms[b].center());
    }

    d.spawn = d.rooms.front().center();

    std::size_t gateIndex = 0;
    float bestDistance = -1.0f;
    for (std::size_t i = 1; i < d.rooms.size(); ++i) {
        const float dist = distance(d.spawn, d.rooms[i].center());
        if (dist > bestDistance) {
            bestDistance = dist;
            gateIndex = i;
        }
    }
    d.gate = d.rooms[gateIndex].center();
    const int gateX = floorToCell(d.gate.x);
    const int gateY = floorToCell(d.gate.y);
    d.setCell(gateX, gateY, Cell::Exit);

    // Torches are placed on floor cells adjacent to a wall, mostly in rooms.
    for (const Room& room : d.rooms) {
        int torches = 0;
        for (int attempt = 0; attempt < 24 && torches < 3; ++attempt) {
            const int x = rng.range(room.x, room.x + room.w - 1);
            const int y = rng.range(room.y, room.y + room.h - 1);
            if (!d.isWalkable(x, y)) continue;
            const bool nearWall = !d.isWalkable(x - 1, y) || !d.isWalkable(x + 1, y) ||
                                  !d.isWalkable(x, y - 1) || !d.isWalkable(x, y + 1);
            if (!nearWall) continue;
            const Vec2 pos{x + 0.5f, y + 0.5f};
            bool duplicate = false;
            for (Vec2 t : d.torchSpots) {
                if (distance(t, pos) < 1.5f) { duplicate = true; break; }
            }
            if (duplicate) continue;
            d.torchSpots.push_back(pos);
            ++torches;
        }
    }

    const int monsterCount = std::min(22, 7 + d.floor * 2);
    for (int i = 0; i < monsterCount; ++i) {
        for (int attempt = 0; attempt < 80; ++attempt) {
            if (d.rooms.size() < 2) break;
            const int roomIndex = rng.range(1, static_cast<int>(d.rooms.size()) - 1);
            const Room& room = d.rooms[roomIndex];
            const int x = rng.range(room.x, room.x + room.w - 1);
            const int y = rng.range(room.y, room.y + room.h - 1);
            if (!cellIsSpawnable(d, x, y)) continue;
            const Vec2 pos{x + 0.5f, y + 0.5f};
            if (distance(pos, d.spawn) < 5.0f) continue;
            if (distance(pos, d.gate) < 1.2f) continue;
            bool duplicate = false;
            for (const MonsterSpawn& spawn : d.monsterSpawns) {
                if (distance(spawn.pos, pos) < 0.75f) { duplicate = true; break; }
            }
            if (duplicate) continue;
            uint8_t type = 0;
            const float roll = rng.nextFloat();
            if (roll > 0.80f) type = 2;
            else if (roll > 0.48f) type = 1;
            d.monsterSpawns.push_back({pos, type});
            break;
        }
    }

    return d;
}

bool validateDungeon(const Dungeon& d, std::string* reason) {
    auto fail = [&](const std::string& why) {
        if (reason) *reason = why;
        return false;
    };
    if (d.width <= 2 || d.height <= 2) return fail("dungeon has no usable size");
    if (d.cells.size() != static_cast<std::size_t>(d.width) * d.height) {
        return fail("cell array size does not match dimensions");
    }
    if (d.rooms.size() < 2) return fail("dungeon needs at least two rooms");
    if (!d.isWalkable(d.spawn)) return fail("spawn is not walkable");
    if (!d.isWalkable(d.gate)) return fail("gate is not walkable");
    if (distance(d.spawn, d.gate) < 8.0f) return fail("gate is too close to spawn");

    const std::vector<Vec2> reachable = reachableCells(d, d.spawn);
    if (reachable.size() < static_cast<std::size_t>(d.width + d.height)) {
        return fail("walkable area is implausibly small");
    }
    auto canReach = [&](Vec2 p) {
        const int px = floorToCell(p.x);
        const int py = floorToCell(p.y);
        for (Vec2 c : reachable) {
            if (floorToCell(c.x) == px && floorToCell(c.y) == py) return true;
        }
        return false;
    };
    for (const Room& room : d.rooms) {
        if (!canReach(room.center())) return fail("a room is disconnected from spawn");
    }
    for (const MonsterSpawn& spawn : d.monsterSpawns) {
        if (!d.isWalkable(spawn.pos)) return fail("monster spawn is inside a wall");
        if (!canReach(spawn.pos)) return fail("monster spawn is disconnected from spawn");
        if (spawn.type > 2) return fail("unknown monster type");
    }
    return true;
}

bool circleBlocked(const Dungeon& d, Vec2 position, float radius) {
    const int minX = floorToCell(position.x - radius);
    const int maxX = floorToCell(position.x + radius);
    const int minY = floorToCell(position.y - radius);
    const int maxY = floorToCell(position.y + radius);
    const float r2 = radius * radius;
    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            if (d.isWalkable(x, y)) continue;
            const float closestX = clampf(position.x, static_cast<float>(x),
                                          static_cast<float>(x + 1));
            const float closestY = clampf(position.y, static_cast<float>(y),
                                          static_cast<float>(y + 1));
            const float dx = position.x - closestX;
            const float dy = position.y - closestY;
            if (dx * dx + dy * dy < r2 - 1.0e-7f) return true;
        }
    }
    return false;
}

Vec2 moveWithCollision(const Dungeon& d, Vec2 position, Vec2 delta, float radius) {
    const float len = length(delta);
    if (len < kEpsilon) return position;
    // Avoid an unbounded loop on corrupt input, but 128 steps is far beyond any
    // legal dash (0.4 m per tick).
    const int steps = std::min(128, std::max(1, static_cast<int>(std::ceil(len / 0.18f))));
    const Vec2 step = delta * (1.0f / static_cast<float>(steps));
    Vec2 out = position;
    for (int i = 0; i < steps; ++i) {
        Vec2 next{out.x + step.x, out.y};
        if (!circleBlocked(d, next, radius)) out = next;
        next = {out.x, out.y + step.y};
        if (!circleBlocked(d, next, radius)) out = next;
    }
    return out;
}

bool lineOfSight(const Dungeon& d, Vec2 from, Vec2 to) {
    const Vec2 delta = to - from;
    const float len = length(delta);
    if (len < kEpsilon) return d.isWalkable(from);
    const int steps = std::max(1, static_cast<int>(std::ceil(len / 0.06f)));
    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const Vec2 p = from + delta * t;
        if (!d.isWalkable(p)) return false;
    }
    return true;
}

bool inMeleeArc(Vec2 attacker, Vec2 forward, Vec2 target, float range,
                float halfAngleRadians, float targetRadius) {
    const Vec2 toTarget = target - attacker;
    const float dist = length(toTarget);
    if (dist > range + targetRadius) return false;
    if (dist < 0.05f) return true;
    const Vec2 dir = normalized(forward);
    if (length(dir) < 0.5f) return true;
    const float cosine = clampf(dot(dir, toTarget * (1.0f / dist)), -1.0f, 1.0f);
    return cosine >= std::cos(clampf(halfAngleRadians, 0.0f, kPi));
}

int rollMeleeDamage(Rng& rng, int floorNumber, bool* critical) {
    const int f = std::max(1, floorNumber);
    int damage = 15 + f * 2 + rng.range(0, 7);
    const bool crit = rng.chance(0.15f);
    if (crit) damage = static_cast<int>(std::lround(static_cast<float>(damage) * 1.8f));
    if (critical) *critical = crit;
    return std::max(1, damage);
}

float playerWalkSpeed() { return 4.25f; }
float playerSprintSpeed() { return 6.4f; }

}  // namespace gamza
