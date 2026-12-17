// Wire protocol for Ashen Depths.
//
// Transport is TCP with a 4-byte little-endian length prefix per message
// (framing lives in gamza/net.h). Every message payload starts with a u16 type.
// All integers are little-endian and floats are transported as IEEE-754 bits,
// so Windows, Linux and macOS clients can play together.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "gamza/core.h"

#if defined(_WIN32)
#  if defined(GAMZA_CORE_BUILD)
#    define GAMZA_PROTO_API __declspec(dllexport)
#  else
#    define GAMZA_PROTO_API __declspec(dllimport)
#  endif
#else
#  define GAMZA_PROTO_API __attribute__((visibility("default")))
#endif

namespace gamza::proto {

constexpr uint16_t kVersion = 1;
constexpr std::size_t kMaxPacketSize = 64 * 1024;
constexpr std::size_t kMaxNameLength = 20;
constexpr std::size_t kMaxPlayersWire = 8;
constexpr std::size_t kMaxMonstersWire = 128;
constexpr std::size_t kMaxPickupsWire = 64;
constexpr std::size_t kMaxEventsWire = 64;

enum class MsgType : uint16_t {
    Hello = 1,
    Welcome = 2,
    Reject = 3,
    Input = 4,
    Snapshot = 5,
    Ping = 6,
    Pong = 7,
};

enum class RejectCode : uint8_t {
    BadVersion = 1,
    ServerFull = 2,
    BadName = 3,
    ShuttingDown = 4,
};

enum PlayerFlag : uint8_t {
    PlayerDowned = 1u << 0,
    PlayerAttacking = 1u << 1,
    PlayerDodging = 1u << 2,
    PlayerSprinting = 1u << 3,
    PlayerInvulnerable = 1u << 4,
};

enum MonsterState : uint8_t {
    MonsterIdle = 0,
    MonsterChase = 1,
    MonsterWindup = 2,
    MonsterRecover = 3,
};

enum EventType : uint8_t {
    EventHit = 1,
    EventMonsterDied = 2,
    EventPlayerDowned = 3,
    EventPlayerRevived = 4,
    EventGateOpen = 5,
    EventDescend = 6,
    EventPickup = 7,
    EventWipe = 8,
    EventPlayerRespawn = 9,
    EventPlayerHurt = 10,
};

enum InputButton : uint32_t {
    ButtonAttack = 1u << 0,
    ButtonDodge = 1u << 1,
    ButtonInteract = 1u << 2,
    ButtonSprint = 1u << 3,
};

// Deliberately tiny serialization helpers: no third-party dependency, explicit
// endianness and hard bounds checks on every read.
class ByteWriter {
public:
    std::vector<uint8_t> data;

    void u8(uint8_t v) { data.push_back(v); }
    void u16(uint16_t v) {
        data.push_back(static_cast<uint8_t>(v & 0xffu));
        data.push_back(static_cast<uint8_t>((v >> 8u) & 0xffu));
    }
    void u32(uint32_t v) {
        for (int i = 0; i < 4; ++i) data.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xffu));
    }
    void i16(int16_t v) { u16(static_cast<uint16_t>(v)); }
    void f32(float v) {
        uint32_t bits = 0;
        static_assert(sizeof(bits) == sizeof(v), "float must be 32-bit");
        std::memcpy(&bits, &v, sizeof(bits));
        u32(bits);
    }
    void str(const std::string& s, std::size_t maxLen) {
        const std::size_t n = s.size() < maxLen ? s.size() : maxLen;
        u16(static_cast<uint16_t>(n));
        data.insert(data.end(), s.begin(), s.begin() + static_cast<std::ptrdiff_t>(n));
    }
    void bytes(const void* p, std::size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        data.insert(data.end(), b, b + n);
    }
};

class ByteReader {
public:
    ByteReader(const uint8_t* data, std::size_t size) : data_(data), size_(size) {}

    bool ok() const { return ok_; }
    std::size_t remaining() const { return ok_ ? size_ - offset_ : 0; }
    std::size_t offset() const { return offset_; }

