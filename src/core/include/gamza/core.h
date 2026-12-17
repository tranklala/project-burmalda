// Ashen Depths - shared game core.
// This is the dynamic library boundary: all gameplay rules live here and are
// used by the server, the client (prediction) and the unit tests.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#if defined(_WIN32)
#  if defined(GAMZA_CORE_BUILD)
#    define GAMZA_API __declspec(dllexport)
#  else
#    define GAMZA_API __declspec(dllimport)
#  endif
#else
#  define GAMZA_API __attribute__((visibility("default")))
#endif

namespace gamza {

constexpr int kMaxPlayers = 2;
constexpr int kDungeonWidth = 45;
constexpr int kDungeonHeight = 45;
constexpr float kPi = 3.14159265358979323846f;
constexpr float kPlayerRadius = 0.28f;

// World coordinates are in metres. X is east, Y is north (mapped to +Z in
// raylib), and one dungeon cell is exactly 1x1 metre. Cell (x, y) covers
// [x, x+1] x [y, y+1], so its centre is (x + 0.5, y + 0.5).
struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
inline Vec2 operator*(Vec2 v, float s) { return {v.x * s, v.y * s}; }
inline Vec2 operator*(float s, Vec2 v) { return {v.x * s, v.y * s}; }
inline Vec2& operator+=(Vec2& a, Vec2 b) { a = a + b; return a; }
inline Vec2& operator-=(Vec2& a, Vec2 b) { a = a - b; return a; }

GAMZA_API float length(Vec2 v);
GAMZA_API float distance(Vec2 a, Vec2 b);
GAMZA_API float dot(Vec2 a, Vec2 b);
GAMZA_API Vec2 normalized(Vec2 v);
GAMZA_API float clampf(float value, float lo, float hi);
GAMZA_API float wrapAngle(float radians);
GAMZA_API float angleLerp(float from, float to, float t);
GAMZA_API float smoothStep(float t);
GAMZA_API uint32_t hash32(uint32_t x);
GAMZA_API uint32_t randomSeed();

// Small deterministic PCG32. Deterministic generation is important: the
// client regenerates the same dungeon from the seed the server sends.
struct Rng {
    uint64_t state = 0x853c49e6748fea9bULL;

    GAMZA_API explicit Rng(uint64_t seed = 0x853c49e6748fea9bULL);
    GAMZA_API uint32_t nextU32();
    GAMZA_API float nextFloat();                    // [0, 1)
    GAMZA_API int range(int minInclusive, int maxInclusive);
    GAMZA_API bool chance(float probability);
};

enum class Cell : uint8_t {
    Wall = 0,
    Floor = 1,
    Door = 2,
    Exit = 3,
};

struct Room {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    // Always the centre of a cell, never a cell boundary (important for even sizes).
    Vec2 center() const { return {x + static_cast<float>(w / 2) + 0.5f,
                                  y + static_cast<float>(h / 2) + 0.5f}; }
    bool containsCell(int cx, int cy) const {
        return cx >= x && cx < x + w && cy >= y && cy < y + h;
    }
    bool overlaps(const Room& other) const {
        return x < other.x + other.w && x + w > other.x &&
               y < other.y + other.h && y + h > other.y;
    }
};

struct MonsterSpawn {
    Vec2 pos;
    uint8_t type = 0;
};

struct Dungeon {
    int width = 0;
    int height = 0;
    int floor = 1;
    uint32_t seed = 0;
    std::vector<uint8_t> cells;
    std::vector<Room> rooms;
    Vec2 spawn;
    Vec2 gate;
    std::vector<MonsterSpawn> monsterSpawns;
    std::vector<Vec2> torchSpots;

    Cell cellAt(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) return Cell::Wall;
        return static_cast<Cell>(cells[static_cast<std::size_t>(y) * width + x]);
    }
    void setCell(int x, int y, Cell cell) {
        if (x < 0 || y < 0 || x >= width || y >= height) return;
        cells[static_cast<std::size_t>(y) * width + x] = static_cast<uint8_t>(cell);
    }
    bool isWalkable(int x, int y) const {
        const Cell c = cellAt(x, y);
        return c == Cell::Floor || c == Cell::Door || c == Cell::Exit;
    }
    bool isWalkable(Vec2 p) const {
        return isWalkable(static_cast<int>(p.x), static_cast<int>(p.y));
    }
};

// Generates a connected dungeon with rooms, corridors, torches and monster
// spawn points. The same (seed, floor) always produces the same dungeon.
GAMZA_API Dungeon generateDungeon(uint32_t seed, int floor);
GAMZA_API bool validateDungeon(const Dungeon& dungeon, std::string* reason = nullptr);

// Circle-vs-grid movement with wall sliding and sub-stepping, so high-speed
// dashes cannot tunnel through a one-cell wall.
GAMZA_API bool circleBlocked(const Dungeon& dungeon, Vec2 position, float radius);
GAMZA_API Vec2 moveWithCollision(const Dungeon& dungeon, Vec2 position, Vec2 delta,
                                 float radius);
GAMZA_API bool lineOfSight(const Dungeon& dungeon, Vec2 from, Vec2 to);

// Melee attacks use a cone in front of the attacker. The target's body radius
// is taken into account so large brutes can be hit at the edge of the arc.
GAMZA_API bool inMeleeArc(Vec2 attacker, Vec2 forward, Vec2 target, float range,
                          float halfAngleRadians, float targetRadius = 0.0f);
GAMZA_API int rollMeleeDamage(Rng& rng, int floor, bool* critical = nullptr);

// The player-facing speed values also drive client-side prediction, so the
// server and client cannot silently drift apart.
GAMZA_API float playerWalkSpeed();
GAMZA_API float playerSprintSpeed();

}  // namespace gamza
