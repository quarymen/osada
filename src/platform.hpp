#pragma once

enum class Screen { Menu, Battle, Defeat, Victory };

// Coordinates in the same normalized, bottom-left space as the OpenGL HUD.
inline int menuButton(float x,float y) {
    if (x<.36f || x>.64f) return 0;
    if (y>=.405f && y<=.49f) return 1;
    if (y>=.29f && y<=.375f) return 2;
    return 0;
}

// Per-frame input state produced by the platform layer.
struct Input {
    bool forward = false, back = false, left = false, right = false;
    bool run = false, jump = false, switchView = false;
    bool fire = false, pressed = false, reload = false;
    bool interact = false, scope = false;
    bool inventory = false, drop = false;
    bool crouch = false, leanLeft = false, leanRight = false, drive = false;
    int menuChoice=0, hover=0;
    int slot = 0;
    float mouseDX = 0, mouseDY = 0; // accumulated since last frame, consumed by the game

    void consumeMouse() {
        mouseDX = mouseDY = 0;
        switchView = pressed = reload = interact = inventory = drop = drive = false;
        slot = 0;
        menuChoice=0;
    }
};

struct PlatformOptions {
    bool fullscreen=false, menu=false;
    int width = 1280, height = 800;
    int frames = 0;                       // >0: auto-exit after this many frames
    bool autoCapture = false;             // capture the mouse without a click (for tests)
    bool lockInput = false;               // ignore ESC/pause clicks (selftest hermetic mode)
    const char* screenshotPath = nullptr; // write a screenshot on the last frame
};

// Runs the window/event loop. init/update/render are called on the game side.
int platformRun(const PlatformOptions& opts);
void gameInit(int w, int h);
void gameResize(int w, int h);
Screen gameFrame(float dt, Input& input, bool paused, Screen screen);
void gameShutdown();
enum class WeaponSound { Shot, Reload, Empty, Cannon, Rocket, Explosion, Dig, EnemyShot };
void playWeaponSound(WeaponSound sound);
void drawHudText(const char* text, float x, float y, float size, bool centered=false);
