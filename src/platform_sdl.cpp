#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <SDL_opengl.h>
#include <SDL_ttf.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <map>
#include "platform.hpp"
#include "texture.hpp"

namespace {
namespace fs = std::filesystem;

struct Clip {
    Uint8* data = nullptr;
    Uint32 length = 0;
};

struct Voice {
    const Clip* clip = nullptr;
    Uint32 position = 0;
};

SDL_AudioDeviceID device = 0;
std::array<Clip, 8> clips;
std::array<Voice, 16> voices;

void mixSound(void*, Uint8* output, int length) {
    SDL_memset(output, 0, length);
    for (auto& voice : voices) {
        if (!voice.clip) continue;
        Uint32 count = std::min(Uint32(length), voice.clip->length - voice.position);
        SDL_MixAudioFormat(output, voice.clip->data + voice.position, AUDIO_S16LSB,
                           count, SDL_MIX_MAXVOLUME / 2);
        voice.position += count;
        if (voice.position == voice.clip->length) voice = {};
    }
}

void initSound() {
    SDL_AudioSpec format{};
    format.freq = 44100;
    format.format = AUDIO_S16LSB;
    format.channels = 1;
    format.samples = 1024;
    format.callback = mixSound;
    device = SDL_OpenAudioDevice(nullptr, 0, &format, nullptr, 0);
    if (!device) {
        SDL_Log("Audio unavailable: %s", SDL_GetError());
        return;
    }
    const char* files[] = {"shot", "reload", "click", "cannon", "rocket", "explosion", "dig", "shot"};
    for (size_t i = 0; i < clips.size(); ++i) {
        std::string path = std::string("assets/sounds/") + files[i] + ".wav";
        SDL_AudioSpec source{};
        auto& clip = clips[i];
        if (!SDL_LoadWAV(path.c_str(), &source, &clip.data, &clip.length)) {
            SDL_Log("Failed to load %s: %s", path.c_str(), SDL_GetError());
        } else if (source.freq != format.freq || source.channels != format.channels ||
                   source.format != format.format) {
            SDL_FreeWAV(clip.data);
            clip = {};
        }
    }
    SDL_PauseAudioDevice(device, 0);
}

void closeSound() {
    if (device) SDL_CloseAudioDevice(device);
    for (auto& clip : clips) SDL_FreeWAV(clip.data);
}

TTF_Font* font = nullptr;
struct Label {
    GLuint texture;
    int width, height;
};
std::map<std::string, Label> labels;

void clearLabels() {
    for (auto& entry : labels) glDeleteTextures(1, &entry.second.texture);
    labels.clear();
}

bool screenshot(const std::string& path, int w, int h) {
    const size_t stride = size_t(w) * 4;
    std::vector<unsigned char> data(stride * h);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    for (int y = 0; y < h / 2; ++y) {
        auto row = data.begin() + y * stride;
        std::swap_ranges(row, row + stride, data.begin() + (h - y - 1) * stride);
    }
    return saveTGA(path, w, h, data.data());
}

void key(Input& input, SDL_Scancode code, bool down) {
    switch (code) {
        case SDL_SCANCODE_W: input.forward = down; break;
        case SDL_SCANCODE_S: input.back = down; break;
        case SDL_SCANCODE_A: input.left = down; break;
        case SDL_SCANCODE_D: input.right = down; break;
        case SDL_SCANCODE_SPACE: input.jump = down; break;
        case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: input.run = down; break;
        case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL: input.crouch = down; break;
        case SDL_SCANCODE_Q: input.leanLeft = down; break;
        case SDL_SCANCODE_C: input.leanRight = down; break;
        case SDL_SCANCODE_V: if (down) input.switchView = true; break;
        case SDL_SCANCODE_R: if (down) input.reload = true; break;
        case SDL_SCANCODE_E: if (down) input.interact = true; break;
        case SDL_SCANCODE_F: if (down) input.drive = true; break;
        case SDL_SCANCODE_G: if (down) input.drop = true; break;
        case SDL_SCANCODE_TAB: if (down) input.inventory = true; break;
        case SDL_SCANCODE_1: case SDL_SCANCODE_2: case SDL_SCANCODE_3:
        case SDL_SCANCODE_4: case SDL_SCANCODE_5:
            if (down) input.slot = code - SDL_SCANCODE_1 + 1;
            break;
        default: break;
    }
}

struct Session {
    SDL_Window* window;
    Screen screen;
    bool paused;
    bool running = true;
    Input input{};

    void pause(bool value) {
        paused = value;
        input = {};
        SDL_SetRelativeMouseMode(value ? SDL_FALSE : SDL_TRUE);
    }

    int button(int x, int y) const {
        int w, h;
        SDL_GetWindowSize(window, &w, &h);
        return w > 0 && h > 0 ? menuButton(float(x) / w, 1.f - float(y) / h) : 0;
    }

