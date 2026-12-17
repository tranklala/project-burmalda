#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "raymath.h"
#include "rlgl.h"

namespace gamza::client {
namespace {

constexpr int kTargetWidth = 480;
constexpr int kTargetHeight = 270;

constexpr Color kBg{7, 9, 12, 255};
constexpr Color kFog{12, 17, 21, 255};
constexpr Color kStone{82, 86, 82, 255};
constexpr Color kStoneDark{54, 59, 56, 255};
constexpr Color kBone{216, 207, 184, 255};
constexpr Color kAccent{91, 232, 214, 255};
constexpr Color kEmber{255, 151, 74, 255};
constexpr Color kBlood{204, 65, 54, 255};
constexpr Color kAlly{255, 183, 92, 255};
constexpr Color kMoss{67, 89, 69, 255};
constexpr Color kSoul{99, 234, 220, 255};

Color mix(Color a, Color b, float t) {
    t = clampf(t, 0.0f, 1.0f);
    return {static_cast<unsigned char>(a.r + (b.r - a.r) * t),
            static_cast<unsigned char>(a.g + (b.g - a.g) * t),
            static_cast<unsigned char>(a.b + (b.b - a.b) * t),
            static_cast<unsigned char>(a.a + (b.a - a.a) * t)};
}

Color alpha(Color c, unsigned char a) {
    c.a = a;
    return c;
}

Color shade(Color c, float factor) {
    return {static_cast<unsigned char>(clampf(c.r * factor, 0, 255)),
            static_cast<unsigned char>(clampf(c.g * factor, 0, 255)),
            static_cast<unsigned char>(clampf(c.b * factor, 0, 255)), c.a};
}

Color fogged(Color c, Vector3 worldPos, const Camera3D& camera) {
    const float dx = camera.position.x - worldPos.x;
    const float dy = camera.position.y - worldPos.y;
    const float dz = camera.position.z - worldPos.z;
    const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    const float fog = clampf((dist - 9.0f) / 34.0f, 0.0f, 0.84f);
    return mix(c, kFog, fog);
}

float horizontalCameraYaw(const Camera3D& camera) {
    return std::atan2(camera.target.x - camera.position.x, camera.target.z - camera.position.z);
}

void text(const std::string& value, float x, float y, float size, Color color,
          float spacing = 1.0f) {
    DrawTextEx(GetFontDefault(), value.c_str(), {x + 2.0f, y + 2.0f}, size, spacing,
               {0, 0, 0, 170});
    DrawTextEx(GetFontDefault(), value.c_str(), {x, y}, size, spacing, color);
}

void textCentered(const std::string& value, float centerX, float y, float size, Color color,
                  float spacing = 1.0f) {
    const Vector2 measured = MeasureTextEx(GetFontDefault(), value.c_str(), size, spacing);
    text(value, centerX - measured.x * 0.5f, y, size, color, spacing);
}

float textWidth(const std::string& value, float size, float spacing = 1.0f) {
    return MeasureTextEx(GetFontDefault(), value.c_str(), size, spacing).x;
}

void panel(Rectangle rect, Color fill, Color border) {
    DrawRectangleRounded(rect, 0.035f, 6, fill);
    DrawRectangleRoundedLinesEx(rect, 0.035f, 6, 1.0f, border);
}

void drawButton(Rectangle rect, const std::string& label, bool hovered, bool primary) {
    const Color fill = primary ? (hovered ? Color{120, 255, 235, 255} : kAccent)
                               : (hovered ? Color{34, 42, 44, 255} : Color{18, 23, 25, 255});
    const Color line = primary ? kAccent : (hovered ? kAccent : Color{64, 74, 72, 255});
    panel(rect, fill, line);
    const Color labelColor = primary ? Color{8, 15, 16, 255} : kBone;
    textCentered(label, rect.x + rect.width * 0.5f, rect.y + (rect.height - 20.0f) * 0.5f, 20,
                 labelColor, 2.0f);
}

void field(Rectangle rect, const std::string& label, const std::string& value, bool focused,
           float time) {
    text(label, rect.x, rect.y - 20.0f, 13, focused ? kAccent : Color{132, 139, 133, 255}, 1.5f);
    DrawRectangleRounded(rect, 0.08f, 4, {12, 17, 19, 255});
    DrawRectangleRoundedLinesEx(rect, 0.08f, 4, focused ? 2.0f : 1.0f,
                                focused ? kAccent : Color{55, 65, 63, 255});
    text(value, rect.x + 12.0f, rect.y + 9.0f, 20, kBone, 1.0f);
    if (focused && std::fmod(time, 1.0f) < 0.55f) {
        const float width = textWidth(value, 20, 1.0f);
        DrawRectangle(static_cast<int>(rect.x + 12.0f + width + 2.0f),
                      static_cast<int>(rect.y + 8.0f), 2,
                      static_cast<int>(rect.height - 16.0f), kAccent);
    }
}

std::string floorName(int floor) {
    static const char* names[] = {"THE ASHEN HALLS", "BONE GARDEN", "THE DROWNED VAULT",
                                  "CINDER CHAPEL", "THE HOLLOW CHOIR", "SUNKEN NAVE"};
    return names[(std::max(1, floor) - 1) % 6];
}

}  // namespace

MenuLayout menuLayout(int screenWidth, int screenHeight) {
    MenuLayout layout{};
    const float width = std::min(600.0f, static_cast<float>(screenWidth) - 80.0f);
    const float height = 424.0f;
    float y = std::max(176.0f, static_cast<float>(screenHeight) * 0.24f);
    if (y + height > static_cast<float>(screenHeight) - 58.0f) {
        y = std::max(72.0f, static_cast<float>(screenHeight) - height - 58.0f);
    }
    layout.panel = {(screenWidth - width) * 0.5f, y, width, height};
    const float left = layout.panel.x + 36.0f;
    const float fieldWidth = width - 72.0f;
    layout.nameField = {left, layout.panel.y + 58.0f, fieldWidth, 38.0f};
    layout.hostField = {left, layout.panel.y + 124.0f, fieldWidth, 38.0f};
    layout.portField = {left, layout.panel.y + 190.0f, fieldWidth, 38.0f};
    layout.hostButton = {left, layout.panel.y + 254.0f, fieldWidth, 44.0f};
    layout.joinButton = {left, layout.panel.y + 308.0f, fieldWidth, 44.0f};
    layout.quitButton = {left, layout.panel.y + 362.0f, fieldWidth, 44.0f};
    return layout;
}

bool Renderer::init(std::string* error) {
    target_ = LoadRenderTexture(kTargetWidth, kTargetHeight);
    if (target_.texture.id == 0) {
        if (error) *error = "cannot create the 480x270 render target";
        return false;
    }
    SetTextureFilter(target_.texture, TEXTURE_FILTER_POINT);

    Image whiteImage = GenImageColor(1, 1, WHITE);
    white_ = LoadTextureFromImage(whiteImage);
    UnloadImage(whiteImage);

    Image glowImage = GenImageColor(64, 64, BLANK);
    for (int y = 0; y < glowImage.height; ++y) {
        for (int x = 0; x < glowImage.width; ++x) {
            const float dx = (x + 0.5f) / 64.0f - 0.5f;
            const float dy = (y + 0.5f) / 64.0f - 0.5f;
            const float d = std::sqrt(dx * dx + dy * dy) * 2.0f;
            const float a = std::pow(clampf(1.0f - d, 0.0f, 1.0f), 2.2f);
            ImageDrawPixel(&glowImage, x, y,
                           {255, 255, 255, static_cast<unsigned char>(a * 255.0f)});
        }
    }
    glow_ = LoadTextureFromImage(glowImage);
    UnloadImage(glowImage);
    SetTextureFilter(glow_, TEXTURE_FILTER_BILINEAR);

    Image vignetteImage = GenImageColor(256, 256, BLANK);
    for (int y = 0; y < 256; ++y) {
        for (int x = 0; x < 256; ++x) {
            const float dx = (x + 0.5f) / 128.0f - 1.0f;
            const float dy = (y + 0.5f) / 128.0f - 1.0f;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float a = clampf((d - 0.48f) / 0.62f, 0.0f, 1.0f);
            ImageDrawPixel(&vignetteImage, x, y,
                           {0, 0, 0, static_cast<unsigned char>(a * 225.0f)});
        }
    }
    vignette_ = LoadTextureFromImage(vignetteImage);
    UnloadImage(vignetteImage);
    SetTextureFilter(vignette_, TEXTURE_FILTER_BILINEAR);

    ready_ = white_.id != 0 && glow_.id != 0 && vignette_.id != 0;
    if (!ready_ && error) *error = "cannot create renderer helper textures";
    return ready_;
}

void Renderer::shutdown() {
    if (white_.id != 0) UnloadTexture(white_);
    if (glow_.id != 0) UnloadTexture(glow_);
    if (vignette_.id != 0) UnloadTexture(vignette_);
    if (target_.id != 0) UnloadRenderTexture(target_);
    white_ = {};
    glow_ = {};
    vignette_ = {};
    target_ = {};
    ready_ = false;
}

void Renderer::drawMenu(const MenuState& menu, float time) {
    const int width = GetScreenWidth();
    const int height = GetScreenHeight();
    ClearBackground(kBg);
    DrawRectangleGradientV(0, 0, width, height, {12, 17, 20, 255}, {4, 6, 8, 255});

    const MenuLayout layout = menuLayout(width, height);
    const Vector2 center{layout.panel.x + layout.panel.width * 0.5f,
                         layout.panel.y + layout.panel.height * 0.5f};
    for (int ring = 0; ring < 5; ++ring) {
        const float radius = 165.0f + ring * 44.0f + std::sin(time * 0.3f + ring) * 8.0f;
        DrawCircleLines(static_cast<int>(center.x), static_cast<int>(center.y),
                        static_cast<int>(radius), alpha(kAccent, static_cast<unsigned char>(10 + ring * 3)));
    }

    for (int i = 0; i < 110; ++i) {
        const uint32_t h = hash32(static_cast<uint32_t>(i) * 2654435761u);
        const float x = static_cast<float>(h % static_cast<uint32_t>(std::max(1, width)));
        const float speed = 7.0f + static_cast<float>((h >> 8u) % 24u);
        const float start = static_cast<float>((h >> 16u) % static_cast<uint32_t>(std::max(1, height)));
        float y = std::fmod(start + height - time * speed, static_cast<float>(height));
        const float size = 1.0f + static_cast<float>((h >> 24u) % 3u);
        const float flicker = 0.25f + 0.35f * std::sin(time * 2.0f + i);
        DrawRectangle(static_cast<int>(x), static_cast<int>(y), static_cast<int>(size),
                      static_cast<int>(size + 1), alpha(kEmber, static_cast<unsigned char>(55 * flicker)));
    }

    textCentered("ASHEN", static_cast<float>(width) * 0.5f, 20.0f, 60.0f, kBone, 9.0f);
    textCentered("DEPTHS", static_cast<float>(width) * 0.5f, 74.0f, 60.0f, kAccent, 9.0f);
    textCentered("TWO SOULS. ONE DESCENT.", static_cast<float>(width) * 0.5f, 142.0f, 14.0f,
                 Color{150, 157, 150, 255}, 4.0f);

    panel(layout.panel, {11, 15, 18, 242}, {52, 63, 60, 255});
    text("OPEN THE GATE", layout.panel.x + 36.0f, layout.panel.y + 20.0f, 15.0f, kAccent,
         2.0f);
    text(menu.connecting ? "CONNECTING TO A HOST" : "CO-OP DESCENT",
         layout.panel.x + layout.panel.width - 36.0f -
             textWidth(menu.connecting ? "CONNECTING TO A HOST" : "CO-OP DESCENT", 12.0f, 1.5f),
         layout.panel.y + 22.0f, 12.0f, Color{120, 128, 122, 255}, 1.5f);

    field(layout.nameField, "SOUL NAME", menu.name, menu.focus == 0, time);
    field(layout.hostField, "HOST ADDRESS", menu.host, menu.focus == 1, time);
    field(layout.portField, "TCP PORT", menu.port, menu.focus == 2, time);

    const Vector2 mouse = GetMousePosition();
    drawButton(layout.hostButton, menu.connecting ? "OPENING..." : "HOST & PLAY",
               !menu.connecting && CheckCollisionPointRec(mouse, layout.hostButton), true);
    drawButton(layout.joinButton, "JOIN GAME",
               !menu.connecting && CheckCollisionPointRec(mouse, layout.joinButton), false);
    drawButton(layout.quitButton, "LEAVE THE DEPTHS",
               !menu.connecting && CheckCollisionPointRec(mouse, layout.quitButton), false);

    if (!menu.status.empty()) {
        const Color statusColor = menu.statusError ? kBlood : Color{142, 188, 160, 255};
        const float y = layout.panel.y + layout.panel.height + 12.0f;
        textCentered(menu.status, static_cast<float>(width) * 0.5f, y, 14.0f, statusColor, 1.0f);
    }

    textCentered("HOST RUNS THE WORLD ON THIS MACHINE  //  JOIN USES THE HOST'S PUBLIC ADDRESS",
                 static_cast<float>(width) * 0.5f, static_cast<float>(height) - 42.0f, 12.0f,
                 Color{102, 110, 105, 255}, 2.0f);
    textCentered("C++20  //  raylib  //  NATIVE TCP  //  PROCEDURAL CO-OP",
                 static_cast<float>(width) * 0.5f, static_cast<float>(height) - 22.0f, 11.0f,
                 Color{72, 79, 76, 255}, 2.0f);
}

void Renderer::drawGame(const ClientWorld& world, const Camera3D& camera, int localId,
                        const std::string& playerName, const std::string& hostLabel, float fps,
                        bool paused) {
    BeginTextureMode(target_);
    activeCamera_ = camera;
    ClearBackground(kFog);
    BeginMode3D(camera);
    drawDungeon(world, camera, world.time);
    drawGate(world, camera, world.time);
    drawTorches(world, camera, world.time);
    drawPickups(world, camera, world.time);
    drawPlayers(world, camera, localId, world.time);
    drawMonsters(world, camera, world.time);
    drawFx(world, camera);
    EndMode3D();
    drawDamageNumbers(world, camera);
    EndTextureMode();

    ClearBackground(BLACK);
    const float screenWidth = static_cast<float>(GetScreenWidth());
    const float screenHeight = static_cast<float>(GetScreenHeight());
    const float scale = std::min(screenWidth / kTargetWidth, screenHeight / kTargetHeight);
    const float drawWidth = kTargetWidth * scale;
    const float drawHeight = kTargetHeight * scale;
    const float drawX = (screenWidth - drawWidth) * 0.5f;
    const float drawY = (screenHeight - drawHeight) * 0.5f;
    const Rectangle destination{drawX, drawY, drawWidth, drawHeight};
    DrawTexturePro(target_.texture, {0, 0, static_cast<float>(kTargetWidth),
                                     -static_cast<float>(kTargetHeight)},
                   destination, {0, 0}, 0.0f, WHITE);

    for (int y = static_cast<int>(drawY); y < static_cast<int>(drawY + drawHeight); y += 3) {
        DrawRectangle(static_cast<int>(drawX), y, static_cast<int>(drawWidth), 1, {0, 0, 0, 24});
    }
    DrawTexturePro(vignette_, {0, 0, 256, 256}, destination, {0, 0}, 0.0f, WHITE);

    if (world.gateFlash > 0.01f) {
        DrawRectangle(0, 0, static_cast<int>(screenWidth), static_cast<int>(screenHeight),
                      alpha(kAccent, static_cast<unsigned char>(40 * world.gateFlash)));
    }
    if (world.hurtFlash > 0.01f) {
        DrawRectangle(0, 0, static_cast<int>(screenWidth), static_cast<int>(screenHeight),
                      alpha(kBlood, static_cast<unsigned char>(105 * world.hurtFlash)));
    }
    drawHud(world, localId, playerName, hostLabel, fps, paused);
}

void Renderer::drawDungeon(const ClientWorld& world, const Camera3D& camera, float time) {
    if (!world.hasDungeon) return;
    const Dungeon& dungeon = world.dungeon;
    for (int y = 0; y < dungeon.height; ++y) {
        for (int x = 0; x < dungeon.width; ++x) {
            const Cell cell = dungeon.cellAt(x, y);
            const Vector3 center{x + 0.5f, 0.0f, y + 0.5f};
            if (cell == Cell::Floor || cell == Cell::Door || cell == Cell::Exit) {
                const uint32_t h = hash32(static_cast<uint32_t>(x) * 73856093u ^
                                          static_cast<uint32_t>(y) * 19349663u ^ dungeon.seed);
                Color color = shade(Color{64, 69, 65, 255},
                                    0.82f + static_cast<float>(h % 17u) / 48.0f);
                if (h % 11u == 0u) color = mix(color, kMoss, 0.55f);
                if (cell == Cell::Exit) color = mix(color, Color{35, 71, 67, 255}, 0.7f);
                DrawPlane(center, {1.0f, 1.0f}, fogged(color, center, camera));
                if (h % 37u == 0u) {
                    DrawCube({x + 0.25f + static_cast<float>(h % 5u) * 0.1f, 0.035f,
                              y + 0.3f + static_cast<float>((h >> 3u) % 5u) * 0.1f},
                             0.16f, 0.07f, 0.13f, fogged(shade(kStone, 0.7f), center, camera));
                }
            } else {
                bool exposed = false;
                if (dungeon.isWalkable(x - 1, y) || dungeon.isWalkable(x + 1, y) ||
                    dungeon.isWalkable(x, y - 1) || dungeon.isWalkable(x, y + 1)) {
                    exposed = true;
                }
                if (!exposed) continue;
                const uint32_t h = hash32(static_cast<uint32_t>(x) * 83492791u ^
                                          static_cast<uint32_t>(y) * 29892737u ^ dungeon.seed);
                const Color wall = shade(kStone, 0.72f + static_cast<float>(h % 21u) / 38.0f);
                const Vector3 wallCenter{x + 0.5f, 1.45f, y + 0.5f};
                DrawCube(wallCenter, 1.0f, 2.9f, 1.0f, fogged(wall, wallCenter, camera));
                const Color mortar = fogged(shade(wall, 0.52f), wallCenter, camera);
                DrawCube({x + 0.5f, 0.94f, y + 0.5f}, 1.015f, 0.035f, 1.015f, mortar);
                DrawCube({x + 0.5f, 1.9f, y + 0.5f}, 1.015f, 0.035f, 1.015f, mortar);
                DrawCube({x + 0.5f, 2.94f, y + 0.5f}, 1.02f, 0.08f, 1.02f,
                         fogged(shade(wall, 0.55f), wallCenter, camera));
            }
        }
    }
    (void)time;
}

void Renderer::drawGate(const ClientWorld& world, const Camera3D& camera, float time) {
    if (!world.hasDungeon) return;
    const Vec2 gate = world.dungeon.gate;
    const bool open = world.snapshot.cleared != 0;
    const Color portal = open ? kAccent : Color{164, 69, 54, 255};
    const Vector3 base{gate.x, 0.0f, gate.y};
    for (int i = 0; i < 4; ++i) {
        const float angle = static_cast<float>(i) * kPi * 0.5f + kPi * 0.25f;
        const Vector3 position{gate.x + std::cos(angle) * 1.25f, 1.5f,
                               gate.y + std::sin(angle) * 1.25f};
        DrawCube(position, 0.28f, 3.0f, 0.28f,
                 fogged(open ? mix(kStone, kAccent, 0.18f) : shade(kStone, 0.7f), position, camera));
        DrawCube({position.x, 2.98f, position.z}, 0.42f, 0.16f, 0.42f,
                 fogged(shade(kStone, 0.55f), position, camera));
    }
    DrawCircle3D({gate.x, 0.03f, gate.y}, 1.3f, {1, 0, 0}, 90.0f, alpha(portal, 150));

    BeginBlendMode(RL_BLEND_ADDITIVE);
    DrawBillboard(camera, glow_, {gate.x, 1.35f, gate.y}, open ? 3.3f : 2.1f,
                  alpha(portal, open ? 135 : 65));
    EndBlendMode();

    for (int i = 0; i < 10; ++i) {
        const float angle = time * (open ? 0.9f : 0.25f) + static_cast<float>(i) * 0.628f;
        const float radius = 0.95f + std::sin(time * 1.5f + i) * 0.08f;
        const float y = 0.55f + static_cast<float>(i % 5) * 0.42f +
                        std::sin(time * 2.0f + i * 0.7f) * 0.12f;
        DrawCube({gate.x + std::cos(angle) * radius, y, gate.y + std::sin(angle) * radius},
                 0.10f, 0.10f, 0.10f, alpha(open ? kAccent : kBlood, open ? 220 : 120));
    }
    (void)base;
}

void Renderer::drawTorches(const ClientWorld& world, const Camera3D& camera, float time) {
    if (!world.hasDungeon) return;
    int index = 0;
    for (const Vec2 torch : world.dungeon.torchSpots) {
        const float flicker = 0.88f + 0.12f * std::sin(time * 11.0f + index * 2.3f);
        DrawCube({torch.x, 1.0f, torch.y}, 0.11f, 2.0f, 0.11f,
                 fogged(Color{48, 35, 27, 255}, {torch.x, 1.0f, torch.y}, camera));
        DrawCube({torch.x, 1.96f, torch.y}, 0.30f, 0.12f, 0.30f,
                 fogged(Color{35, 29, 25, 255}, {torch.x, 2.0f, torch.y}, camera));
        BeginBlendMode(RL_BLEND_ADDITIVE);
        DrawBillboard(camera, glow_, {torch.x, 2.15f, torch.y}, 1.55f * flicker,
                      alpha(kEmber, 120));
        DrawSphereEx({torch.x, 2.12f, torch.y}, 0.11f, 5, 4,
                     alpha(Color{255, 219, 142, 255}, 235));
        EndBlendMode();
        ++index;
    }
}

void Renderer::drawPickups(const ClientWorld& world, const Camera3D& camera, float time) {
    for (const proto::PickupSnapshot& pickup : world.snapshot.pickups) {
        const float bob = std::sin(time * 2.4f + pickup.x * 1.7f) * 0.12f;
        const Color color{113, 235, 157, 255};
        DrawCube({pickup.x, 0.42f + bob, pickup.z}, 0.18f, 0.18f, 0.18f, color);
        DrawCubeWires({pickup.x, 0.42f + bob, pickup.z}, 0.24f, 0.24f, 0.24f, alpha(color, 160));
        BeginBlendMode(RL_BLEND_ADDITIVE);
        DrawBillboard(camera, glow_, {pickup.x, 0.55f + bob, pickup.z}, 1.25f, alpha(color, 105));
        EndBlendMode();
    }
}

void Renderer::drawMonsters(const ClientWorld& world, const Camera3D& camera, float time) {
    for (const proto::MonsterSnapshot& monster : world.snapshot.monsters) {
        const auto it = world.monsters.find(monster.id);
        if (it == world.monsters.end()) continue;
        const Vec2 position = it->second.position();
        const float yaw = it->second.yaw();
        const Vector3 p{position.x, 0.0f, position.y};
        DrawPlane({p.x, 0.012f, p.z}, {0.9f, 0.9f}, {0, 0, 0, 70});
        const bool windup = monster.state == proto::MonsterWindup;
        const float phase = time * 2.6f + static_cast<float>(monster.id);
        if (monster.type == 0) {
            drawCrawler(p, yaw, phase, windup);
        } else if (monster.type == 1) {
            drawBrute(p, yaw, phase, windup);
        } else {
            drawWarden(p, yaw, phase, windup);
        }
        if (monster.hp < monster.maxHp || windup) {
            const Color healthColor = windup ? kBlood : kEmber;
            drawHealthBar(camera, {p.x, p.y + (monster.type == 1 ? 2.35f : 1.95f), p.z},
                          static_cast<float>(monster.hp) / static_cast<float>(monster.maxHp),
                          healthColor, monster.type == 1 ? 1.1f : 0.85f);
        }
        if (windup) {
            DrawCircle3D({p.x, 0.025f, p.z}, 0.9f, {1, 0, 0}, 90.0f, alpha(kBlood, 130));
        }
    }
}

void Renderer::drawPlayers(const ClientWorld& world, const Camera3D& camera, int localId,
                           float time) {
    const float localYaw = horizontalCameraYaw(camera);
    for (const proto::PlayerSnapshot& player : world.snapshot.players) {
        const auto it = world.players.find(player.id);
        if (it == world.players.end()) continue;
        const bool isLocal = static_cast<int>(player.id) == localId;
        const Vec2 position = isLocal ? world.localPosition(localId) : it->second.position();
        const float yaw = isLocal ? localYaw : it->second.yaw();
        const bool downed = (player.flags & proto::PlayerDowned) != 0;
        const bool attacking = isLocal ? world.localAttackAnim > 0.0f
                                       : (player.flags & proto::PlayerAttacking) != 0;
        const float attack = isLocal ? world.localAttackAnim / 0.22f : (attacking ? 0.75f : 0.0f);
        const float walk = isLocal ? world.localWalkPhase
                                   : time * 4.2f + static_cast<float>(player.id) * 2.1f;
        const Color primary = isLocal ? kAccent : kAlly;
        const Color cloth = isLocal ? Color{33, 73, 73, 255} : Color{82, 55, 28, 255};
        DrawPlane({position.x, 0.011f, position.y}, {0.85f, 0.85f}, {0, 0, 0, 85});
        drawHumanoid({position.x, 0.0f, position.y}, yaw, primary, cloth, downed, walk, attack,
                     isLocal, time);
        if (downed && player.revivePercent > 0) {
            drawHealthBar(camera, {position.x, 1.45f, position.y},
                          static_cast<float>(player.revivePercent) / 100.0f, kAccent, 1.0f);
        }
        if (!isLocal) {
            drawHealthBar(camera, {position.x, 2.1f, position.y},
                          static_cast<float>(player.hp) / static_cast<float>(player.maxHp),
                          kAlly, 0.95f);
        }
    }
}

void Renderer::drawHumanoid(Vector3 position, float yaw, Color primary, Color cloth, bool downed,
                            float walkPhase, float attack, bool local, float time) {
    rlPushMatrix();
    rlTranslatef(position.x, position.y, position.z);
    rlRotatef(yaw * RAD2DEG, 0.0f, 1.0f, 0.0f);
    if (downed) {
        rlTranslatef(0.0f, 0.22f, 0.0f);
        rlRotatef(82.0f, 0.0f, 0.0f, 1.0f);
    }
    const float swing = std::sin(walkPhase) * 0.55f;
    const float armSwing = std::sin(walkPhase + kPi) * 0.45f;
    if (!downed) {
        rlPushMatrix();
        rlTranslatef(-0.16f, 0.74f, 0.0f);
        rlRotatef(swing * 42.0f, 1.0f, 0.0f, 0.0f);
        DrawCube({0.0f, -0.3f, 0.0f}, 0.18f, 0.62f, 0.2f, shade(cloth, 0.8f));
        DrawCube({0.0f, -0.61f, 0.06f}, 0.2f, 0.12f, 0.28f, Color{28, 28, 28, 255});
        rlPopMatrix();

        rlPushMatrix();
        rlTranslatef(0.16f, 0.74f, 0.0f);
        rlRotatef(-swing * 42.0f, 1.0f, 0.0f, 0.0f);
        DrawCube({0.0f, -0.3f, 0.0f}, 0.18f, 0.62f, 0.2f, shade(cloth, 0.8f));
        DrawCube({0.0f, -0.61f, 0.06f}, 0.2f, 0.12f, 0.28f, Color{28, 28, 28, 255});
        rlPopMatrix();
    }

    DrawCube({0.0f, 1.12f, 0.0f}, 0.55f, 0.72f, 0.32f, cloth);
    DrawCube({0.0f, 1.1f, -0.2f}, 0.62f, 0.9f, 0.08f, shade(cloth, 0.6f));
    DrawCube({0.0f, 0.78f, 0.0f}, 0.43f, 0.12f, 0.34f, Color{28, 25, 22, 255});
    DrawCube({0.34f, 1.39f, 0.0f}, 0.22f, 0.16f, 0.36f, shade(primary, 0.5f));
    DrawCube({-0.34f, 1.39f, 0.0f}, 0.22f, 0.16f, 0.36f, shade(primary, 0.5f));

    DrawCube({0.0f, 1.63f, 0.0f}, 0.32f, 0.32f, 0.3f, Color{159, 132, 104, 255});
    DrawCube({0.0f, 1.76f, -0.03f}, 0.4f, 0.16f, 0.36f, cloth);
    DrawCube({-0.07f, 1.64f, 0.17f}, 0.05f, 0.05f, 0.03f, kEmber);
    DrawCube({0.07f, 1.64f, 0.17f}, 0.05f, 0.05f, 0.03f, kEmber);

    rlPushMatrix();
    rlTranslatef(-0.35f, 1.35f, 0.0f);
    rlRotatef(armSwing * 38.0f, 1.0f, 0.0f, 0.0f);
    DrawCube({0.0f, -0.27f, 0.0f}, 0.16f, 0.55f, 0.18f, shade(cloth, 1.08f));
    rlPopMatrix();

    rlPushMatrix();
    rlTranslatef(0.35f, 1.35f, 0.0f);
    rlRotatef(-armSwing * 28.0f - attack * 92.0f, 1.0f, 0.0f, 0.0f);
    DrawCube({0.0f, -0.27f, 0.0f}, 0.16f, 0.55f, 0.18f, shade(cloth, 1.08f));
    rlPushMatrix();
    rlTranslatef(0.0f, -0.48f, 0.06f);
    rlRotatef(-20.0f + attack * 50.0f, 1.0f, 0.0f, 0.0f);
    DrawCube({0.0f, -0.36f, 0.08f}, 0.055f, 0.74f, 0.045f, Color{178, 194, 190, 255});
    DrawCube({0.0f, -0.75f, 0.08f}, 0.09f, 0.09f, 0.08f, primary);
    rlPopMatrix();
    rlPopMatrix();

    rlPopMatrix();

    if (local && !downed) {
        DrawCircle3D({position.x, 0.03f, position.z}, 0.55f, {1, 0, 0}, 90.0f,
                     alpha(primary, 55));
    }
    if (downed) {
        BeginBlendMode(RL_BLEND_ADDITIVE);
        DrawBillboard(activeCamera_, glow_, {position.x, 0.65f + std::sin(time * 2.0f) * 0.08f,
                                           position.z},
                      0.9f, alpha(kSoul, 70));
        EndBlendMode();
    }
}

void Renderer::drawCrawler(Vector3 position, float yaw, float time, bool windup) {
    rlPushMatrix();
    rlTranslatef(position.x, position.y, position.z);
    rlRotatef(yaw * RAD2DEG, 0.0f, 1.0f, 0.0f);
    const Color body = windup ? mix(Color{122, 52, 38, 255}, kBlood, 0.5f)
                              : Color{106, 62, 47, 255};
    DrawCube({0.0f, 0.48f, 0.0f}, 0.62f, 0.34f, 0.78f, body);
    DrawCube({0.0f, 0.5f, 0.5f}, 0.4f, 0.3f, 0.34f, shade(body, 1.15f));
    DrawCube({-0.1f, 0.54f, 0.69f}, 0.06f, 0.06f, 0.04f, kEmber);
    DrawCube({0.1f, 0.54f, 0.69f}, 0.06f, 0.06f, 0.04f, kEmber);
    for (int i = 0; i < 4; ++i) {
        const float side = (i % 2 == 0) ? -1.0f : 1.0f;
        const float front = (i < 2) ? 0.26f : -0.26f;
        rlPushMatrix();
        rlTranslatef(side * 0.36f, 0.42f, front);
        rlRotatef(std::sin(time + i) * 22.0f, 0.0f, 0.0f, 1.0f);
        DrawCube({0.0f, -0.2f, 0.0f}, 0.1f, 0.42f, 0.12f, shade(body, 0.7f));
        rlPopMatrix();
    }
    DrawCube({0.0f, 0.48f, -0.46f}, 0.12f, 0.12f, 0.4f, shade(body, 0.65f));
    rlPopMatrix();
}

void Renderer::drawBrute(Vector3 position, float yaw, float time, bool windup) {
    rlPushMatrix();
    rlTranslatef(position.x, position.y, position.z);
    rlRotatef(yaw * RAD2DEG, 0.0f, 1.0f, 0.0f);
    const Color body = windup ? mix(Color{126, 91, 63, 255}, kBlood, 0.45f)
                              : Color{118, 92, 64, 255};
    const float breathe = 1.0f + std::sin(time * 2.2f) * 0.02f;
    DrawCube({0.0f, 1.05f * breathe, 0.0f}, 0.95f, 1.15f, 0.72f, body);
    DrawCube({0.0f, 1.7f, 0.05f}, 0.55f, 0.45f, 0.5f, shade(body, 1.16f));
    DrawCube({-0.22f, 1.72f, 0.28f}, 0.07f, 0.07f, 0.05f, kEmber);
    DrawCube({0.22f, 1.72f, 0.28f}, 0.07f, 0.07f, 0.05f, kEmber);
    DrawCube({-0.42f, 1.88f, 0.02f}, 0.1f, 0.4f, 0.1f, kBone);
    DrawCube({0.42f, 1.88f, 0.02f}, 0.1f, 0.4f, 0.1f, kBone);
    for (int side = -1; side <= 1; side += 2) {
        rlPushMatrix();
        rlTranslatef(side * 0.62f, 1.36f, 0.0f);
        rlRotatef(side * (18.0f + std::sin(time * 3.0f) * 8.0f), 0.0f, 0.0f, 1.0f);
        DrawCube({0.0f, -0.36f, 0.0f}, 0.28f, 0.85f, 0.3f, shade(body, 0.92f));
        DrawCube({0.0f, -0.82f, 0.05f}, 0.34f, 0.22f, 0.36f, shade(body, 1.22f));
        rlPopMatrix();
        rlPushMatrix();
        rlTranslatef(side * 0.27f, 0.62f, 0.0f);
        rlRotatef(side * 12.0f, 0.0f, 0.0f, 1.0f);
        DrawCube({0.0f, -0.31f, 0.0f}, 0.28f, 0.62f, 0.32f, shade(body, 0.75f));
        rlPopMatrix();
    }
    rlPopMatrix();
}

void Renderer::drawWarden(Vector3 position, float yaw, float time, bool windup) {
    const float floatY = 0.18f + std::sin(time * 1.4f) * 0.1f;
    rlPushMatrix();
    rlTranslatef(position.x, position.y + floatY, position.z);
    rlRotatef(yaw * RAD2DEG, 0.0f, 1.0f, 0.0f);
    const Color robe = windup ? mix(Color{57, 51, 88, 255}, kBlood, 0.45f)
                              : Color{53, 52, 79, 255};
    DrawCylinderEx({0.0f, 0.0f, 0.0f}, {0.0f, 1.45f, 0.0f}, 0.58f, 0.16f, 6, robe);
    DrawCylinderEx({0.0f, 1.35f, 0.0f}, {0.0f, 1.52f, 0.0f}, 0.2f, 0.3f, 6,
                   shade(robe, 1.25f));
    DrawSphereEx({0.0f, 1.72f, 0.0f}, 0.26f, 5, 4, Color{145, 139, 163, 255});
    DrawCube({-0.08f, 1.74f, 0.23f}, 0.05f, 0.05f, 0.04f, kAccent);
    DrawCube({0.08f, 1.74f, 0.23f}, 0.05f, 0.05f, 0.04f, kAccent);
    DrawCube({-0.23f, 1.94f, 0.0f}, 0.1f, 0.2f, 0.1f, kBone);
    DrawCube({0.23f, 1.94f, 0.0f}, 0.1f, 0.2f, 0.1f, kBone);
    DrawSphereEx({0.0f, 1.09f, 0.22f}, 0.15f, 5, 4, alpha(kAccent, 210));
    for (int side = -1; side <= 1; side += 2) {
        DrawCube({side * 0.5f, 1.15f, 0.0f}, 0.12f, 0.6f, 0.12f, shade(robe, 0.8f));
        DrawSphereEx({side * 0.5f, 0.83f, 0.0f}, 0.09f, 4, 4, Color{146, 137, 120, 255});
    }
    rlPopMatrix();
    BeginBlendMode(RL_BLEND_ADDITIVE);
    DrawBillboard(activeCamera_, glow_, {position.x, position.y + floatY + 1.1f, position.z},
                  windup ? 1.9f : 1.2f, alpha(windup ? kBlood : kAccent, 55));
    EndBlendMode();
}

void Renderer::drawHealthBar(const Camera3D& camera, Vector3 position, float fraction, Color color,
                             float width) {
    fraction = clampf(fraction, 0.0f, 1.0f);
    const float height = 0.11f;
    const Vector3 toCamera = Vector3Normalize(Vector3Subtract(camera.position, position));
    const Vector3 right = Vector3Normalize(Vector3CrossProduct({0.0f, 1.0f, 0.0f}, toCamera));
    DrawBillboardRec(camera, white_, {0, 0, 1, 1}, position, {width, height}, {0, 0, 0, 170});
    if (fraction > 0.0f) {
        const Vector3 fillPosition =
            position + right * (width * (fraction - 1.0f) * 0.5f);
        DrawBillboardRec(camera, white_, {0, 0, 1, 1}, fillPosition,
                         {width * fraction, height * 0.62f}, color);
    }
}

void Renderer::drawFx(const ClientWorld& world, const Camera3D& camera) {
    for (const RingFx& ring : world.rings) {
        const float alphaValue = clampf(ring.life / ring.maxLife, 0.0f, 1.0f);
        DrawCircle3D({ring.x, ring.y, ring.z}, ring.radius, {1, 0, 0}, 90.0f,
                     alpha({ring.color.r, ring.color.g, ring.color.b, 255},
                           static_cast<unsigned char>(alphaValue * 180.0f)));
    }
    BeginBlendMode(RL_BLEND_ADDITIVE);
    for (const Particle& particle : world.particles) {
        const float t = clampf(particle.life / particle.maxLife, 0.0f, 1.0f);
        const Color color = {particle.color.r, particle.color.g, particle.color.b,
                             static_cast<unsigned char>(t * 255.0f)};
        DrawCube({particle.x, particle.y, particle.z}, particle.size, particle.size,
                 particle.size, color);
    }
    EndBlendMode();
    (void)camera;
}

void Renderer::drawDamageNumbers(const ClientWorld& world, const Camera3D& camera) {
    for (const DamagePop& pop : world.damagePops) {
        const float t = clampf(pop.life / 0.95f, 0.0f, 1.0f);
        const Vector2 screen = GetWorldToScreenEx({pop.x, pop.y, pop.z}, camera, kTargetWidth, kTargetHeight);
        if (screen.x < 0 || screen.y < 0 || screen.x > kTargetWidth || screen.y > kTargetHeight) {
            continue;
        }
        const std::string value = (pop.critical ? "!" : "") + std::to_string(pop.value);
        const float width = textWidth(value, pop.critical ? 14.0f : 11.0f, 1.0f);
        text(value, screen.x - width * 0.5f, screen.y, pop.critical ? 14.0f : 11.0f,
             alpha(pop.critical ? kEmber : kBone, static_cast<unsigned char>(t * 255.0f)));
    }
}

void Renderer::drawHud(const ClientWorld& world, int localId, const std::string& playerName,
                       const std::string& hostLabel, float fps, bool paused) {
    const float width = static_cast<float>(GetScreenWidth());
    const float height = static_cast<float>(GetScreenHeight());
    const proto::PlayerSnapshot* local = world.localPlayer(localId);
    const proto::PlayerSnapshot* ally = world.allyPlayer(localId);

    text(std::string("DEPTH ") + (world.floor < 10 ? "0" : "") + std::to_string(world.floor), 26.0f, 22.0f,
         28.0f, kBone, 2.0f);
    text(floorName(world.floor), 27.0f, 53.0f, 13.0f, Color{142, 149, 142, 255}, 2.0f);
    if (world.hasSnapshot) {
        if (world.snapshot.cleared != 0) {
            text("THE GATE IS OPEN", 27.0f, 79.0f, 15.0f, kAccent, 2.0f);
        } else {
            text("HOSTILES " + std::to_string(world.remainingMonsters()), 27.0f, 79.0f, 15.0f,
                 kEmber, 2.0f);
        }
    }

    const float panelWidth = 306.0f;
    const Rectangle localPanel{24.0f, height - 116.0f, panelWidth, 90.0f};
    panel(localPanel, {9, 13, 15, 220}, {47, 58, 56, 255});
    text(playerName.empty() ? "YOU" : playerName, localPanel.x + 16.0f, localPanel.y + 12.0f,
         16.0f, kAccent, 2.0f);
    const float hpFraction =
        local ? clampf(static_cast<float>(local->hp) / static_cast<float>(local->maxHp), 0.0f, 1.0f)
              : 0.0f;
    DrawRectangle(static_cast<int>(localPanel.x + 16.0f),
                  static_cast<int>(localPanel.y + 38.0f),
                  static_cast<int>(panelWidth - 32.0f), 13, {28, 22, 22, 255});
    DrawRectangle(static_cast<int>(localPanel.x + 16.0f),
                  static_cast<int>(localPanel.y + 38.0f),
                  static_cast<int>((panelWidth - 32.0f) * hpFraction), 13,
                  hpFraction < 0.3f ? kBlood : Color{196, 83, 63, 255});
    text(std::to_string(local ? local->hp : 0) + " / " + std::to_string(local ? local->maxHp : 120),
         localPanel.x + panelWidth - 70.0f, localPanel.y + 34.0f, 12.0f, kBone, 1.0f);
    const float staminaFraction = local ? static_cast<float>(local->stamina) / 100.0f : 0.0f;
    DrawRectangle(static_cast<int>(localPanel.x + 16.0f),
                  static_cast<int>(localPanel.y + 58.0f),
                  static_cast<int>(panelWidth - 32.0f), 5, {23, 29, 28, 255});
    DrawRectangle(static_cast<int>(localPanel.x + 16.0f),
                  static_cast<int>(localPanel.y + 58.0f),
                  static_cast<int>((panelWidth - 32.0f) * staminaFraction), 5, kAccent);
    text("VIGOR", localPanel.x + 16.0f, localPanel.y + 68.0f, 10.0f,
         Color{118, 128, 121, 255}, 1.5f);

    if (ally) {
        const Rectangle allyPanel{width - 290.0f, height - 116.0f, 266.0f, 90.0f};
        panel(allyPanel, {9, 13, 15, 220}, {63, 51, 34, 255});
        text("ALLY", allyPanel.x + 16.0f, allyPanel.y + 12.0f, 13.0f,
             Color{146, 133, 111, 255}, 2.0f);
        const float allyFraction =
            clampf(static_cast<float>(ally->hp) / static_cast<float>(ally->maxHp), 0.0f, 1.0f);
        DrawRectangle(static_cast<int>(allyPanel.x + 16.0f), static_cast<int>(allyPanel.y + 40.0f),
                      static_cast<int>(allyPanel.width - 32.0f), 11, {30, 24, 20, 255});
        DrawRectangle(static_cast<int>(allyPanel.x + 16.0f), static_cast<int>(allyPanel.y + 40.0f),
                      static_cast<int>((allyPanel.width - 32.0f) * allyFraction), 11, kAlly);
        text(std::to_string(ally->hp) + " / " + std::to_string(ally->maxHp),
             allyPanel.x + 16.0f, allyPanel.y + 58.0f, 12.0f, kBone, 1.0f);
        if ((ally->flags & proto::PlayerDowned) != 0) {
            text("DOWNED - HOLD E TO REVIVE", allyPanel.x + 16.0f, allyPanel.y + 72.0f, 10.0f,
                 kBlood, 1.0f);
        }
    } else {
        const Rectangle allyPanel{width - 290.0f, height - 116.0f, 266.0f, 90.0f};
        panel(allyPanel, {9, 13, 15, 170}, {42, 44, 40, 255});
        text("WAITING FOR ALLY", allyPanel.x + 16.0f, allyPanel.y + 16.0f, 13.0f,
             Color{95, 101, 96, 255}, 2.0f);
        text("share your address", allyPanel.x + 16.0f, allyPanel.y + 42.0f, 11.0f,
             Color{70, 76, 72, 255}, 1.0f);
    }

    drawMinimap(world, localId);

    const float ping = world.rttMs;
    text((ping > 0.0f ? std::to_string(static_cast<int>(ping)) + " MS" : "-- MS") + "   " +
             std::to_string(static_cast<int>(fps)) + " FPS",
         width - 174.0f, 192.0f, 11.0f, Color{107, 116, 110, 255}, 1.0f);
    text(hostLabel, width - 174.0f, 208.0f, 10.0f, Color{72, 79, 75, 255}, 0.5f);

    DrawCircle(static_cast<int>(width * 0.5f), static_cast<int>(height * 0.5f), 2.0f,
               alpha(kBone, 180));
    DrawCircleLines(static_cast<int>(width * 0.5f), static_cast<int>(height * 0.5f), 7.0f,
                    alpha(kBone, 35));

    textCentered("WASD MOVE   //   MOUSE LOOK   //   LMB STRIKE   //   SPACE DODGE   //   E REVIVE",
                 width * 0.5f, height - 27.0f, 11.0f, Color{104, 112, 106, 255}, 2.0f);

    if (world.toastTimer > 0.0f && !world.toast.empty()) {
        const float a = std::min(1.0f, world.toastTimer);
        const float toastWidth = textWidth(world.toast, 18.0f, 3.0f) + 46.0f;
        const Rectangle toastRect{width * 0.5f - toastWidth * 0.5f, 104.0f, toastWidth, 40.0f};
        panel(toastRect, alpha({9, 14, 15, 255}, static_cast<unsigned char>(210 * a)),
              alpha(kAccent, static_cast<unsigned char>(130 * a)));
        textCentered(world.toast, width * 0.5f, 115.0f, 18.0f,
                     alpha(kBone, static_cast<unsigned char>(255 * a)), 3.0f);
    }

    if (local && (local->flags & proto::PlayerDowned) != 0) {
        DrawRectangle(0, 0, static_cast<int>(width), static_cast<int>(height), {26, 0, 0, 105});
        textCentered("DOWNED", width * 0.5f, height * 0.5f - 42.0f, 54.0f, kBlood, 6.0f);
        textCentered("YOUR ALLY CAN REVIVE YOU - HOLD E NEAR YOUR BODY", width * 0.5f,
                     height * 0.5f + 18.0f, 14.0f, kBone, 2.0f);
    }

    if (paused) {
        DrawRectangle(0, 0, static_cast<int>(width), static_cast<int>(height), {4, 6, 7, 190});
        textCentered("PAUSED", width * 0.5f, height * 0.5f - 54.0f, 52.0f, kBone, 6.0f);
        textCentered("ESC  RESUME", width * 0.5f, height * 0.5f + 10.0f, 16.0f, kAccent, 3.0f);
        textCentered("Q  ABANDON THE RUN", width * 0.5f, height * 0.5f + 40.0f, 14.0f,
                     Color{147, 137, 120, 255}, 2.0f);
    }
}

void Renderer::drawMinimap(const ClientWorld& world, int localId) {
    if (!world.hasDungeon) return;
    const float size = 134.0f;
    const Rectangle rect{static_cast<float>(GetScreenWidth()) - size - 24.0f, 24.0f, size,
                         size + 26.0f};
    panel(rect, {8, 12, 14, 220}, {47, 58, 56, 255});
    const float cell = 2.7f;
    const float originX = rect.x + 10.0f;
    const float originY = rect.y + 10.0f;
    for (int y = 0; y < world.dungeon.height; ++y) {
        for (int x = 0; x < world.dungeon.width; ++x) {
            if (!world.dungeon.isWalkable(x, y)) continue;
            const Color color = world.dungeon.cellAt(x, y) == Cell::Exit
                                    ? alpha(world.snapshot.cleared ? kAccent : kBlood, 220)
                                    : Color{48, 57, 56, 190};
            DrawRectangle(static_cast<int>(originX + x * cell),
                          static_cast<int>(originY + y * cell), 2, 2, color);
        }
    }
    for (const proto::MonsterSnapshot& monster : world.snapshot.monsters) {
        DrawRectangle(static_cast<int>(originX + monster.x * cell) - 1,
                      static_cast<int>(originY + monster.z * cell) - 1, 3, 3,
                      alpha(kBlood, 210));
    }
    for (const proto::PlayerSnapshot& player : world.snapshot.players) {
        const Vec2 position = static_cast<int>(player.id) == localId
                                  ? world.localPosition(localId)
                                  : Vec2{player.x, player.z};
        const Color color = static_cast<int>(player.id) == localId ? kAccent : kAlly;
        DrawRectangle(static_cast<int>(originX + position.x * cell) - 2,
                      static_cast<int>(originY + position.y * cell) - 2, 4, 4, color);
        if (static_cast<int>(player.id) == localId) {
            DrawRectangleLines(static_cast<int>(originX + position.x * cell) - 3,
                               static_cast<int>(originY + position.y * cell) - 3, 6, 6,
                               alpha(kBone, 170));
        }
    }
    text("MAP", rect.x + 10.0f, rect.y + size + 4.0f, 10.0f, Color{116, 125, 118, 255}, 2.0f);
    text(world.snapshot.cleared ? "GATE OPEN" : "SEALED", rect.x + 54.0f, rect.y + size + 4.0f,
         10.0f, world.snapshot.cleared ? kAccent : Color{121, 92, 82, 255}, 1.5f);
}

}  // namespace gamza::client
