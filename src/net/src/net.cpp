#include "gamza/net.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <mutex>
#include <sstream>
#include <utility>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
using socket_handle = SOCKET;
using socket_length = int;
constexpr socket_handle kInvalidHandle = INVALID_SOCKET;
#else
#  include <arpa/inet.h>
#  include <fcntl.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <sys/select.h>
#  include <sys/socket.h>
#  include <sys/types.h>
#  include <unistd.h>
using socket_handle = int;
using socket_length = socklen_t;
constexpr socket_handle kInvalidHandle = -1;
#endif

namespace gamza::net {
namespace {

#if defined(_WIN32)
std::mutex g_socketMutex;
int g_socketUsers = 0;

int lastError() { return WSAGetLastError(); }
bool wouldBlock(int error) { return error == WSAEWOULDBLOCK; }
bool inProgress(int error) { return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS; }
bool interrupted(int error) { return error == WSAEINTR; }
#else
int lastError() { return errno; }
bool wouldBlock(int error) { return error == EAGAIN || error == EWOULDBLOCK; }
bool inProgress(int error) { return error == EINPROGRESS || error == EWOULDBLOCK; }
bool interrupted(int error) { return error == EINTR; }
#endif

#ifndef MSG_NOSIGNAL
#  define MSG_NOSIGNAL 0
#endif

socket_handle toHandle(std::intptr_t fd) { return static_cast<socket_handle>(fd); }

void closeHandle(socket_handle handle) {
    if (handle == kInvalidHandle) return;
#if defined(_WIN32)
    closesocket(handle);
#else
    ::close(handle);
#endif
}

bool setNonBlockingHandle(socket_handle handle, bool enabled) {
#if defined(_WIN32)
    u_long mode = enabled ? 1UL : 0UL;
    return ioctlsocket(handle, FIONBIO, &mode) == 0;
#else
    const int flags = fcntl(handle, F_GETFL, 0);
    if (flags < 0) return false;
    const int next = enabled ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
    return fcntl(handle, F_SETFL, next) == 0;
#endif
}

void tuneSocket(socket_handle handle) {
    int one = 1;
    setsockopt(handle, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&one),
               sizeof(one));
    setsockopt(handle, SOL_SOCKET, SO_KEEPALIVE, reinterpret_cast<const char*>(&one),
               sizeof(one));
#if defined(SO_NOSIGPIPE)
    setsockopt(handle, SOL_SOCKET, SO_NOSIGPIPE, reinterpret_cast<const char*>(&one),
               sizeof(one));
#endif
}

bool waitHandle(socket_handle handle, bool forWrite, int timeoutMs) {
    fd_set set;
    FD_ZERO(&set);
    FD_SET(handle, &set);
    timeval tv{};
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
    for (;;) {
#if defined(_WIN32)
        const int result = select(0, forWrite ? nullptr : &set, forWrite ? &set : nullptr,
                                  nullptr, &tv);
#else
        const int result =
            select(static_cast<int>(handle) + 1, forWrite ? nullptr : &set,
                   forWrite ? &set : nullptr, nullptr, &tv);
#endif
        if (result >= 0) return result > 0;
        if (!interrupted(lastError())) return false;
    }
}

std::string portString(uint16_t port) { return std::to_string(static_cast<unsigned>(port)); }

std::string endpointString(const sockaddr* address, socket_length length) {
    char host[NI_MAXHOST] = {};
    char service[NI_MAXSERV] = {};
    if (getnameinfo(address, length, host, sizeof(host), service, sizeof(service),
                    NI_NUMERICHOST | NI_NUMERICSERV) == 0) {
        return std::string(host) + ":" + service;
    }
    return "unknown";
}

}  // namespace

bool initializeSockets(std::string* error) {
#if defined(_WIN32)
    std::lock_guard<std::mutex> lock(g_socketMutex);
    if (g_socketUsers++ > 0) return true;
    WSADATA data{};
    const int result = WSAStartup(MAKEWORD(2, 2), &data);
    if (result != 0) {
        g_socketUsers = 0;
        if (error) *error = "WSAStartup failed with code " + std::to_string(result);
        return false;
    }
#else
    static std::once_flag once;
    std::call_once(once, [] { std::signal(SIGPIPE, SIG_IGN); });
#endif
    (void)error;
    return true;
}

