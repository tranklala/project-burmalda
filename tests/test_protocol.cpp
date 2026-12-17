#include "doctest/doctest.h"

#include <string>
#include <vector>

#include "gamza/net.h"
#include "gamza/protocol.h"

using namespace gamza;
using namespace gamza::proto;

TEST_CASE("Hello and Welcome round-trip") {
    const std::vector<uint8_t> hello = encodeHello("Mara");
    std::string name;
    std::string error;
    CHECK(decodeHello(hello, name, &error));
    CHECK(name == "Mara");
    CHECK(error.empty());

    Welcome welcome;
    welcome.playerId = 2;
    welcome.seed = 0xDEADBEEF;
    welcome.floor = 7;
    welcome.maxPlayers = 2;
    welcome.spawn = {12.5f, 9.25f};
    Welcome decoded;
    CHECK(decodeWelcome(encodeWelcome(welcome), decoded, &error));
    CHECK(decoded.playerId == 2);
    CHECK(decoded.seed == 0xDEADBEEF);
    CHECK(decoded.floor == 7);
    CHECK(decoded.spawn.x == doctest::Approx(12.5f));
    CHECK(decoded.spawn.y == doctest::Approx(9.25f));
}

TEST_CASE("Input round-trips and validates axes") {
    Input input;
    input.sequence = 1234;
    input.moveX = -0.5f;
    input.moveZ = 0.75f;
    input.yaw = 2.5f;
    input.buttons = ButtonAttack | ButtonInteract;
    Input decoded;
    CHECK(decodeInput(encodeInput(input), decoded));
    CHECK(decoded.sequence == 1234);
    CHECK(decoded.moveX == doctest::Approx(-0.5f));
    CHECK(decoded.moveZ == doctest::Approx(0.75f));
    CHECK(decoded.buttons == input.buttons);

    Input bad;
    bad.moveX = 2.0f;
    CHECK_FALSE(decodeInput(encodeInput(bad), decoded));
}

TEST_CASE("Snapshot round-trips every entity and event") {
    Snapshot snapshot;
    snapshot.tick = 9001;
    snapshot.seed = 42;
    snapshot.serverTimeMs = 123456;
    snapshot.floor = 5;
    snapshot.cleared = 1;
    snapshot.players.push_back({1, PlayerDowned | PlayerAttacking, 73, 44, 4.5f, 7.5f, 1.2f, 60,
                                120});
    snapshot.players.push_back({2, 0, 100, 0, 8.0f, 9.0f, -2.0f, 100, 120});
    snapshot.monsters.push_back({7, 2, MonsterWindup, 10.0f, 11.0f, 3.0f, 30, 72});
    snapshot.monsters.push_back({8, 1, MonsterChase, 12.0f, 13.0f, -1.0f, 80, 115});
    snapshot.pickups.push_back({3, 0, 5.0f, 6.0f});
    snapshot.events.push_back({EventHit, 1, 7, 27, 10.0f, 11.0f});
    snapshot.events.push_back({EventPlayerDowned, 0, 1, 0, 4.5f, 7.5f});

    Snapshot decoded;
    std::string error;
    CHECK(decodeSnapshot(encodeSnapshot(snapshot), decoded, &error));
    CHECK(error.empty());
    CHECK(decoded.tick == snapshot.tick);
    CHECK(decoded.seed == snapshot.seed);
    CHECK(decoded.serverTimeMs == snapshot.serverTimeMs);
    CHECK(decoded.floor == snapshot.floor);
    CHECK(decoded.cleared == 1);
    REQUIRE(decoded.players.size() == 2);
    CHECK(decoded.players[0].flags == (PlayerDowned | PlayerAttacking));
    CHECK(decoded.players[0].hp == 60);
    CHECK(decoded.players[1].yaw == doctest::Approx(-2.0f));
    REQUIRE(decoded.monsters.size() == 2);
    CHECK(decoded.monsters[0].type == 2);
    CHECK(decoded.monsters[0].state == MonsterWindup);
    REQUIRE(decoded.events.size() == 2);
    CHECK(decoded.events[0].value == 27);
    CHECK(decoded.events[1].type == EventPlayerDowned);
}

TEST_CASE("Malformed packets are rejected without crashing") {
    const std::vector<uint8_t> hello = encodeHello("Mara");
    std::string name;
    CHECK_FALSE(decodeHello({}, name));
    CHECK_FALSE(decodeHello({0x01}, name));
    std::vector<uint8_t> truncated(hello.begin(), hello.end() - 1);
    CHECK_FALSE(decodeHello(truncated, name));

    Snapshot snapshot;
    snapshot.players.push_back({1, 0, 0, 0, 0.0f, 0.0f, 0.0f, 1, 1});
    std::vector<uint8_t> bytes = encodeSnapshot(snapshot);
    // Header starts at 17 bytes: type(2), tick(4), seed(4), time(4), floor(2), cleared(1).
    bytes[17] = 99;
    bytes[18] = 0;
    Snapshot decoded;
    CHECK_FALSE(decodeSnapshot(bytes, decoded));
}

TEST_CASE("Framing handles partial, concatenated and malformed frames") {
    const std::vector<uint8_t> a = {1, 2, 3};
    const std::vector<uint8_t> b = {9, 8, 7, 6};
    const std::vector<uint8_t> framed = net::framePacket(a);

    std::vector<std::vector<uint8_t>> packets;
    std::vector<uint8_t> buffer;
    net::appendFrame(buffer, a.data(), a.size());
    net::appendFrame(buffer, b.data(), b.size());
    CHECK(net::extractFrames(buffer, packets));
    REQUIRE(packets.size() == 2);
    CHECK(packets[0] == a);
    CHECK(packets[1] == b);
    CHECK(buffer.empty());

    // Only part of the frame has arrived: nothing is emitted, and the bytes
    // stay buffered for the next read.
    buffer.assign(framed.begin(), framed.begin() + 5);
    packets.clear();
    CHECK(net::extractFrames(buffer, packets));
    CHECK(packets.empty());
    CHECK(buffer.size() == 5);

    // A zero-length frame is a protocol error, not a valid message.
    std::vector<uint8_t> bad = {0, 0, 0, 0};
    CHECK_FALSE(net::extractFrames(bad, packets));

    // Huge declared frame is rejected before allocating.
    std::vector<uint8_t> huge = {0xff, 0xff, 0xff, 0x7f};
    CHECK_FALSE(net::extractFrames(huge, packets));
}

TEST_CASE("Message type is visible without decoding the body") {
    MsgType type{};
    CHECK(messageType(encodePing(5), type));
    CHECK(type == MsgType::Ping);
    CHECK(std::string(messageName(type)) == "PING");
    CHECK_FALSE(messageType({0x01}, type));
}
