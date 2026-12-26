#import <Cocoa/Cocoa.h>
#import <OpenGL/gl.h>
#include <cmath>
#include <map>
#include <mach/mach_time.h>
#include "platform.hpp"
#include "texture.hpp"

namespace {

Input g_input;
bool g_running = true;
bool g_captured = false;
bool g_paused = true;
Screen g_screen=Screen::Battle;
bool g_lockInput = false;
int g_framesLeft = 0;
bool g_takeShot = false;
std::string g_shotPath;
int g_shotW = 0, g_shotH = 0;

constexpr int kKeyW = 13, kKeyA = 0, kKeyS = 1, kKeyD = 2;
constexpr int kKeySpace = 49, kKeyEsc = 53, kKeyV = 9;

NSWindow* g_window = nil;

// Бесконечный обзор: физически возвращаем скрытый курсор в центр окна
// каждый кадр, а накопленные дельты событий мыши превращаем в yaw/pitch.
void warpToCenter() {
    if (!g_window) return;
    NSRect f = [g_window frame];
    CGPoint c = CGPointMake(f.origin.x + f.size.width / 2,
                            f.origin.y + f.size.height / 2);
    CGWarpMouseCursorPosition(c);
}

void setCapture(bool on) {
    if (on == g_captured) return;
    g_captured = on;
    if (on) {
        CGDisplayHideCursor(kCGDirectMainDisplay);
        warpToCenter();
    } else {
        CGDisplayShowCursor(kCGDirectMainDisplay);
    }
}

void setPaused(bool on, NSWindow* window) {
    if (on) g_input = {};
    g_paused = on;
    setCapture(!on);
    [window setTitle:on ? @"ZoneEngine — ПАУЗА (клик — играть, ESC — выход)"
                       : @"ZoneEngine"];
}

void writeScreenshot(NSOpenGLView* view) {
    std::vector<unsigned char> rgb((size_t)g_shotW * g_shotH * 3);
    glReadPixels(0, 0, g_shotW, g_shotH, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    std::vector<unsigned char> rgba((size_t)g_shotW * g_shotH * 4);
    for (int y = 0; y < g_shotH; y++) // GL даёт строки снизу вверх
        for (int x = 0; x < g_shotW; x++) {
            size_t s = ((size_t)(g_shotH - 1 - y) * g_shotW + x) * 3;
            size_t d = ((size_t)y * g_shotW + x) * 4;
            rgba[d] = rgb[s]; rgba[d + 1] = rgb[s + 1]; rgba[d + 2] = rgb[s + 2]; rgba[d + 3] = 255;
        }
    if (saveTGA(g_shotPath, g_shotW, g_shotH, rgba.data()))
        NSLog(@"screenshot saved: %s", g_shotPath.c_str());
    else
        NSLog(@"screenshot FAILED: %s", g_shotPath.c_str());
}

} // namespace

void playWeaponSound(WeaponSound sound) {
    static NSSound* shot[8] = {};
    static NSSound* reload = nil;
    static NSSound* empty = nil;
    static NSSound* dig = nil;
    static NSSound* cannon = nil;
    static NSSound* launch[8] = {};
    static NSSound* impact[16] = {};
    static unsigned launchIndex=0, impactIndex=0;
    static unsigned next = 0;
    NSSound** slot = &shot[next];
    NSString* file = @"assets/sounds/shot.wav";
    if (sound == WeaponSound::Dig) {
        slot = &dig;
        file = @"assets/sounds/dig.wav";
    } else if (sound == WeaponSound::Rocket) {
        slot = &launch[launchIndex++%8];
        file = @"assets/sounds/rocket.wav";
    } else if (sound == WeaponSound::Explosion) {
        slot = &impact[impactIndex++%16];
        file = @"assets/sounds/explosion.wav";
    } else if (sound == WeaponSound::Cannon) {
        slot = &cannon;
        file = @"assets/sounds/cannon.wav";
    } else if (sound == WeaponSound::Reload) {
        slot = &reload;
        file = @"assets/sounds/reload.wav";
    } else if (sound == WeaponSound::Empty) {
        slot = &empty;
        file = @"assets/sounds/click.wav";
    } else {
        next = (next+1)%8;
    }
    if (!*slot) *slot = [[NSSound alloc] initWithContentsOfFile:file byReference:NO];
    if ([*slot isPlaying]) [*slot stop];
    float volume=sound==WeaponSound::Explosion || sound==WeaponSound::Rocket ? 0.26f : 0.62f;
    if (sound==WeaponSound::EnemyShot) volume=.19f;
    [*slot setVolume:volume];
    [*slot play];
}

@interface GameView : NSOpenGLView
@end

@implementation GameView

- (BOOL)acceptsFirstResponder { return YES; }

- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    for (NSTrackingArea* ta in [self trackingAreas]) [self removeTrackingArea:ta];
    [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:[self bounds]
        options:NSTrackingMouseMoved | NSTrackingActiveInKeyWindow
        owner:self userInfo:nil]];
}