void shutdownSockets() {
#if defined(_WIN32)
    std::lock_guard<std::mutex> lock(g_socketMutex);
    if (g_socketUsers > 0 && --g_socketUsers == 0) WSACleanup();
#endif
}

Socket::Socket(std::intptr_t fd) : fd_(fd) {}

Socket::~Socket() { close(); }

Socket::Socket(Socket&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }

Socket& Socket::operator=(Socket&& other) noexcept {
    if (this != &other) {
        close();
        fd_ = other.fd_;
        other.fd_ = -1;
    }
    return *this;
}

void Socket::close() {
    if (fd_ != -1) {
        closeHandle(toHandle(fd_));
        fd_ = -1;
    }
}

Socket Socket::connectTcp(const std::string& host, uint16_t port, int timeoutMs,
                          std::string* error) {
    initializeSockets();
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* results = nullptr;
    const std::string service = portString(port);
    const int resolve = getaddrinfo(host.c_str(), service.c_str(), &hints, &results);
    if (resolve != 0) {
#if defined(_WIN32)
        if (error) *error = "cannot resolve " + host + ": " + std::to_string(resolve);
#else
        if (error) *error = "cannot resolve " + host + ": " + gai_strerror(resolve);
#endif
        return {};
    }

    std::string lastProblem = "connection failed";
    for (addrinfo* entry = results; entry != nullptr; entry = entry->ai_next) {
        const socket_handle raw = socket(entry->ai_family, entry->ai_socktype, entry->ai_protocol);
        if (raw == kInvalidHandle) {
            lastProblem = socketErrorString();
            continue;
        }
        tuneSocket(raw);
        setNonBlockingHandle(raw, true);
        int result = ::connect(raw, entry->ai_addr,
                               static_cast<int>(entry->ai_addrlen));
        if (result == 0) {
            freeaddrinfo(results);
            Socket out(static_cast<std::intptr_t>(raw));
            return out;
        }
        if (!inProgress(lastError())) {
            lastProblem = socketErrorString();
            closeHandle(raw);
            continue;
        }
        if (!waitHandle(raw, true, timeoutMs)) {
            lastProblem = "connection timed out";
            closeHandle(raw);
            continue;
        }
        int socketError = 0;
        socket_length length = sizeof(socketError);
        if (getsockopt(raw, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&socketError),
                       &length) != 0 ||
            socketError != 0) {
            lastProblem = socketError == 0 ? socketErrorString()
                                           : "connect error " + std::to_string(socketError);
            closeHandle(raw);
            continue;
        }
        freeaddrinfo(results);
        return Socket(static_cast<std::intptr_t>(raw));
    }
    freeaddrinfo(results);
    if (error) *error = lastProblem;
    return {};
}

Socket Socket::listenTcp(const std::string& bindAddress, uint16_t port, std::string* error) {
    initializeSockets();
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    hints.ai_flags = AI_PASSIVE;
    addrinfo* results = nullptr;
    const std::string service = portString(port);
    const char* node = bindAddress.empty() || bindAddress == "0.0.0.0" ? nullptr
                                                                        : bindAddress.c_str();
    const int resolve = getaddrinfo(node, service.c_str(), &hints, &results);
    if (resolve != 0) {
        if (error) *error = "cannot resolve bind address";
        return {};
    }
    std::string lastProblem = "cannot bind";
    for (addrinfo* entry = results; entry != nullptr; entry = entry->ai_next) {
        const socket_handle raw = socket(entry->ai_family, entry->ai_socktype, entry->ai_protocol);
        if (raw == kInvalidHandle) {
            lastProblem = socketErrorString();
            continue;
        }
        int one = 1;
        setsockopt(raw, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one),
                   sizeof(one));
        tuneSocket(raw);
        if (bind(raw, entry->ai_addr, static_cast<int>(entry->ai_addrlen)) != 0) {
            lastProblem = socketErrorString();
            closeHandle(raw);
            continue;
        }
        if (listen(raw, 8) != 0) {
            lastProblem = socketErrorString();
            closeHandle(raw);
            continue;
        }
        if (!setNonBlockingHandle(raw, true)) {
            lastProblem = socketErrorString();
            closeHandle(raw);
            continue;
        }
        freeaddrinfo(results);
        return Socket(static_cast<std::intptr_t>(raw));
    }
    freeaddrinfo(results);
    if (error) *error = lastProblem;
    return {};
}