    void event(const SDL_Event& ev, bool locked) {
        if (ev.type == SDL_QUIT) running = false;
        if (locked) return;
        if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
            pause(true);
        } else if (ev.type == SDL_KEYDOWN || ev.type == SDL_KEYUP) {
            if (ev.key.repeat) return;
            bool down = ev.type == SDL_KEYDOWN;
            auto code = ev.key.keysym.scancode;
            if (down && code == SDL_SCANCODE_F11) {
                bool full = SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN;
                SDL_SetWindowFullscreen(window, full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
            } else if (down && code == SDL_SCANCODE_ESCAPE) {
                if (paused) running = false;
                else pause(true);
            } else if (screen != Screen::Battle) {
                if (down && (code == SDL_SCANCODE_RETURN || code == SDL_SCANCODE_KP_ENTER))
                    input.menuChoice = 1;
            } else if (!paused) {
                key(input, code, down);
            }
        } else if (ev.type == SDL_MOUSEMOTION) {
            if (screen != Screen::Battle) input.hover = button(ev.motion.x, ev.motion.y);
            else if (!paused) {
                input.mouseDX += ev.motion.xrel;
                input.mouseDY += ev.motion.yrel;
            }
        } else if (ev.type == SDL_MOUSEBUTTONDOWN || ev.type == SDL_MOUSEBUTTONUP) {
            bool down = ev.type == SDL_MOUSEBUTTONDOWN;
            if (ev.button.button == SDL_BUTTON_LEFT) {
                if (screen != Screen::Battle) {
                    if (down) input.menuChoice = button(ev.button.x, ev.button.y);
                } else if (paused) {
                    if (down) pause(false);
                } else {
                    input.fire = down;
                    if (down) input.pressed = true;
                }
            } else if (ev.button.button == SDL_BUTTON_RIGHT && !paused) {
                input.scope = down;
            }
        }
    }
};

int error(const char* title) {
    SDL_Log("%s: %s", title, SDL_GetError());
    return 1;
}
} // namespace

void playWeaponSound(WeaponSound sound) {
    if (!device) return;
    const auto& clip = clips[size_t(sound)];
    if (!clip.data) return;
    SDL_LockAudioDevice(device);
    auto slot = std::find_if(voices.begin(), voices.end(), [](const Voice& v) { return !v.clip; });
    if (slot != voices.end()) *slot = {&clip, 0};
    SDL_UnlockAudioDevice(device);
}

void drawHudText(const char* text, float x, float y, float size, bool centered) {
    auto it = labels.find(text);
    if (it == labels.end()) {
        SDL_Surface* rendered = TTF_RenderUTF8_Blended(font, text, {255,255,255,255});
        if (!rendered) return;
        SDL_Surface* rgba = SDL_ConvertSurfaceFormat(rendered, SDL_PIXELFORMAT_RGBA32, 0);
        SDL_FreeSurface(rendered);
        if (!rgba) return;
        Label label{0, rgba->w, rgba->h};
        glGenTextures(1, &label.texture);
        glBindTexture(GL_TEXTURE_2D, label.texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, rgba->w, rgba->h, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, rgba->pixels);
        SDL_FreeSurface(rgba);
        if (labels.size() >= 512) clearLabels();
        it = labels.emplace(text, label).first;
    }
    const auto& label = it->second;
    float width = size * label.width / 40.f, height = size * label.height / 40.f;
    if (centered) x -= width * .5f;
    y -= height * .5f;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, label.texture);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBegin(GL_QUADS);
    glTexCoord2f(0,1); glVertex2f(x,y);
    glTexCoord2f(1,1); glVertex2f(x+width,y);
    glTexCoord2f(1,0); glVertex2f(x+width,y+height);
    glTexCoord2f(0,0); glVertex2f(x,y+height);
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

int platformRun(const PlatformOptions& opts) {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) return error("SDL video");
    std::string shot;
    if (opts.screenshotPath) shot = fs::absolute(fs::u8path(opts.screenshotPath)).u8string();
    // Keep project-relative level and plugin paths when launched from the
    // project root. Desktop shortcuts may start outside the game directory.
    if (char* base = SDL_GetBasePath()) {
        std::error_code ec;
        auto dir = fs::u8path(base);
        SDL_free(base);
        if (!fs::exists("assets", ec) && fs::exists(dir / "assets", ec))
            fs::current_path(dir, ec);
    }
    if (TTF_Init() != 0) return error("SDL_ttf");
    font = TTF_OpenFont("assets/fonts/DejaVuSans-Bold.ttf", 40);
    if (!font) return error("assets/fonts/DejaVuSans-Bold.ttf");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (opts.fullscreen) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    auto* window = SDL_CreateWindow("ZoneEngine", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                    opts.width, opts.height, flags);
    if (!window) return error("Window");
    auto context = SDL_GL_CreateContext(window);
    if (!context) return error("OpenGL 2.1");
    SDL_GL_SetSwapInterval(opts.frames ? 0 : 1);
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) initSound();
    int w, h;
    SDL_GL_GetDrawableSize(window, &w, &h);
    gameInit(w, h);
    Session state{window, opts.menu ? Screen::Menu : Screen::Battle, !opts.autoCapture};
    state.pause(!opts.autoCapture);
    auto previous = SDL_GetPerformanceCounter();
    const double frequency = double(SDL_GetPerformanceFrequency());
    int frames = opts.frames;
    int status = 0;
    while (state.running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) state.event(ev, opts.lockInput);
        if (!state.running || state.input.menuChoice == 2) break;
        auto now = SDL_GetPerformanceCounter();
        float dt = std::min(.05f, float((now - previous) / frequency));
        previous = now;
        SDL_GL_GetDrawableSize(window, &w, &h);
        if (w <= 0 || h <= 0 || (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)) {
            SDL_Delay(30);
            continue;
        }
        gameResize(w, h);
        auto next = gameFrame(dt, state.input, state.paused, state.screen);
        if (next != state.screen) {
            state.screen = next;
            state.pause(next != Screen::Battle);
        }
        if (!shot.empty() && frames <= 1) {
            if (!screenshot(shot, w, h)) status = 1;
            shot.clear();
        }
        SDL_GL_SwapWindow(window);
        if (frames > 0 && --frames == 0) break;
    }
    gameShutdown();
    closeSound();
    clearLabels();
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    TTF_CloseFont(font);
    TTF_Quit();
    SDL_Quit();
    return status;
}
