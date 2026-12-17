#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "gamza/core.h"
#include "gamza/protocol.h"
#include "gamza/net.h"

using namespace gamza;

namespace {

Dungeon makeBox() {
    Dungeon d;
    d.width = 6;
    d.height = 6;
    d.floor = 1;
    d.cells.assign(static_cast<std::size_t>(d.width) * d.height,
                   static_cast<uint8_t>(Cell::Wall));
    for (int y = 1; y <= 3; ++y) {
        for (int x = 1; x <= 3; ++x) d.setCell(x, y, Cell::Floor);
    }
    d.spawn = {2.5f, 2.5f};
    d.gate = {2.5f, 2.5f};
    d.rooms.push_back({1, 1, 3, 3});
    return d;
}

}  // namespace

TEST_CASE("Rng is deterministic and bounded") {
    Rng a(12345);
    Rng b(12345);
    for (int i = 0; i < 100; ++i) CHECK(a.nextU32() == b.nextU32());

    Rng r(99);
    for (int i = 0; i < 1000; ++i) {
        const int value = r.range(-3, 7);
        CHECK(value >= -3);
        CHECK(value <= 7);
        const float f = r.nextFloat();
        CHECK(f >= 0.0f);
        CHECK(f < 1.0f);
    }
}

TEST_CASE("Math helpers wrap and interpolate angles") {
    CHECK(length({3.0f, 4.0f}) == doctest::Approx(5.0f));
    CHECK(wrapAngle(3.0f * kPi) == doctest::Approx(kPi).epsilon(0.001));
    CHECK(angleLerp(3.0f, -3.0f, 0.5f) == doctest::Approx(kPi).epsilon(0.001));
    CHECK(smoothStep(0.0f) == doctest::Approx(0.0f));
    CHECK(smoothStep(1.0f) == doctest::Approx(1.0f));
}

TEST_CASE("Dungeon generation is deterministic per seed and floor") {
    const Dungeon a = generateDungeon(0xA11CE, 3);
    const Dungeon b = generateDungeon(0xA11CE, 3);
    const Dungeon c = generateDungeon(0xA11CF, 3);

    CHECK(a.width == kDungeonWidth);
    CHECK(a.height == kDungeonHeight);
    CHECK(a.cells == b.cells);
    CHECK(a.rooms.size() == b.rooms.size());
    CHECK(a.gate.x == b.gate.x);
    CHECK(a.gate.y == b.gate.y);
    CHECK(a.monsterSpawns.size() == b.monsterSpawns.size());
    CHECK(a.cells != c.cells);
}

TEST_CASE("Every generated dungeon is connected and valid") {
    for (uint32_t seed = 1; seed <= 12; ++seed) {
        for (int floor = 1; floor <= 4; ++floor) {
            const Dungeon d = generateDungeon(seed * 7919u, floor);
            std::string reason;
            INFO("seed=" << seed << " floor=" << floor);
            CHECK(validateDungeon(d, &reason));
            CHECK(reason.empty());
            CHECK(d.rooms.size() >= 2);
            CHECK(d.rooms.size() <= 14);
            CHECK(distance(d.spawn, d.gate) >= 8.0f);
            CHECK(d.isWalkable(d.spawn));
            CHECK(d.cellAt(static_cast<int>(d.gate.x), static_cast<int>(d.gate.y)) ==
                  Cell::Exit);
            CHECK(d.monsterSpawns.size() >= 7);
            CHECK(d.torchSpots.size() >= 2);
            for (const MonsterSpawn& spawn : d.monsterSpawns) {
                CHECK(d.isWalkable(spawn.pos));
                CHECK(spawn.type <= 2);
            }
        }
    }
}

TEST_CASE("Circle collision blocks walls and allows wall sliding") {
    const Dungeon d = makeBox();
    CHECK_FALSE(circleBlocked(d, {2.5f, 2.5f}, 0.28f));
    CHECK(circleBlocked(d, {3.8f, 2.5f}, 0.28f));
    CHECK(circleBlocked(d, {0.5f, 0.5f}, 0.28f));

    const Vec2 stopped = moveWithCollision(d, {2.5f, 2.5f}, {10.0f, 0.0f}, 0.28f);
    CHECK(stopped.x < 4.0f);
    CHECK(stopped.x > 3.0f);
    CHECK(d.isWalkable(stopped));

    const Vec2 slid = moveWithCollision(d, {3.6f, 2.5f}, {0.5f, 0.9f}, 0.28f);
    CHECK(slid.x <= 3.72f + 0.001f);
    CHECK(slid.y > 3.0f);
}

TEST_CASE("Large moves cannot tunnel through walls") {
    const Dungeon d = makeBox();
    Vec2 pos = {2.5f, 2.5f};
    for (int i = 0; i < 20; ++i) {
        pos = moveWithCollision(d, pos, {0.9f, 0.31f}, 0.28f);
        CHECK(d.isWalkable(pos));
        CHECK(pos.x < 4.0f);
    }
}

TEST_CASE("Line of sight stops at walls") {
    const Dungeon d = makeBox();
    CHECK(lineOfSight(d, {1.5f, 1.5f}, {3.5f, 3.5f}));
    CHECK_FALSE(lineOfSight(d, {1.5f, 1.5f}, {4.5f, 1.5f}));
}

TEST_CASE("Melee arc accepts front targets only") {
    const Vec2 attacker{0.0f, 0.0f};
    const Vec2 forward{0.0f, 1.0f};
    CHECK(inMeleeArc(attacker, forward, {0.0f, 1.5f}, 2.0f, 0.8f));
    CHECK(inMeleeArc(attacker, forward, {0.8f, 1.4f}, 2.0f, 0.8f));
    CHECK_FALSE(inMeleeArc(attacker, forward, {0.0f, -1.5f}, 2.0f, 0.8f));
    CHECK_FALSE(inMeleeArc(attacker, forward, {0.0f, 3.0f}, 2.0f, 0.8f));
    // A big brute can be clipped by the edge of the cone's reach.
    CHECK(inMeleeArc(attacker, forward, {0.0f, 2.2f}, 2.0f, 0.5f, 0.4f));
}

TEST_CASE("Melee damage scales with floor and can crit") {
    Rng rng(7);
    int minimum = 9999;
    int maximum = 0;
    bool sawCrit = false;
    for (int i = 0; i < 2000; ++i) {
        bool crit = false;
        const int damage = rollMeleeDamage(rng, 1, &crit);
        minimum = std::min(minimum, damage);
        maximum = std::max(maximum, damage);
        sawCrit = sawCrit || crit;
    }
    CHECK(minimum >= 15);
    CHECK(maximum <= 50);
    CHECK(sawCrit);

    Rng deep(7);
    const int deepDamage = rollMeleeDamage(deep, 8, nullptr);
    CHECK(deepDamage >= 31);
}

TEST_CASE("Player speeds are consistent with prediction") {
    CHECK(playerWalkSpeed() > 3.0f);
    CHECK(playerSprintSpeed() > playerWalkSpeed());
}
