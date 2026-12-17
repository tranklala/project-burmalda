#include "app.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <utility>

#include "gamza/server.h"
#include "raymath.h"

namespace gamza::client {

class EmbeddedHost {
public:
    ~EmbeddedHost() { stop(); }

    bool start(uint16_t port, uint32_t seed, std::string* error) {
        gamza::server::ServerConfig config;
        config.bindAddress = "0.0.0.0";
        config.port = port;
        config.seed = seed;
        config.maxPlayers = 2;
        config.verbose = true;
        server_ = std::make_unique<gamza::server::GameServer>(config);
        if (!server_->start(error)) {
            server_.reset();
            return false;
        }
        thread_ = std::thread([this] { server_->run(); });
        return true;
    }

    void stop() {
        if (server_) server_->requestStop();
        if (thread_.joinable()) thread_.join();
        server_.reset();
    }

    uint32_t seed() const { return server_ ? server_->seed() : 0; }

private:
    std::unique_ptr<gamza::server::GameServer> server_;
    std::thread thread_;
};

namespace {

bool parsePort(const std::string& text, uint16_t& port) {
    if (text.empty()) return false;
    char* end = nullptr;
    const long value = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || *end != '\0' || value <= 0 || value > 65535) return false;
    port = static_cast<uint16_t>(value);
    return true;
}

std::string sanitizeName(std::string value) {
    for (char& c : value) {
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    }
    while (!value.empty() && value.front() == ' ') value.erase(value.begin());
    while (!value.empty() && value.back() == ' ') value.pop_back();
    if (value.size() > proto::kMaxNameLength) value.resize(proto::kMaxNameLength);
    return value;
}

}  // namespace

App::App() = default;
App::~App() = default;

std::string App::envString(const char* name, const std::string& fallback) const {
    const char* value = std::getenv(name);
    return value && *value ? std::string(value) : fallback;
}

bool App::envFlag(const char* name) const {
    const char* value = std::getenv(name);
    if (!value || !*value) return false;
    std::string text(value);
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text != "0" && text != "false" && text != "off" && text != "no";
}

std::string App::defaultName() const {
    return "WANDERER";
}

bool App::init(std::string* error) {
    menu_.name = sanitizeName(envString("GAMZA_PLAYER_NAME", defaultName()));
    menu_.host = envString("GAMZA_SERVER_HOST", "127.0.0.1");
    menu_.port = envString("GAMZA_SERVER_PORT", "7777");
    seedText_ = envString("GAMZA_SEED", "0");

    if (!renderer_.init(error)) return false;
    EnableCursor();

    const bool autoHost = envFlag("GAMZA_AUTOHOST");
    const bool autoConnect = envFlag("GAMZA_AUTOCONNECT");
    if (autoHost) {
        beginConnect(true);
        autoStarted_ = true;
    } else if (autoConnect) {
        beginConnect(false);
        autoStarted_ = true;
    }
    return true;
}

void App::run() {
    while (!shouldQuit_ && !WindowShouldClose()) {
        float dt = GetFrameTime();
        if (!(dt > 0.0f)) dt = 1.0f / 60.0f;
        dt = std::min(dt, 0.05f);
        fps_ = fps_ * 0.92f + (1.0f / dt) * 0.08f;
        update(dt);
        BeginDrawing();
        draw();
        EndDrawing();
    }
}

void App::shutdown() {
    session_.reset();
    host_.reset();
    if (pending_.valid()) pending_.wait();
    renderer_.shutdown();
}

void App::update(float dt) {
    if (IsKeyPressed(KEY_F11)) ToggleFullscreen();
    if (screen_ == Screen::Menu || screen_ == Screen::Connecting) {
        updatePendingConnection();
        if (screen_ == Screen::Connecting && IsKeyPressed(KEY_ESCAPE)) cancelConnection();
        if (screen_ == Screen::Menu) updateMenu(dt);
        return;
    }
    updatePlaying(dt);
}

