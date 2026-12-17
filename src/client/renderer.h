#pragma once

#include <string>

#include "raylib.h"
#include "gamza/core.h"
#include "session.h"

namespace gamza::client {

struct MenuState {
    std::string name = "WANDERER";
    std::string host = "127.0.0.1";
    std::string port = "7777";
    int focus = -1;  // 0 name, 1 host, 2 port
    bool connecting = false;
    bool statusError = false;
    bool hosting = false;
    std::string status;
};

struct MenuLayout {
    Rectangle panel;
    Rectangle nameField;
    Rectangle hostField;
    Rectangle portField;
    Rectangle hostButton;
    Rectangle joinButton;
    Rectangle quitButton;
};

MenuLayout menuLayout(int screenWidth, int screenHeight);

class Renderer {
public:
    bool init(std::string* error = nullptr);
    void shutdown();

    void drawMenu(const MenuState& menu, float time);
    void drawGame(const ClientWorld& world, const Camera3D& camera, int localId,
                  const std::string& playerName, const std::string& hostLabel, float fps,
                  bool paused);

private:
    void drawDungeon(const ClientWorld& world, const Camera3D& camera, float time);
    void drawGate(const ClientWorld& world, const Camera3D& camera, float time);
    void drawTorches(const ClientWorld& world, const Camera3D& camera, float time);
    void drawPickups(const ClientWorld& world, const Camera3D& camera, float time);
    void drawPlayers(const ClientWorld& world, const Camera3D& camera, int localId,
                     float time);
    void drawMonsters(const ClientWorld& world, const Camera3D& camera, float time);
    void drawFx(const ClientWorld& world, const Camera3D& camera);
    void drawHumanoid(Vector3 position, float yaw, Color primary, Color cloth, bool downed,
                      float walkPhase, float attack, bool local, float time);
    void drawCrawler(Vector3 position, float yaw, float time, bool windup);
    void drawBrute(Vector3 position, float yaw, float time, bool windup);
    void drawWarden(Vector3 position, float yaw, float time, bool windup);
    void drawHealthBar(const Camera3D& camera, Vector3 position, float fraction, Color color,
                       float width);
    void drawHud(const ClientWorld& world, int localId, const std::string& playerName,
                 const std::string& hostLabel, float fps, bool paused);
    void drawMinimap(const ClientWorld& world, int localId);
    void drawDamageNumbers(const ClientWorld& world, const Camera3D& camera);

    RenderTexture2D target_{};
    Texture2D white_{};
    Texture2D glow_{};
    Texture2D vignette_{};
    Camera3D activeCamera_{};
    bool ready_ = false;
};

}  // namespace gamza::client
