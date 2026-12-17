#include "doctest/doctest.h"

#include "gamza/sim.h"

using namespace gamza;
using namespace gamza::server;

TEST_CASE("Simulation seats two players and rejects a third") {
    SimWorld world(1234);
    CHECK(world.floor() == 1);
    CHECK(world.playerCount() == 0);
    CHECK(world.addPlayer() == 1);
    CHECK(world.addPlayer() == 2);
    CHECK(world.addPlayer() == -1);
    CHECK(world.playerCount() == 2);
    CHECK(world.hasPlayer(1));
    CHECK(world.hasPlayer(2));

    proto::Snapshot snapshot = world.buildSnapshot(1, 100);
    REQUIRE(snapshot.players.size() == 2);
    CHECK(snapshot.players[0].id == 1);
    CHECK(snapshot.players[1].id == 2);
    CHECK(snapshot.seed == 1234);
    CHECK(snapshot.monsters.size() >= 7);
}

TEST_CASE("Movement input is applied on the server") {
    SimWorld world(77);
    const int id = world.addPlayer();
    REQUIRE(id == 1);
    const proto::Snapshot before = world.buildSnapshot(1, 0);
    REQUIRE(before.players.size() == 1);
    const float startZ = before.players[0].z;

    proto::Input input;
    input.sequence = 1;
    input.moveZ = 1.0f;
    input.yaw = 0.0f;
    input.buttons = proto::ButtonSprint;
    world.setInput(id, input);
    for (int i = 0; i < 30; ++i) world.tick(1.0f / 30.0f);

    const proto::Snapshot after = world.buildSnapshot(2, 1000);
    REQUIRE(after.players.size() == 1);
    CHECK(after.players[0].z > startZ + 0.5f);
    CHECK(after.players[0].stamina < 100);
}

TEST_CASE("Strafe follows the screen-right convention") {
    SimWorld world(77);
    const int id = world.addPlayer();
    REQUIRE(id == 1);
    const proto::Snapshot before = world.buildSnapshot(1, 0);
    REQUIRE(before.players.size() == 1);
    const float startX = before.players[0].x;

    proto::Input input;
    input.sequence = 1;
    input.moveX = 1.0f;  // D
    input.yaw = 0.0f;    // camera looks toward +Z
    world.setInput(id, input);
    for (int i = 0; i < 10; ++i) world.tick(1.0f / 30.0f);

    const proto::Snapshot after = world.buildSnapshot(2, 1000);
    REQUIRE(after.players.size() == 1);
    // With raylib's right-handed camera looking down +Z, screen-right is -X.
    CHECK(after.players[0].x < startX - 0.2f);
}

TEST_CASE("Disconnect removes the player from snapshots") {
    SimWorld world(5);
    world.addPlayer();
    world.addPlayer();
    world.removePlayer(1);
    CHECK(world.playerCount() == 1);
    const proto::Snapshot snapshot = world.buildSnapshot(3, 0);
    REQUIRE(snapshot.players.size() == 1);
    CHECK(snapshot.players[0].id == 2);
}

TEST_CASE("The same seed and inputs produce the same world") {
    SimWorld a(991);
    SimWorld b(991);
    a.addPlayer();
    b.addPlayer();
    proto::Input input;
    input.sequence = 1;
    input.moveZ = 0.5f;
    input.moveX = 0.25f;
    input.yaw = 0.3f;
    a.setInput(1, input);
    b.setInput(1, input);
    for (int i = 0; i < 60; ++i) {
        a.tick(1.0f / 30.0f);
        b.tick(1.0f / 30.0f);
    }
    const proto::Snapshot sa = a.buildSnapshot(60, 0);
    const proto::Snapshot sb = b.buildSnapshot(60, 0);
    REQUIRE(sa.players.size() == 1);
    REQUIRE(sb.players.size() == 1);
    CHECK(sa.players[0].x == doctest::Approx(sb.players[0].x));
    CHECK(sa.players[0].z == doctest::Approx(sb.players[0].z));
    CHECK(sa.monsters.size() == sb.monsters.size());
}

TEST_CASE("Snapshot events are drained once") {
    SimWorld world(11);
    world.addPlayer();
    world.tick(1.0f / 30.0f);
    const proto::Snapshot first = world.buildSnapshot(1, 0);
    (void)first;
    const proto::Snapshot second = world.buildSnapshot(2, 50);
    CHECK(second.events.empty());
}
