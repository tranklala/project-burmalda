#include "gamza/protocol.h"

#include <algorithm>

namespace gamza::proto {
namespace {

void writeType(ByteWriter& w, MsgType type) { w.u16(static_cast<uint16_t>(type)); }

bool checkType(ByteReader& r, MsgType expected, std::string* error) {
    if (!r.ok()) {
        if (error) *error = "truncated message";
        return false;
    }
    const uint16_t raw = r.u16();
    if (!r.ok()) {
        if (error) *error = "truncated message type";
        return false;
    }
    if (raw != static_cast<uint16_t>(expected)) {
        if (error) *error = "unexpected message type";
        return false;
    }
    return true;
}

bool fail(std::string* error, const char* message) {
    if (error) *error = message;
    return false;
}

}  // namespace

std::vector<uint8_t> encodeHello(const std::string& name) {
    ByteWriter w;
    writeType(w, MsgType::Hello);
    w.u16(kVersion);
    w.str(name, kMaxNameLength);
    return w.data;
}

bool decodeHello(const std::vector<uint8_t>& packet, std::string& name, std::string* error) {
    if (packet.size() > kMaxPacketSize) return fail(error, "hello packet is too large");
    ByteReader r(packet.data(), packet.size());
    if (!checkType(r, MsgType::Hello, error)) return false;
    const uint16_t version = r.u16();
    if (!r.ok()) return fail(error, "truncated hello");
    if (version != kVersion) return fail(error, "protocol version mismatch");
    name = r.str(kMaxNameLength);
    if (!r.ok()) return fail(error, "invalid player name");
    if (name.empty()) return fail(error, "player name is empty");
    return true;
}

std::vector<uint8_t> encodeWelcome(const Welcome& welcome) {
    ByteWriter w;
    writeType(w, MsgType::Welcome);
    w.u16(kVersion);
    w.u32(welcome.playerId);
    w.u32(welcome.seed);
    w.u16(welcome.floor);
    w.u8(welcome.maxPlayers);
    w.f32(welcome.spawn.x);
    w.f32(welcome.spawn.y);
    return w.data;
}

bool decodeWelcome(const std::vector<uint8_t>& packet, Welcome& out, std::string* error) {
    if (packet.size() > kMaxPacketSize) return fail(error, "welcome packet is too large");
    ByteReader r(packet.data(), packet.size());
    if (!checkType(r, MsgType::Welcome, error)) return false;
    const uint16_t version = r.u16();
    if (!r.ok()) return fail(error, "truncated welcome");
    if (version != kVersion) return fail(error, "protocol version mismatch");
    out.playerId = r.u32();
    out.seed = r.u32();
    out.floor = r.u16();
    out.maxPlayers = r.u8();
    out.spawn.x = r.f32();
    out.spawn.y = r.f32();
    if (!r.ok()) return fail(error, "invalid welcome payload");
    if (out.playerId == 0 || out.playerId > kMaxPlayersWire) {
        return fail(error, "invalid player id");
    }
    if (out.floor == 0) return fail(error, "invalid floor");
    if (out.maxPlayers == 0) return fail(error, "invalid player limit");
    return true;
}

std::vector<uint8_t> encodeReject(const Reject& reject) {
    ByteWriter w;
    writeType(w, MsgType::Reject);
    w.u8(static_cast<uint8_t>(reject.code));
    w.str(reject.reason, 120);
    return w.data;
}

bool decodeReject(const std::vector<uint8_t>& packet, Reject& out, std::string* error) {
    if (packet.size() > kMaxPacketSize) return fail(error, "reject packet is too large");
    ByteReader r(packet.data(), packet.size());
    if (!checkType(r, MsgType::Reject, error)) return false;
    out.code = static_cast<RejectCode>(r.u8());
    out.reason = r.str(120);
    if (!r.ok()) return fail(error, "invalid reject payload");
    return true;
}

std::vector<uint8_t> encodeInput(const Input& input) {
    ByteWriter w;
    writeType(w, MsgType::Input);
    w.u32(input.sequence);
    w.f32(input.moveX);
    w.f32(input.moveZ);
    w.f32(input.yaw);
    w.u32(input.buttons);
    return w.data;
}

bool decodeInput(const std::vector<uint8_t>& packet, Input& out, std::string* error) {
    if (packet.size() > kMaxPacketSize) return fail(error, "input packet is too large");
    ByteReader r(packet.data(), packet.size());
    if (!checkType(r, MsgType::Input, error)) return false;
    out.sequence = r.u32();
    out.moveX = r.f32();
    out.moveZ = r.f32();
    out.yaw = r.f32();
    out.buttons = r.u32();
    if (!r.ok()) return fail(error, "invalid input payload");
    if (out.moveX < -1.0f || out.moveX > 1.0f || out.moveZ < -1.0f || out.moveZ > 1.0f) {
        return fail(error, "movement axis out of range");
    }
    return true;
}

std::vector<uint8_t> encodeSnapshot(const Snapshot& snapshot) {
    ByteWriter w;
    writeType(w, MsgType::Snapshot);
    w.u32(snapshot.tick);
    w.u32(snapshot.seed);
    w.u32(snapshot.serverTimeMs);
    w.u16(snapshot.floor);
    w.u8(snapshot.cleared);
    w.u16(static_cast<uint16_t>(std::min<std::size_t>(snapshot.players.size(), kMaxPlayersWire)));
    w.u16(static_cast<uint16_t>(std::min<std::size_t>(snapshot.monsters.size(), kMaxMonstersWire)));
    w.u16(static_cast<uint16_t>(std::min<std::size_t>(snapshot.pickups.size(), kMaxPickupsWire)));
    w.u16(static_cast<uint16_t>(std::min<std::size_t>(snapshot.events.size(), kMaxEventsWire)));
    for (std::size_t i = 0; i < snapshot.players.size() && i < kMaxPlayersWire; ++i) {
        const PlayerSnapshot& p = snapshot.players[i];
        w.u8(p.id);
        w.u8(p.flags);
        w.u8(p.stamina);
        w.u8(p.revivePercent);
        w.f32(p.x);
        w.f32(p.z);
        w.f32(p.yaw);
        w.u16(p.hp);
        w.u16(p.maxHp);
    }
    for (std::size_t i = 0; i < snapshot.monsters.size() && i < kMaxMonstersWire; ++i) {
        const MonsterSnapshot& m = snapshot.monsters[i];
        w.u16(m.id);
        w.u8(m.type);
        w.u8(m.state);
        w.f32(m.x);
        w.f32(m.z);
        w.f32(m.yaw);
        w.u16(m.hp);
        w.u16(m.maxHp);
    }
    for (std::size_t i = 0; i < snapshot.pickups.size() && i < kMaxPickupsWire; ++i) {
        const PickupSnapshot& p = snapshot.pickups[i];
        w.u16(p.id);
        w.u8(p.kind);
        w.f32(p.x);
        w.f32(p.z);
    }
    for (std::size_t i = 0; i < snapshot.events.size() && i < kMaxEventsWire; ++i) {
        const EventSnapshot& e = snapshot.events[i];
        w.u8(e.type);
        w.u8(e.flags);
        w.u16(e.a);
        w.i16(e.value);
        w.f32(e.x);
        w.f32(e.z);
    }
    return w.data;
}

bool decodeSnapshot(const std::vector<uint8_t>& packet, Snapshot& out, std::string* error) {
    if (packet.size() > kMaxPacketSize) return fail(error, "snapshot packet is too large");
    ByteReader r(packet.data(), packet.size());
    if (!checkType(r, MsgType::Snapshot, error)) return false;
    Snapshot s;
    s.tick = r.u32();
    s.seed = r.u32();
    s.serverTimeMs = r.u32();
    s.floor = r.u16();
    s.cleared = r.u8();
    const uint16_t playerCount = r.u16();
    const uint16_t monsterCount = r.u16();
    const uint16_t pickupCount = r.u16();
    const uint16_t eventCount = r.u16();
    if (!r.ok()) return fail(error, "truncated snapshot header");
    if (playerCount > kMaxPlayersWire || monsterCount > kMaxMonstersWire ||
        pickupCount > kMaxPickupsWire || eventCount > kMaxEventsWire) {
        return fail(error, "snapshot count exceeds protocol limit");
    }
    if (s.floor == 0) return fail(error, "invalid floor");
    s.players.reserve(playerCount);
    s.monsters.reserve(monsterCount);
    s.pickups.reserve(pickupCount);
    s.events.reserve(eventCount);

    for (uint16_t i = 0; i < playerCount; ++i) {
        PlayerSnapshot p;
        p.id = r.u8();
        p.flags = r.u8();
        p.stamina = r.u8();
        p.revivePercent = r.u8();
        p.x = r.f32();
        p.z = r.f32();
        p.yaw = r.f32();
        p.hp = r.u16();
        p.maxHp = r.u16();
        if (!r.ok()) return fail(error, "truncated player snapshot");
        if (p.id == 0 || p.maxHp == 0) return fail(error, "invalid player snapshot");
        s.players.push_back(p);
    }
    for (uint16_t i = 0; i < monsterCount; ++i) {
        MonsterSnapshot m;
        m.id = r.u16();
        m.type = r.u8();
        m.state = r.u8();
        m.x = r.f32();
        m.z = r.f32();
        m.yaw = r.f32();
        m.hp = r.u16();
        m.maxHp = r.u16();
        if (!r.ok()) return fail(error, "truncated monster snapshot");
        if (m.type > 2 || m.state > MonsterRecover || m.maxHp == 0) {
            return fail(error, "invalid monster snapshot");
        }
        s.monsters.push_back(m);
    }
    for (uint16_t i = 0; i < pickupCount; ++i) {
        PickupSnapshot p;
        p.id = r.u16();
        p.kind = r.u8();
        p.x = r.f32();
        p.z = r.f32();
        if (!r.ok()) return fail(error, "truncated pickup snapshot");
        s.pickups.push_back(p);
    }
    for (uint16_t i = 0; i < eventCount; ++i) {
        EventSnapshot e;
        e.type = r.u8();
        e.flags = r.u8();
        e.a = r.u16();
        e.value = r.i16();
        e.x = r.f32();
        e.z = r.f32();
        if (!r.ok()) return fail(error, "truncated event snapshot");
        s.events.push_back(e);
    }
    out = std::move(s);
    return true;
}

std::vector<uint8_t> encodePing(uint32_t clientTimeMs) {
    ByteWriter w;
    writeType(w, MsgType::Ping);
    w.u32(clientTimeMs);
    return w.data;
}

bool decodePing(const std::vector<uint8_t>& packet, uint32_t& clientTimeMs, std::string* error) {
    if (packet.size() > kMaxPacketSize) return fail(error, "ping packet is too large");
    ByteReader r(packet.data(), packet.size());
    if (!checkType(r, MsgType::Ping, error)) return false;
    clientTimeMs = r.u32();
    if (!r.ok()) return fail(error, "truncated ping");
    return true;
}

std::vector<uint8_t> encodePong(uint32_t clientTimeMs, uint32_t serverTimeMs) {
    ByteWriter w;
    writeType(w, MsgType::Pong);
    w.u32(clientTimeMs);
    w.u32(serverTimeMs);
    return w.data;
}

bool decodePong(const std::vector<uint8_t>& packet, uint32_t& clientTimeMs,
                uint32_t& serverTimeMs, std::string* error) {
    if (packet.size() > kMaxPacketSize) return fail(error, "pong packet is too large");
    ByteReader r(packet.data(), packet.size());
    if (!checkType(r, MsgType::Pong, error)) return false;
    clientTimeMs = r.u32();
    serverTimeMs = r.u32();
    if (!r.ok()) return fail(error, "truncated pong");
    return true;
}

bool messageType(const std::vector<uint8_t>& packet, MsgType& type) {
    if (packet.size() < 2) return false;
    type = static_cast<MsgType>(static_cast<uint16_t>(packet[0]) |
                                static_cast<uint16_t>(packet[1] << 8u));
    return true;
}

const char* messageName(MsgType type) {
    switch (type) {
        case MsgType::Hello: return "HELLO";
        case MsgType::Welcome: return "WELCOME";
        case MsgType::Reject: return "REJECT";
        case MsgType::Input: return "INPUT";
        case MsgType::Snapshot: return "SNAPSHOT";
        case MsgType::Ping: return "PING";
        case MsgType::Pong: return "PONG";
    }
    return "UNKNOWN";
}

}  // namespace gamza::proto
