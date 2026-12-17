// Thin cross-platform TCP layer. WinSock2 and POSIX sockets are hidden behind
// this interface; the game only ever sees framed byte messages.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gamza::net {

constexpr std::size_t kMaxFrameSize = 256 * 1024;
constexpr std::size_t kMaxQueuedBytes = 4 * 1024 * 1024;

bool initializeSockets(std::string* error = nullptr);
void shutdownSockets();

class Socket {
public:
    Socket() = default;
    explicit Socket(std::intptr_t fd);
    ~Socket();

    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;

    static Socket connectTcp(const std::string& host, uint16_t port, int timeoutMs,
                             std::string* error = nullptr);
    static Socket listenTcp(const std::string& bindAddress, uint16_t port,
                            std::string* error = nullptr);

    Socket accept(std::string* peer = nullptr, std::string* error = nullptr) const;

    int recvSome(void* buffer, int length, bool& wouldBlock, bool& closed);
    int sendSome(const void* buffer, int length, bool& wouldBlock, bool& closed);
    bool waitReadable(int timeoutMs) const;
    bool waitWritable(int timeoutMs) const;
    bool setNonBlocking(bool enabled, std::string* error = nullptr);

    bool valid() const { return fd_ != -1; }
    int fd() const { return static_cast<int>(fd_); }
    std::string peerAddress() const;
    void close();

private:
    std::intptr_t fd_ = -1;
};

std::vector<uint8_t> framePacket(const std::vector<uint8_t>& payload);
void appendFrame(std::vector<uint8_t>& output, const uint8_t* payload, std::size_t length);
bool extractFrames(std::vector<uint8_t>& buffer, std::vector<std::vector<uint8_t>>& packets,
                   std::string* error = nullptr);

bool sendPacketBlocking(Socket& socket, const std::vector<uint8_t>& payload, int timeoutMs,
                        std::string* error = nullptr);

// Buffers reads and writes because TCP is a byte stream, and turns it into
// complete length-prefixed messages.
class PacketStream {
public:
    PacketStream() = default;
    explicit PacketStream(Socket&& socket);
    PacketStream(PacketStream&&) noexcept = default;
    PacketStream& operator=(PacketStream&&) noexcept = default;
    PacketStream(const PacketStream&) = delete;
    PacketStream& operator=(const PacketStream&) = delete;

    bool queue(const std::vector<uint8_t>& payload);
    bool receive(std::vector<std::vector<uint8_t>>& packets, bool& closed,
                 std::string* error = nullptr);
    bool flush(bool& closed, std::string* error = nullptr);
    bool connected() const { return socket_.valid(); }
    void close() { socket_.close(); }
    Socket& socket() { return socket_; }
    const Socket& socket() const { return socket_; }
    std::size_t pendingWriteBytes() const { return tx_.size(); }
    std::size_t pendingReadBytes() const { return rx_.size(); }

private:
    Socket socket_;
    std::vector<uint8_t> rx_;
    std::vector<uint8_t> tx_;
};

std::string socketErrorString();

}  // namespace gamza::net