- (void)keyDown:(NSEvent*)ev {
    if (ev.isARepeat) return;
    if (ev.keyCode==103 && !g_lockInput) {
        [[self window] toggleFullScreen:nil];
        return;
    }
    if (g_screen!=Screen::Battle) {
        if (ev.keyCode==36 || ev.keyCode==76) g_input.menuChoice=1;
        if (ev.keyCode==kKeyEsc) g_input.menuChoice=2;
        return;
    }
    switch (ev.keyCode) {
        case kKeyW: g_input.forward = true; break;
        case kKeyS: g_input.back = true; break;
        case kKeyA: g_input.left = true; break;
        case kKeyD: g_input.right = true; break;
        case kKeySpace: g_input.jump = true; break;
        case kKeyV: g_input.switchView = true; break;
        case 15: g_input.reload = true; break; // R
        case 14: g_input.interact = true; break; // E
        case 12: g_input.leanLeft = true; break; // Q
        case 8: g_input.leanRight = true; break; // C
        case 3: g_input.drive = true; break; // F
        case 48: g_input.inventory = true; break; // Tab
        case 5: g_input.drop = true; break; // G
        case 18: case 19: case 20: case 21: g_input.slot = ev.keyCode - 17; break;
        case 23: g_input.slot = 5; break;
        case kKeyEsc:
            if (g_lockInput) break;
            if (g_paused) g_running = false;
            else setPaused(true, [self window]);
            break;
        default: break;
    }
}

- (void)keyUp:(NSEvent*)ev {
    switch (ev.keyCode) {
        case kKeyW: g_input.forward = false; break;
        case kKeyS: g_input.back = false; break;
        case kKeyA: g_input.left = false; break;
        case kKeyD: g_input.right = false; break;
        case kKeySpace: g_input.jump = false; break;
        case 12: g_input.leanLeft = false; break;
        case 8: g_input.leanRight = false; break;
        default: break;
    }
}

- (void)flagsChanged:(NSEvent*)ev {
    g_input.run = (ev.modifierFlags & NSEventModifierFlagShift) != 0;
    g_input.crouch = (ev.modifierFlags & NSEventModifierFlagControl) != 0;
}

- (void)mouseDown:(NSEvent*)ev {
    if (g_lockInput) return;
    if (g_screen!=Screen::Battle) {
        [self trackMouse:ev];
        g_input.menuChoice=g_input.hover;
        return;
    }
    if (g_paused) setPaused(false, [self window]);
    else g_input.fire = g_input.pressed = true;
}

- (void)mouseUp:(NSEvent*)ev { g_input.fire = false; }
- (void)rightMouseDown:(NSEvent*)ev {
    if (!g_paused && !g_lockInput) g_input.scope = true;
}
- (void)rightMouseUp:(NSEvent*)ev { g_input.scope = false; }
- (void)rightMouseDragged:(NSEvent*)ev { [self trackMouse:ev]; }

