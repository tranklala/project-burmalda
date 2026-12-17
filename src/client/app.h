#pragma once

#include <future>
#include <memory>
#include <string>

#include "raylib.h"
#include "renderer.h"
#include "session.h"

namespace gamza::client {

class EmbeddedHost;

struct ConnectResult {
    std::unique_ptr<Session> session;
    std::string error;
};

class App {
public:
    App();
    ~App();

    bool init(std::string* error = nullptr);
    void run();
    void shutdown();

private:
    enum class Screen { Menu, Connecting, Playing };

    void update(float dt);
    void draw();
    void updateMenu(float dt);
    void updatePlaying(float dt);
    void updatePendingConnection();
    void updateCamera(float dt);
    void beginConnect(bool hostLocal);
    void cancelConnection();
    void abandonRun(std::string reason);
    InputState gatherInput() const;
    std::string defaultName() const;
    std::string envString(const char* name, const std::string& fallback) const;
    bool envFlag(const char* name) const;

    Renderer renderer_;
    Screen screen_ = Screen::Menu;
    MenuState menu_;
    std::unique_ptr<Session> session_;
    std::unique_ptr<EmbeddedHost> host_;
    std::future<ConnectResult> pending_;
    Camera3D camera_{};
    float cameraYaw_ = 0.0f;
    float cameraPitch_ = 0.34f;
    bool paused_ = false;
    bool cancelPending_ = false;
    bool shouldQuit_ = false;
    bool autoStarted_ = false;
    std::string hostLabel_;
    std::string seedText_;
    float fps_ = 60.0f;
};

}  // namespace gamza::client