    uint8_t u8() {
        if (!require(1)) return 0;
        return data_[offset_++];
    }
    uint16_t u16() {
        if (!require(2)) return 0;
        const uint16_t v = static_cast<uint16_t>(data_[offset_]) |
                           static_cast<uint16_t>(data_[offset_ + 1] << 8u);
        offset_ += 2;
        return v;
    }
    uint32_t u32() {
        if (!require(4)) return 0;
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(data_[offset_ + i]) << (i * 8);
        offset_ += 4;
        return v;
    }
    int16_t i16() { return static_cast<int16_t>(u16()); }
    float f32() {
        const uint32_t bits = u32();
        float v = 0.0f;
        if (!ok_) return 0.0f;
        std::memcpy(&v, &bits, sizeof(v));
        if (!(v == v) || v > 1.0e7f || v < -1.0e7f) {
            ok_ = false;
            return 0.0f;
        }
        return v;
    }
    std::string str(std::size_t maxLen) {
        const uint16_t n = u16();
        if (!ok_) return {};
        if (n > maxLen || !require(n)) {
            ok_ = false;
            return {};
        }
        std::string s(reinterpret_cast<const char*>(data_ + offset_), n);
        offset_ += n;
        return s;
    }
    const uint8_t* raw(std::size_t n) {
        if (!require(n)) return nullptr;
        const uint8_t* p = data_ + offset_;
        offset_ += n;
        return p;
    }

private:
    bool require(std::size_t n) {
        if (!ok_ || offset_ + n > size_) {
            ok_ = false;
            return false;
        }
        return true;
    }

    const uint8_t* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t offset_ = 0;
    bool ok_ = true;
};

struct Welcome {
    uint32_t playerId = 0;
    uint32_t seed = 0;
    uint16_t floor = 1;
    uint8_t maxPlayers = 2;
    Vec2 spawn;
};

struct Reject {
    RejectCode code = RejectCode::BadVersion;
    std::string reason;
};

struct Input {
    uint32_t sequence = 0;
    float moveX = 0.0f;
    float moveZ = 0.0f;
    float yaw = 0.0f;
    uint32_t buttons = 0;
};

struct PlayerSnapshot {
    uint8_t id = 0;
    uint8_t flags = 0;
    uint8_t stamina = 0;
    uint8_t revivePercent = 0;
    float x = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
    uint16_t hp = 0;
    uint16_t maxHp = 0;
};

struct MonsterSnapshot {
    uint16_t id = 0;
    uint8_t type = 0;
    uint8_t state = 0;
    float x = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
    uint16_t hp = 0;
    uint16_t maxHp = 0;
};

struct PickupSnapshot {
    uint16_t id = 0;
    uint8_t kind = 0;
    float x = 0.0f;
    float z = 0.0f;
};

struct EventSnapshot {
    uint8_t type = 0;
    uint8_t flags = 0;
    uint16_t a = 0;
    int16_t value = 0;
    float x = 0.0f;
    float z = 0.0f;
};

struct Snapshot {
    uint32_t tick = 0;
    uint32_t seed = 0;
    uint32_t serverTimeMs = 0;
    uint16_t floor = 1;
    uint8_t cleared = 0;
    std::vector<PlayerSnapshot> players;
    std::vector<MonsterSnapshot> monsters;
    std::vector<PickupSnapshot> pickups;
    std::vector<EventSnapshot> events;
};

GAMZA_PROTO_API std::vector<uint8_t> encodeHello(const std::string& name);
GAMZA_PROTO_API bool decodeHello(const std::vector<uint8_t>& packet, std::string& name,
                                 std::string* error = nullptr);

GAMZA_PROTO_API std::vector<uint8_t> encodeWelcome(const Welcome& welcome);
GAMZA_PROTO_API bool decodeWelcome(const std::vector<uint8_t>& packet, Welcome& out,
                                   std::string* error = nullptr);

GAMZA_PROTO_API std::vector<uint8_t> encodeReject(const Reject& reject);
GAMZA_PROTO_API bool decodeReject(const std::vector<uint8_t>& packet, Reject& out,
                                  std::string* error = nullptr);

GAMZA_PROTO_API std::vector<uint8_t> encodeInput(const Input& input);
GAMZA_PROTO_API bool decodeInput(const std::vector<uint8_t>& packet, Input& out,
                                 std::string* error = nullptr);

GAMZA_PROTO_API std::vector<uint8_t> encodeSnapshot(const Snapshot& snapshot);
GAMZA_PROTO_API bool decodeSnapshot(const std::vector<uint8_t>& packet, Snapshot& out,
                                    std::string* error = nullptr);

GAMZA_PROTO_API std::vector<uint8_t> encodePing(uint32_t clientTimeMs);
GAMZA_PROTO_API bool decodePing(const std::vector<uint8_t>& packet, uint32_t& clientTimeMs,
                                std::string* error = nullptr);

GAMZA_PROTO_API std::vector<uint8_t> encodePong(uint32_t clientTimeMs, uint32_t serverTimeMs);
GAMZA_PROTO_API bool decodePong(const std::vector<uint8_t>& packet, uint32_t& clientTimeMs,
                                uint32_t& serverTimeMs, std::string* error = nullptr);

GAMZA_PROTO_API bool messageType(const std::vector<uint8_t>& packet, MsgType& type);
GAMZA_PROTO_API const char* messageName(MsgType type);

}  // namespace gamza::proto