- (void)mouseMoved:(NSEvent*)ev { [self trackMouse:ev]; }
- (void)mouseDragged:(NSEvent*)ev { [self trackMouse:ev]; }

- (void)trackMouse:(NSEvent*)ev {
    if (g_screen!=Screen::Battle) {
        NSPoint p=[self convertPoint:ev.locationInWindow fromView:nil];
        NSSize size=self.bounds.size;
        g_input.hover=menuButton(p.x/size.width,p.y/size.height);
        return;
    }
    if (!g_captured || g_paused || g_lockInput) return;
    // Событие ровно в центре окна — артефакт нашей перецентровки курсора.
    NSPoint loc = [ev locationInWindow];
    NSSize bs = [self bounds].size;
    if (std::fabs(loc.x - bs.width / 2) < 2.0 && std::fabs(loc.y - bs.height / 2) < 2.0)
        return;
    g_input.mouseDX += (float)[ev deltaX];
    g_input.mouseDY += (float)[ev deltaY];
}

@end

void platformRun(const PlatformOptions& opts) {
    g_framesLeft = opts.frames;
    g_lockInput = opts.lockInput;
    if (opts.screenshotPath) {
        g_shotPath = opts.screenshotPath;
        g_takeShot = true; // размеры подставляем после создания окна (Retina)
    }

    [NSApplication sharedApplication];
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    [NSApp finishLaunching];

    NSRect rect = NSMakeRect(0, 0, opts.width, opts.height);
    NSWindow* window = [[NSWindow alloc] initWithContentRect:rect
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    [window setTitle:@"ZoneEngine"];
    [window setCollectionBehavior:NSWindowCollectionBehaviorFullScreenPrimary];
    [window center];
    [[NSNotificationCenter defaultCenter]
        addObserverForName:NSWindowWillCloseNotification object:window queue:nil
        usingBlock:^(NSNotification*) { g_running = false; }];
    [[NSNotificationCenter defaultCenter]
        addObserverForName:NSWindowDidResignKeyNotification object:window queue:nil
        usingBlock:^(NSNotification*) { if (!g_lockInput) setPaused(true, window); }];

    NSOpenGLPixelFormatAttribute attrs[] = {
        NSOpenGLPFADoubleBuffer, NSOpenGLPFADepthSize, 24,
        NSOpenGLPFAAccelerated, 0
    };
    NSOpenGLPixelFormat* pf = [[NSOpenGLPixelFormat alloc] initWithAttributes:attrs];
    if (!pf) { NSLog(@"no pixel format"); return; }
    GameView* view = [[GameView alloc] initWithFrame:rect pixelFormat:pf];
    [window setContentView:view];
    [window makeFirstResponder:view];
    [window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    [[view openGLContext] makeCurrentContext];
    [view setWantsBestResolutionOpenGLSurface:YES]; // Retina: рисуем в полном разрешении
    g_window = window;

    NSRect backing = [view convertRectToBacking:[view bounds]]; // размер в пикселях
    g_shotW = (int)backing.size.width;
    g_shotH = (int)backing.size.height;

    // Game-side setup runs after the GL context exists.
    extern void gameInit(int w, int h);
    extern void gameShutdown();
    gameInit(g_shotW, g_shotH);

    g_screen=opts.menu ? Screen::Menu : Screen::Battle;
    setPaused(!opts.autoCapture, window);
    if (opts.fullscreen) [window toggleFullScreen:nil];

    mach_timebase_info_data_t tb;
    mach_timebase_info(&tb);
    auto nowNs = [] { return (double)mach_absolute_time(); };
    double nsPerSec = 1e9 * (double)tb.denom / (double)tb.numer;
    double last = nowNs();
    double fpsAccum = 0;
    int fpsFrames = 0;

    while (g_running) {
        @autoreleasepool {
            NSEvent* ev;
            while ((ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                    untilDate:nil inMode:NSDefaultRunLoopMode dequeue:YES])) {
                if ([ev type] == NSEventTypeKeyDown && [[ev charactersIgnoringModifiers] isEqualToString:@"q"]
                    && (ev.modifierFlags & NSEventModifierFlagCommand)) {
                    g_running = false;
                    continue;
                }
                [NSApp sendEvent:ev];
            }

            double t = nowNs();
            float dt = (float)((t - last) / nsPerSec);
            last = t;
            if (dt > 0.05f) dt = 0.05f;

            if (g_captured && !g_paused) warpToCenter();

            NSRect size=[view convertRectToBacking:view.bounds];
            if (size.size.width!=g_shotW || size.size.height!=g_shotH) {
                g_shotW=(int)size.size.width;
                g_shotH=(int)size.size.height;
                [[view openGLContext] update];
            }
            extern void gameResize(int w,int h);
            extern Screen gameFrame(float dt, Input& input, bool paused, Screen screen);
            gameResize(g_shotW,g_shotH);
            if (g_screen!=Screen::Battle && g_input.menuChoice==2) break;
            Screen next=gameFrame(dt,g_input,g_paused,g_screen);
            if (next!=g_screen) {
                g_screen=next;
                g_input={};
                setPaused(g_screen!=Screen::Battle,window);
            }

            if (g_takeShot && g_framesLeft <= 1) {
                writeScreenshot(view);
                g_takeShot = false;
            }
            [[view openGLContext] flushBuffer];

            fpsAccum += dt; fpsFrames++;
            if (fpsAccum >= 0.5) {
                int fps = (int)(fpsFrames / fpsAccum);
                if (!g_paused) [window setTitle:[NSString stringWithFormat:@"ZoneEngine — %d FPS", fps]];
                fpsAccum = 0; fpsFrames = 0;
            }

            if (g_framesLeft > 0 && --g_framesLeft == 0) g_running = false;
        }
    }

    gameShutdown();
    setCapture(false);
    [window orderOut:nil];
}

// gameInit/gameFrame/gameShutdown are defined in main.cpp

// Cache the small set of HUD labels as transparent masks for the OpenGL overlay.
void drawHudText(const char* text, float x, float y, float size, bool centered) {
    struct Label { GLuint texture; float width, height; };
    static std::map<std::string,Label> labels;
    auto it=labels.find(text);
    if (it==labels.end()) {
        NSString* string=[NSString stringWithUTF8String:text];
        NSDictionary* style=@{NSFontAttributeName:[NSFont boldSystemFontOfSize:40],
                              NSForegroundColorAttributeName:[NSColor whiteColor]};
        NSSize bounds=[string sizeWithAttributes:style];
        int w=std::ceil(bounds.width)+4, h=std::ceil(bounds.height)+4;
        NSBitmapImageRep* bitmap=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr
            pixelsWide:w pixelsHigh:h bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES
            isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bitmapFormat:0
            bytesPerRow:w*4 bitsPerPixel:32];
        std::memset(bitmap.bitmapData,0,w*h*4);
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithBitmapImageRep:bitmap]];
        [string drawAtPoint:NSMakePoint(2,2) withAttributes:style];
        [NSGraphicsContext restoreGraphicsState];
        GLuint texture;
        glGenTextures(1,&texture);
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,bitmap.bitmapData);
        [bitmap release];
        it=labels.emplace(text,Label{texture,w/40.f,h/40.f}).first;
    }
    const Label& label=it->second;
    float width=label.width*size, height=label.height*size;
    if (centered) x-=width*.5f;
    y-=height*.5f;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,label.texture);
    glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    glBegin(GL_QUADS);
    glTexCoord2f(0,1); glVertex2f(x,y);
    glTexCoord2f(1,1); glVertex2f(x+width,y);
    glTexCoord2f(1,0); glVertex2f(x+width,y+height);
    glTexCoord2f(0,0); glVertex2f(x,y+height);
    glEnd();
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_TEXTURE_2D);
}