void App::updateMenu(float dt) {
    (void)dt;
    if (pending_.valid()) return;
    const MenuLayout layout = menuLayout(GetScreenWidth(), GetScreenHeight());
    const Vector2 mouse = GetMousePosition();

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (CheckCollisionPointRec(mouse, layout.nameField)) menu_.focus = 0;
        else if (CheckCollisionPointRec(mouse, layout.hostField)) menu_.focus = 1;
        else if (CheckCollisionPointRec(mouse, layout.portField)) menu_.focus = 2;
        else menu_.focus = -1;

        if (CheckCollisionPointRec(mouse, layout.hostButton)) beginConnect(true);
        else if (CheckCollisionPointRec(mouse, layout.joinButton)) beginConnect(false);
        else if (CheckCollisionPointRec(mouse, layout.quitButton)) shouldQuit_ = true;
    }

    if (IsKeyPressed(KEY_TAB)) {
        if (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) {
            menu_.focus = menu_.focus <= 0 ? 2 : menu_.focus - 1;
        } else {
            menu_.focus = (menu_.focus + 1) % 3;
        }
    }

    if (menu_.focus >= 0) {
        std::string* target = nullptr;
        std::size_t limit = 20;
        bool digitsOnly = false;
        if (menu_.focus == 0) target = &menu_.name;
        if (menu_.focus == 1) {
            target = &menu_.host;
            limit = 64;
        }
        if (menu_.focus == 2) {
            target = &menu_.port;
            limit = 5;
            digitsOnly = true;
        }
        if (target) {
            if (IsKeyPressed(KEY_BACKSPACE) && !target->empty()) target->pop_back();
            int codepoint = GetCharPressed();
            while (codepoint > 0) {
                const bool allowed =
                    digitsOnly
                        ? (codepoint >= '0' && codepoint <= '9')
                        : (codepoint >= 32 && codepoint < 127 &&
                           (std::isalnum(codepoint) || codepoint == ' ' || codepoint == '_' ||
                            codepoint == '-' || codepoint == '.' || codepoint == ':'));
                if (allowed && target->size() < limit) target->push_back(static_cast<char>(codepoint));
                codepoint = GetCharPressed();
            }
        }
    }

    if (IsKeyPressed(KEY_ENTER)) {
        beginConnect(false);
    } else if (menu_.focus < 0) {
        if (IsKeyPressed(KEY_H)) beginConnect(true);
        else if (IsKeyPressed(KEY_J)) beginConnect(false);
        else if (IsKeyPressed(KEY_Q)) shouldQuit_ = true;
    }
    menu_.name = sanitizeName(menu_.name);
    menu_.hosting = host_ != nullptr;
}

void App::beginConnect(bool hostLocal) {
    if (pending_.valid()) {
        menu_.status = "A CONNECTION IS STILL CLOSING - WAIT A MOMENT";
        menu_.statusError = true;
        return;
    }
    menu_.name = sanitizeName(menu_.name);
    if (menu_.name.empty()) {
        menu_.status = "A SOUL NEEDS A NAME";
        menu_.statusError = true;
        return;
    }
    uint16_t port = 0;
    if (!parsePort(menu_.port, port)) {
        menu_.status = "THE PORT MUST BE 1..65535";
        menu_.statusError = true;
        return;
    }

    std::string target = menu_.host;
    if (hostLocal) {
        uint32_t seed = 0;
        if (!seedText_.empty() && seedText_ != "0") {
            char* end = nullptr;
            const unsigned long value = std::strtoul(seedText_.c_str(), &end, 10);
            if (end != seedText_.c_str() && *end == '\0') seed = static_cast<uint32_t>(value);
        }
        host_ = std::make_unique<EmbeddedHost>();
        std::string error;
        if (!host_->start(port, seed, &error)) {
            host_.reset();
            menu_.status = "CANNOT HOST: " + error;
            menu_.statusError = true;
            return;
        }
        target = "127.0.0.1";
        hostLabel_ = "HOST 127.0.0.1:" + std::to_string(port);
    } else {
        hostLabel_ = target + ":" + std::to_string(port);
    }

    screen_ = Screen::Connecting;
    menu_.connecting = true;
    menu_.status = hostLocal ? "OPENING THE GATE ON THIS MACHINE..." : "CALLING INTO THE DARK...";
    menu_.statusError = false;
    cancelPending_ = false;
    const std::string name = menu_.name;
    pending_ = std::async(std::launch::async, [target, port, name]() {
        ConnectResult result;
        result.session = Session::connect(target, port, name, &result.error);
        return result;
    });
}

void App::cancelConnection() {
    cancelPending_ = true;
    menu_.connecting = false;
    menu_.status = "CONNECTION CANCELLED";
    menu_.statusError = false;
    screen_ = Screen::Menu;
    EnableCursor();
    host_.reset();
}

void App::updatePendingConnection() {
    if (!pending_.valid()) return;
    if (pending_.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) return;
    ConnectResult result = pending_.get();
    if (cancelPending_ || screen_ != Screen::Connecting) {
        cancelPending_ = false;
        if (!session_) host_.reset();
        return;
    }
    if (!result.session) {
        screen_ = Screen::Menu;
        menu_.connecting = false;
        menu_.status = result.error.empty() ? "THE GATE REMAINS CLOSED" : result.error;
        menu_.statusError = true;
        host_.reset();
        EnableCursor();
        return;
    }
    session_ = std::move(result.session);
    screen_ = Screen::Playing;
    menu_.connecting = false;
    menu_.status.clear();
    paused_ = false;
    cameraYaw_ = 0.0f;
    cameraPitch_ = 0.34f;
    DisableCursor();
    updateCamera(0.0f);
}