Socket Socket::accept(std::string* peer, std::string* error) const {
    if (!valid()) {
        if (error) *error = "socket is not listening";
        return {};
    }
    sockaddr_storage address{};
    socket_length length = sizeof(address);
    const socket_handle client =
        ::accept(toHandle(fd_), reinterpret_cast<sockaddr*>(&address), &length);
    if (client == kInvalidHandle) {
        if (error) *error = socketErrorString();
        return {};
    }
    tuneSocket(client);
    setNonBlockingHandle(client, true);
    if (peer) *peer = endpointString(reinterpret_cast<sockaddr*>(&address), length);
    return Socket(static_cast<std::intptr_t>(client));
}

int Socket::recvSome(void* buffer, int length, bool& wouldBlockFlag, bool& closed) {
    wouldBlockFlag = false;
    closed = false;
    if (!valid() || length <= 0) {
        closed = !valid();
        return -1;
    }
    const int result = static_cast<int>(recv(toHandle(fd_), static_cast<char*>(buffer), length, 0));
    if (result == 0) {
        closed = true;
        return 0;
    }
    if (result < 0) {
        const int error = lastError();
        if (wouldBlock(error)) {
            wouldBlockFlag = true;
        } else {
            closed = true;
        }
        return -1;
    }
    return result;
}

int Socket::sendSome(const void* buffer, int length, bool& wouldBlockFlag, bool& closed) {
    wouldBlockFlag = false;
    closed = false;
    if (!valid() || length <= 0) {
        closed = !valid();
        return -1;
    }
#if defined(_WIN32)
    const int result = send(toHandle(fd_), static_cast<const char*>(buffer), length, 0);
#else
    const int result = static_cast<int>(
        send(toHandle(fd_), buffer, static_cast<std::size_t>(length), MSG_NOSIGNAL));
#endif
    if (result < 0) {
        const int error = lastError();
        if (wouldBlock(error)) {
            wouldBlockFlag = true;
        } else {
            closed = true;
        }
        return -1;
    }
    return result;
}

bool Socket::waitReadable(int timeoutMs) const {
    return valid() && waitHandle(toHandle(fd_), false, timeoutMs);
}

bool Socket::waitWritable(int timeoutMs) const {
    return valid() && waitHandle(toHandle(fd_), true, timeoutMs);
}

bool Socket::setNonBlocking(bool enabled, std::string* error) {
    if (!valid()) {
        if (error) *error = "invalid socket";
        return false;
    }
    if (!setNonBlockingHandle(toHandle(fd_), enabled)) {
        if (error) *error = socketErrorString();
        return false;
    }
    return true;
}

std::string Socket::peerAddress() const {
    if (!valid()) return {};
    sockaddr_storage address{};
    socket_length length = sizeof(address);
    if (getpeername(toHandle(fd_), reinterpret_cast<sockaddr*>(&address), &length) != 0) {
        return "unknown";
    }
    return endpointString(reinterpret_cast<sockaddr*>(&address), length);
}

std::string socketErrorString() {
    const int error = lastError();
#if defined(_WIN32)
    return "socket error " + std::to_string(error);
#else
    return std::string(std::strerror(error));
#endif
}

std::vector<uint8_t> framePacket(const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> framed;
    framed.reserve(payload.size() + 4);
    const uint32_t size = static_cast<uint32_t>(payload.size());
    framed.push_back(static_cast<uint8_t>(size & 0xffu));
    framed.push_back(static_cast<uint8_t>((size >> 8u) & 0xffu));
    framed.push_back(static_cast<uint8_t>((size >> 16u) & 0xffu));
    framed.push_back(static_cast<uint8_t>((size >> 24u) & 0xffu));
    framed.insert(framed.end(), payload.begin(), payload.end());
    return framed;
}

void appendFrame(std::vector<uint8_t>& output, const uint8_t* payload, std::size_t length) {
    const uint32_t size = static_cast<uint32_t>(length);
    output.push_back(static_cast<uint8_t>(size & 0xffu));
    output.push_back(static_cast<uint8_t>((size >> 8u) & 0xffu));
    output.push_back(static_cast<uint8_t>((size >> 16u) & 0xffu));
    output.push_back(static_cast<uint8_t>((size >> 24u) & 0xffu));
    output.insert(output.end(), payload, payload + length);
}

