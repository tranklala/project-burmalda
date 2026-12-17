#include <iostream>
#include <string>

#include "raylib.h"
#include "app.h"

int main() {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(1280, 720, "ASHEN DEPTHS - two-player co-op");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    gamza::client::App app;
    std::string error;
    if (!app.init(&error)) {
        std::cerr << "[ashen] cannot start: " << error << "\n";
        CloseWindow();
        return 1;
    }
    app.run();
    app.shutdown();
    CloseWindow();
    return 0;
}