void App::abandonRun(std::string reason) {
    session_.reset();
    host_.reset();
    EnableCursor();
    paused_ = false;
    screen_ = Screen::Menu;
    menu_.connecting = false;
    menu_.status = reason;
    menu_.statusError = true;
}

InputState App::gatherInput() const {
    InputState input;
    if (paused_ || !session_ || !IsWindowFocused()) {
        input.yaw = cameraYaw_;
        return input;
    }
    input.moveZ = (IsKeyDown(KEY_W) ? 1.0f : 0.0f) - (IsKeyDown(KEY_S) ? 1.0f : 0.0f);
    input.moveX = (IsKeyDown(KEY_D) ? 1.0f : 0.0f) - (IsKeyDown(KEY_A) ? 1.0f : 0.0f);
    input.yaw = cameraYaw_;
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) input.buttons |= proto::ButtonAttack;
    if (IsKeyDown(KEY_SPACE)) input.buttons |= proto::ButtonDodge;
    if (IsKeyDown(KEY_E)) input.buttons |= proto::ButtonInteract;
    if (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) {
        input.buttons |= proto::ButtonSprint;
    }
    return input;
}

void App::updatePlaying(float dt) {
    if (!session_) {
        screen_ = Screen::Menu;
        EnableCursor();
        return;
    }

    if (IsKeyPressed(KEY_ESCAPE)) {
        paused_ = !paused_;
        if (paused_) EnableCursor();
        else DisableCursor();
    }
    if (paused_) {
        if (IsKeyPressed(KEY_Q)) {
            abandonRun("RUN ABANDONED");
            menu_.statusError = false;
            return;
        }
        session_->update(dt, {});
        if (session_->failed()) {
            abandonRun(session_->error());
            return;
        }
        updateCamera(dt);
        return;
    }

    const Vector2 mouseDelta = GetMouseDelta();
    // Raylib's right-handed camera looking down +Z has screen-right = -X.
    // Decrease yaw on a rightward mouse delta so the view follows the mouse.
    cameraYaw_ = wrapAngle(cameraYaw_ - mouseDelta.x * 0.0026f);
    cameraPitch_ = clampf(cameraPitch_ + mouseDelta.y * 0.0021f, -0.10f, 0.82f);

    const InputState input = gatherInput();
    session_->update(dt, input);
    if (session_->failed()) {
        abandonRun(session_->error().empty() ? "the connection to the host was lost"
                                             : session_->error());
        return;
    }
    updateCamera(dt);
}

void App::updateCamera(float dt) {
    if (!session_) return;
    const ClientWorld& world = session_->world();
    const Vec2 position = world.localPosition(session_->playerId());
    const Vector3 target{position.x, 1.22f, position.y};
    const Vector3 offset{-std::sin(cameraYaw_) * std::cos(cameraPitch_),
                         std::sin(cameraPitch_),
                         -std::cos(cameraYaw_) * std::cos(cameraPitch_)};
    constexpr float kDistance = 4.75f;
    float allowed = 1.0f;
    for (int i = 1; i <= 18; ++i) {
        const float t = static_cast<float>(i) / 18.0f;
        const Vector3 probe = target + offset * (kDistance * t);
        if (!world.dungeon.isWalkable(probe.x, probe.z)) {
            allowed = static_cast<float>(i - 1) / 18.0f;
            break;
        }
    }
    allowed = clampf(allowed, 0.24f, 1.0f);
    camera_.position = target + offset * (kDistance * allowed);
    if (world.shake > 0.001f) {
        const float time = static_cast<float>(GetTime());
        camera_.position.x += std::sin(time * 91.0f) * world.shake * 0.24f;
        camera_.position.y += std::cos(time * 73.0f) * world.shake * 0.16f;
        camera_.position.z += std::sin(time * 67.0f) * world.shake * 0.2f;
    }
    camera_.target = target;
    camera_.up = {0.0f, 1.0f, 0.0f};
    camera_.fovy = 52.0f;
    camera_.projection = CAMERA_PERSPECTIVE;
    (void)dt;
}

void App::draw() {
    if (screen_ == Screen::Playing && session_) {
        renderer_.drawGame(session_->world(), camera_, session_->playerId(), menu_.name,
                           hostLabel_, fps_, paused_);
    } else {
        renderer_.drawMenu(menu_, static_cast<float>(GetTime()));
    }
}

}  // namespace gamza::client