bool extractFrames(std::vector<uint8_t>& buffer, std::vector<std::vector<uint8_t>>& packets,
                   std::string* error) {
    std::size_t offset = 0;
    while (buffer.size() - offset >= 4) {
        const uint32_t length = static_cast<uint32_t>(buffer[offset]) |
                                (static_cast<uint32_t>(buffer[offset + 1]) << 8u) |
                                (static_cast<uint32_t>(buffer[offset + 2]) << 16u) |
                                (static_cast<uint32_t>(buffer[offset + 3]) << 24u);
        if (length == 0 || length > kMaxFrameSize) {
            if (error) *error = "invalid frame length";
            buffer.clear();
            return false;
        }
        if (buffer.size() - offset - 4 < length) break;
        packets.emplace_back(buffer.begin() + static_cast<std::ptrdiff_t>(offset + 4),
                             buffer.begin() + static_cast<std::ptrdiff_t>(offset + 4 + length));
        offset += 4 + length;
    }
    if (offset > 0) buffer.erase(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(offset));
    return true;
}

bool sendPacketBlocking(Socket& socket, const std::vector<uint8_t>& payload, int timeoutMs,
                        std::string* error) {
    const std::vector<uint8_t> framed = framePacket(payload);
    std::size_t sent = 0;
    while (sent < framed.size()) {
        bool wouldBlockFlag = false;
        bool closed = false;
        const int result = socket.sendSome(framed.data() + sent,
                                           static_cast<int>(framed.size() - sent),
                                           wouldBlockFlag, closed);
        if (result > 0) {
            sent += static_cast<std::size_t>(result);
            continue;
        }
        if (closed) {
            if (error) *error = "socket closed while sending";
            return false;
        }
        if (wouldBlockFlag) {
            if (!socket.waitWritable(timeoutMs)) {
                if (error) *error = "send timed out";
                return false;
            }
            continue;
        }
        if (error) *error = socketErrorString();
        return false;
    }
    return true;
}

PacketStream::PacketStream(Socket&& socket) : socket_(std::move(socket)) {}

bool PacketStream::queue(const std::vector<uint8_t>& payload) {
    if (!socket_.valid()) return false;
    if (payload.size() > kMaxFrameSize || tx_.size() + payload.size() + 4 > kMaxQueuedBytes) {
        return false;
    }
    appendFrame(tx_, payload.data(), payload.size());
    return true;
}

bool PacketStream::receive(std::vector<std::vector<uint8_t>>& packets, bool& closed,
                           std::string* error) {
    closed = false;
    if (!socket_.valid()) {
        closed = true;
        return false;
    }
    uint8_t buffer[16384];
    for (int iteration = 0; iteration < 32; ++iteration) {
        bool wouldBlockFlag = false;
        bool readClosed = false;
        const int result = socket_.recvSome(buffer, static_cast<int>(sizeof(buffer)),
                                            wouldBlockFlag, readClosed);
        if (result > 0) {
            rx_.insert(rx_.end(), buffer, buffer + result);
            if (rx_.size() > 2 * 1024 * 1024) {
                if (error) *error = "receive buffer overflow";
                closed = true;
                return false;
            }
            continue;
        }
        if (readClosed) {
            closed = true;
            break;
        }
        if (wouldBlockFlag) break;
        if (error) *error = socketErrorString();
        closed = true;
        break;
    }
    if (!extractFrames(rx_, packets, error)) {
        closed = true;
        return false;
    }
    return true;
}

bool PacketStream::flush(bool& closed, std::string* error) {
    closed = false;
    if (!socket_.valid()) {
        closed = true;
        return false;
    }
    while (!tx_.empty()) {
        bool wouldBlockFlag = false;
        bool writeClosed = false;
        const int result = socket_.sendSome(tx_.data(), static_cast<int>(tx_.size()),
                                            wouldBlockFlag, writeClosed);
        if (result > 0) {
            tx_.erase(tx_.begin(), tx_.begin() + result);
            continue;
        }
        if (writeClosed) {
            closed = true;
            return false;
        }
        if (wouldBlockFlag) return true;
        if (error) *error = socketErrorString();
        closed = true;
        return false;
    }
    return true;
}

}  // namespace gamza::net
