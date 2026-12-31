// Sinusbox: SDL front end, input mapping, offline render and screenshot modes.
//
//   sinusbox [data-dir]                       run (default: ~/.local/share/sinusbox)
//   sinusbox --render out.wav SECONDS [TRACK] render the default song offline
//   sinusbox --screenshot out.bmp [PAGE] [VIEW]  draw one frame after 8 s of play
//                                             (PAGE 8 = song menu, 9 = name entry)
#include <SDL.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "engine.h"
#include "input.h"
#include "library.h"
#include "menu.h"
#include "ui.h"

namespace {

Engine engine;
UIState ui;
Library lib;
Menu menu;
MenuHost host;
SDL_AudioDeviceID audioDev = 0;
SDL_Renderer* gRen = nullptr;
bool held[B_COUNT] = {};
Uint32 downAt[B_COUNT] = {}, lastRep[B_COUNT] = {};
std::vector<int> shoulders;  // columns in press order
bool selectUsed = false;
bool yScatter = false;       // Y was held long or with the D-pad: it scatters, and releasing it does no impulse     // SELECT was used as a modifier, so releasing it does not mute
bool quit = false;
Uint32 lastAutosave = 0, lastPower = 0;

void audioCallback(void*, Uint8* stream, int bytes) {
    engine.process(reinterpret_cast<float*>(stream), bytes / int(sizeof(float) * 2));
}
void lockAudio() { if (audioDev) SDL_LockAudioDevice(audioDev); }
void unlockAudio() { if (audioDev) SDL_UnlockAudioDevice(audioDev); }
struct AudioLock {
    AudioLock() { lockAudio(); }
    ~AudioLock() { unlockAudio(); }
};

void persist() {
#ifdef __EMSCRIPTEN__
    EM_ASM(FS.syncfs(false, function(err) {}););
#endif
}

void toast(const std::string& msg) {
    ui.toast = msg;
    ui.toastUntil = SDL_GetTicks() + 1600;
}

void saveWork() {
    { AudioLock lk; engine.save(lib.workPath().c_str()); }
    persist();
}

// screen column of a shoulder button: L1 L2 on the left, then R2 R1 (as they sit on the device)
int colOf(Btn b) { return b == B_L1 ? 0 : b == B_L2 ? 1 : b == B_R2 ? 2 : 3; }
bool isShoulder(Btn b) { return b == B_L1 || b == B_L2 || b == B_R1 || b == B_R2; }
bool isDir(Btn b) { return b <= B_RIGHT; }

// Returns true if the action may auto-repeat while the direction is held.
bool direction(Btn b, bool repeat, float accel) {
    if (menu.open) {
        menu.button(host, b);
        return true;
    }
    bool vertical = b == B_UP || b == B_DOWN;
    int sign = (b == B_UP || b == B_RIGHT) ? 1 : -1;
    AudioLock lk;
    if (!shoulders.empty()) {
        int col = shoulders.back();
        int idx = col * 2 + (vertical ? 0 : 1);
        int lockStep = -1;
        if (lockIndex(ui.page, idx) >= 0) {
            if (ui.stepMode) lockStep = ui.stepCursor;
            else if (held[B_B]) lockStep = engine.t[ui.track].cur;
        }
        engine.edit(ui.editScene, ui.track, ui.page, idx, sign, accel, lockStep);
        ui.dirty = true;
        return true;
    }
    if (held[B_SELECT]) {
        selectUsed = true;
        if (vertical) {
            engine.bpm = std::max(40.f, std::min(240.f, engine.bpm + float(sign)));
            ui.dirty = true;
            return true;
        }
        if (repeat) return false;
        ui.editScene ^= 1;  // look at (and edit) the other scene; the live one keeps playing
        toast(std::string("EDIT SCENE ") + (ui.editScene ? "B" : "A") +
              (ui.editScene == engine.live ? " (PLAYING)" : "  SELECT+A: LAUNCH"));
        return false;
    }
    if (held[B_Y] && !held[B_SELECT]) {  // scatter: the D-pad picks the kind
        engine.scatterType = b == B_UP ? 0 : b == B_RIGHT ? 1 : b == B_DOWN ? 2 : 3;
        engine.scatter = true;
        yScatter = true;
        return false;
    }
    if (held[B_X]) {
        engine.glitchDiv = b == B_UP ? 1.f : b == B_RIGHT ? 0.5f : b == B_LEFT ? 2.f : 4.f;
        return false;
    }
    if (ui.stepMode) {  // <> moves along the steps, ^v changes the page
        if (!vertical) {
            int len = seqLen(engine.scene[ui.editScene].tp[ui.track]);
            ui.stepCursor = (ui.stepCursor + sign + len) % len;
            return true;
        }
        if (repeat) return false;
        ui.page = (ui.page - sign + PG_COUNT) % PG_COUNT;
        return false;
    }
    if (repeat) return false;
    if (vertical) ui.track = (ui.track - sign + NTRACKS) % NTRACKS;
    else ui.page = (ui.page + sign + PG_COUNT) % PG_COUNT;
    return false;
}

void quickSave() {
    if (lib.song.empty()) {
        menu.show(host);
        toast("NO SONG OPEN: CHOOSE A PROJECT AND + NEW SONG");
        return;
    }
    bool ok;
    { AudioLock lk; ok = engine.save(lib.songPath(lib.project, lib.song).c_str()); }
    persist();
    if (ok) ui.dirty = false;
    toast(ok ? "SAVED " + lib.song : "SAVE FAILED");
}

void press(Btn b) {
    if (held[b]) return;
    held[b] = true;
    downAt[b] = lastRep[b] = SDL_GetTicks();
    if (b != B_SELECT && held[B_SELECT]) selectUsed = true;
    if (isShoulder(b)) {
        if (held[B_SELECT] && b == B_L1 && !menu.open) {  // copy the playing scene into the one being edited
            if (ui.editScene != engine.live) {
                AudioLock lk;
                engine.copyScene(engine.live, ui.editScene);
                toast(std::string("COPIED SCENE ") + (engine.live ? "B" : "A") + " TO " + (ui.editScene ? "B" : "A"));
                ui.dirty = true;
            } else {
                toast("SWITCH TO THE OTHER SCENE FIRST (SELECT+<>)");
            }
            return;
        }
        shoulders.push_back(colOf(b));
        return;
    }
    if (isDir(b)) {
        direction(b, false, 1.f);
        return;
    }
    if (menu.open) {
        menu.button(host, b);
        return;
    }
    switch (b) {
        case B_SELECT: selectUsed = false; break;
        case B_MENU: ui.stepMode = false; menu.show(host); break;
        case B_A:
            if (held[B_SELECT] && (ui.editScene != engine.live || engine.queued >= 0)) {
                AudioLock lk;
                engine.launch(ui.editScene);
                toast(engine.queued >= 0 ? std::string("SCENE ") + (ui.editScene ? "B" : "A") + " AT NEXT BAR"
                                         : std::string("SCENE ") + (ui.editScene ? "B" : "A"));
                ui.dirty = true;
            } else if (held[B_SELECT]) {
                AudioLock lk;
                TrackParams* tp = engine.scene[ui.editScene].tp;
                bool soloed = true;
                for (int i = 0; i < NTRACKS; i++) soloed &= (i == ui.track) != tp[i].mute;
                for (int i = 0; i < NTRACKS; i++) tp[i].mute = soloed ? false : i != ui.track;
                toast(soloed ? "SOLO OFF" : "SOLO TRACK " + std::to_string(ui.track + 1));
                ui.dirty = true;
            } else {  // step edit for the selected track
                ui.stepMode = !ui.stepMode;
                if (ui.stepMode) {
                    int len = seqLen(engine.scene[ui.editScene].tp[ui.track]);
                    ui.stepCursor = ui.editScene == engine.live && engine.playing ? engine.t[ui.track].cur % len : 0;
                    if (ui.page != PG_ENGINE && ui.page != PG_ENV && ui.page != PG_FX) ui.page = PG_ENGINE;
                }
            }
            break;
        case B_B:
            if (ui.stepMode && !held[B_SELECT]) {
                AudioLock lk;
                for (float& l : engine.scene[ui.editScene].tp[ui.track].lock[ui.stepCursor]) l = NO_LOCK;
                toast("STEP " + std::to_string(ui.stepCursor + 1) + " CLEARED");
                ui.dirty = true;
            } else if (held[B_SELECT]) {
                AudioLock lk;
                engine.scene[ui.editScene].tp[ui.track].clearLocks();
                toast("LOCKS CLEARED");
                ui.dirty = true;
            }
            break;
        case B_X:
            if (!held[B_SELECT]) {
                AudioLock lk;
                engine.glitch = true;
            }
            break;
        case B_Y:
            yScatter = false;
            if (held[B_SELECT]) {  // rewild right away; a plain Y decides on release (tap: impulse, hold: scatter)
                AudioLock lk;
                engine.impulse(ui.editScene, ui.track, true);
                toast("REWILD");
                ui.dirty = true;
                yScatter = true;  // so the release does nothing more
            }
            break;
        case B_START:
            if (held[B_SELECT]) quickSave();
            else { AudioLock lk; engine.setPlaying(!engine.playing); }
            break;
        default: break;
    }
}

void release(Btn b) {
    if (!held[b]) return;
    held[b] = false;
    if (isShoulder(b)) {
        int c = colOf(b);
        for (size_t i = 0; i < shoulders.size(); i++)
            if (shoulders[i] == c) { shoulders.erase(shoulders.begin() + long(i)); break; }
    }
    if (b == B_X) { AudioLock lk; engine.glitch = false; }
    if (b == B_Y && !menu.open) {
        AudioLock lk;
        if (engine.scatter) engine.scatter = false;
        else if (!yScatter) {
            engine.impulse(ui.editScene, ui.track, false);
            toast("IMPULSE");
            ui.dirty = true;
        }
        yScatter = false;
    }
    if (b == B_SELECT && !selectUsed && !menu.open) {  // a plain tap on SELECT mutes
        AudioLock lk;
        bool& m = engine.scene[ui.editScene].tp[ui.track].mute;
        m = !m;
        ui.dirty = true;
    }
}

void repeats() {
    Uint32 now = SDL_GetTicks();
    for (int b = B_UP; b <= B_RIGHT; b++) {
        if (!held[b]) continue;
        Uint32 age = now - downAt[b];
        if (age < 260) continue;
        Uint32 every = menu.open ? 90 : (age > 1200 ? 25 : 50);
        if (now - lastRep[b] >= every) {
            lastRep[b] = now;
            direction(Btn(b), true, age > 1200 ? 3.f : 1.f);
        }
    }
}

void pollPower() {
    int secs, pct;
    SDL_PowerState st = SDL_GetPowerInfo(&secs, &pct);
    ui.hasBattery = (st == SDL_POWERSTATE_ON_BATTERY || st == SDL_POWERSTATE_CHARGING || st == SDL_POWERSTATE_CHARGED) && pct >= 0;
    ui.charging = st == SDL_POWERSTATE_CHARGING;
    ui.batteryPct = ui.hasBattery ? pct : 100;
}

int keyToBtn(SDL_Keycode k) {
    switch (k) {
        case SDLK_UP: return B_UP;
        case SDLK_DOWN: return B_DOWN;
        case SDLK_LEFT: return B_LEFT;
        case SDLK_RIGHT: return B_RIGHT;
        case SDLK_x: return B_A;
        case SDLK_z: return B_B;
        case SDLK_s: return B_X;
        case SDLK_a: return B_Y;
        case SDLK_q: return B_L1;
        case SDLK_w: return B_L2;
        case SDLK_e: return B_R2;  // Q W E R follow the screen columns: L1 L2 R2 R1
        case SDLK_r: return B_R1;
        case SDLK_RETURN: case SDLK_SPACE: return B_START;
        case SDLK_BACKSPACE: case SDLK_RSHIFT: return B_SELECT;
        case SDLK_ESCAPE: case SDLK_TAB: return B_MENU;
    }
    return -1;
}

// SDL maps buttons by position. Anbernic uses the Nintendo layout,
// so the east button is labelled A and the south button B.
int padToBtn(int b) {
    switch (b) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return B_UP;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return B_DOWN;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return B_LEFT;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return B_RIGHT;
        case SDL_CONTROLLER_BUTTON_B: return B_A;
        case SDL_CONTROLLER_BUTTON_A: return B_B;
        case SDL_CONTROLLER_BUTTON_Y: return B_X;
        case SDL_CONTROLLER_BUTTON_X: return B_Y;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return B_L1;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return B_R1;
        case SDL_CONTROLLER_BUTTON_START: return B_START;
        case SDL_CONTROLLER_BUTTON_BACK: return B_SELECT;
        case SDL_CONTROLLER_BUTTON_GUIDE: return B_MENU;
    }
    return -1;
}

void handle(const SDL_Event& ev) {
    static bool trig[2] = {};
    switch (ev.type) {
        case SDL_QUIT: quit = true; break;
        case SDL_KEYDOWN:
            if (!ev.key.repeat) { int b = keyToBtn(ev.key.keysym.sym); if (b >= 0) press(Btn(b)); }
            break;
        case SDL_KEYUP: { int b = keyToBtn(ev.key.keysym.sym); if (b >= 0) release(Btn(b)); break; }
        case SDL_CONTROLLERDEVICEADDED:
            if (SDL_IsGameController(ev.cdevice.which)) {
                SDL_GameController* gc = SDL_GameControllerOpen(ev.cdevice.which);
                if (gc) printf("controller: %s\n", SDL_GameControllerName(gc));
            }
            break;
        case SDL_CONTROLLERBUTTONDOWN: { int b = padToBtn(ev.cbutton.button); if (b >= 0) press(Btn(b)); break; }
        case SDL_CONTROLLERBUTTONUP: { int b = padToBtn(ev.cbutton.button); if (b >= 0) release(Btn(b)); break; }
        case SDL_CONTROLLERAXISMOTION: {
            int which = ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? 0 : ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT ? 1 : -1;
            if (which < 0) break;
            bool on = ev.caxis.value > 16000;
            if (on != trig[which]) {
                trig[which] = on;
                Btn b = which == 0 ? B_L2 : B_R2;
                on ? press(b) : release(b);
            }
            break;
        }
        case SDL_JOYBUTTONDOWN:  // only logged, helps mapping unknown pads
            if (!SDL_IsGameController(ev.jbutton.which)) printf("raw joystick button %d\n", ev.jbutton.button);
            break;
    }
}

void syncUi() {
    if (held[B_Y] && !held[B_SELECT] && !menu.open && !engine.scatter && !yScatter &&
        SDL_GetTicks() - downAt[B_Y] > 250) {  // held long enough: scatter with the last kind
        AudioLock lk;
        engine.scatter = true;
        yScatter = true;
    }
    ui.scatterHeld = engine.scatter;
    ui.activeCol = shoulders.empty() ? -1 : shoulders.back();
    ui.lockHeld = held[B_B] && !held[B_SELECT];
    ui.selectHeld = held[B_SELECT] && selectUsed;
}

// Sharp scaling for any screen: the UI is drawn at 640x480 into `canvas`. On a screen that is
// a whole multiple of that it is shown with hard pixels. Otherwise it is first blown up by the
// next whole factor (hard pixels) and then smoothly brought to the screen size, which keeps
// the pixel font even on e.g. 1024x768 or 720x720. The picture keeps its 4:3 shape.
struct Presenter {
    SDL_Texture *canvas = nullptr, *big = nullptr;
    int bigK = 0, outW = 0, outH = 0;
    bool ok = false;
    const char* snap = nullptr;  // when set, the next finished frame is saved there as BMP
    void init(SDL_Renderer* r) {
        SDL_RendererInfo info;
        if (SDL_GetRendererInfo(r, &info) != 0 || !(info.flags & SDL_RENDERER_TARGETTEXTURE)) return;
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
        canvas = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, SCREEN_W, SCREEN_H);
        ok = canvas != nullptr;
    }
    void begin(SDL_Renderer* r) {
        if (ok) SDL_SetRenderTarget(r, canvas);
    }
    void end(SDL_Renderer* r) {
        if (!ok) { SDL_RenderPresent(r); return; }
        SDL_SetRenderTarget(r, nullptr);
        int w, h;
        SDL_GetRendererOutputSize(r, &w, &h);
        float sc = std::min(float(w) / SCREEN_W, float(h) / SCREEN_H);
        SDL_Rect dst{0, 0, int(SCREEN_W * sc + 0.5f), int(SCREEN_H * sc + 0.5f)};
        dst.x = (w - dst.w) / 2;
        dst.y = (h - dst.h) / 2;
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        SDL_RenderClear(r);
        int k = int(std::ceil(sc - 0.001f));
        if (k <= 1 || std::fabs(sc - float(k)) < 0.001f) {
            SDL_RenderCopy(r, canvas, nullptr, &dst);  // whole factor (or smaller than 1): hard pixels
        } else {
            if (k != bigK) {
                if (big) SDL_DestroyTexture(big);
                SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
                big = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, SCREEN_W * k, SCREEN_H * k);
                SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
                bigK = k;
            }
            if (big) {
                SDL_SetRenderTarget(r, big);
                SDL_RenderCopy(r, canvas, nullptr, nullptr);
                SDL_SetRenderTarget(r, nullptr);
                SDL_RenderCopy(r, big, nullptr, &dst);
            } else {
                SDL_RenderCopy(r, canvas, nullptr, &dst);
            }
        }
        if (snap) {
            SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
            SDL_RenderReadPixels(r, nullptr, SDL_PIXELFORMAT_ARGB8888, sf->pixels, sf->pitch);
            SDL_SaveBMP(sf, snap);
            SDL_FreeSurface(sf);
            snap = nullptr;
        }
        SDL_RenderPresent(r);
    }
} presenter;

void frame() {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) handle(ev);
    repeats();
    syncUi();
    Uint32 now = SDL_GetTicks();
    if (now - lastPower > 5000) { lastPower = now; pollPower(); }
#ifdef __EMSCRIPTEN__
    const Uint32 autosaveEvery = 10000;
#else
    const Uint32 autosaveEvery = 30000;
#endif
    if (now - lastAutosave > autosaveEvery) { lastAutosave = now; saveWork(); }
    presenter.begin(gRen);
    uiDraw(gRen, engine, ui, menu, lib);
    presenter.end(gRen);
}

int renderWav(const char* path, double seconds) {
    engine.setPlaying(true);
    int frames = int(seconds * SR);
    std::vector<float> buf(size_t(frames) * 2);
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < frames; i += 512) engine.process(buf.data() + size_t(i) * 2, std::min(512, frames - i));
    double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::vector<int16_t> pcm(buf.size());
    double sum = 0;
    float peak = 0;
    int bad = 0;
    for (size_t i = 0; i < buf.size(); i++) {
        float x = buf[i];
        if (!std::isfinite(x)) { bad++; x = 0; }
        peak = std::max(peak, std::fabs(x));
        sum += double(x) * x;
        pcm[i] = int16_t(std::lround(std::max(-1.f, std::min(1.f, x)) * 32767.f));
    }
    FILE* f = fopen(path, "wb");
    if (!f) return 1;
    auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    uint32_t dataBytes = uint32_t(pcm.size() * 2);
    fwrite("RIFF", 1, 4, f); u32(36 + dataBytes); fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32(48000); u32(48000 * 4); u16(4); u16(16);
    fwrite("data", 1, 4, f); u32(dataBytes);
    fwrite(pcm.data(), 2, pcm.size(), f);
    fclose(f);
    printf("rendered %.1fs in %.3fs (%.1fx realtime) peak %.3f rms %.3f nonfinite %d\n", seconds, took,
           seconds / took, double(peak), std::sqrt(sum / double(buf.size())), bad);
    return 0;
}

int screenshot(int argc, char** argv) {
    SDL_Init(SDL_INIT_VIDEO);
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, SCREEN_W, SCREEN_H, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer* r = SDL_CreateSoftwareRenderer(s);
    uiInit(r);
    engine.setPlaying(true);
    std::vector<float> buf(1024);
    if (argc >= 6 && (atoi(argv[5]) & 1)) engine.launch(1);
    for (int i = 0; i < int(8 * SR / 512); i++) engine.process(buf.data(), 512);
    ui.track = 2;
    int page = argc >= 4 ? atoi(argv[3]) : PG_ENGINE;
    if (argc >= 6) ui.editScene = atoi(argv[5]) & 1;
    if (argc >= 5 && atoi(argv[4]) == 1) {  // step edit demo on the acid track, with two locked steps
        ui.track = 7;
        ui.stepMode = true;
        ui.stepCursor = 5;
        engine.scene[ui.editScene].tp[7].lock[5][S_CUTOFF] = 0.6f;
        engine.scene[ui.editScene].tp[7].lock[10][S_RESO] = 0.9f;
    }
    ui.activeCol = 0;
    ui.hasBattery = true;
    ui.batteryPct = 72;
    Library demo;
    demo.project = "DUB TECHNO";
    demo.song = "NACHTFAHRT";
    if (page >= 8) {
        menu.open = true;
        menu.level = 0;
        menu.items = {"AMBIENT", "DUB TECHNO", "GLITCH SKETCHES", "+ NEW PROJECT", "QUIT SINUSBOX"};
        menu.entries = 3;
        menu.cursor = 1;
        if (page == 9) {
            menu.mode = Menu::NAME;
            menu.nameAct = Menu::NEW_SONG;
            menu.project = "DUB TECHNO";
            menu.name = "NACHT";
            menu.grid = 21;
        }
    } else {
        ui.page = page;
    }
    uiDraw(r, engine, ui, menu, demo);
    SDL_RenderPresent(r);
    SDL_SaveBMP(s, argv[2]);
    SDL_Quit();
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    engine.init();
    engine.defaults();

    if (argc >= 4 && !strcmp(argv[1], "--render")) {
        if (argc >= 5)  // optional: solo one track (1-based) for testing
            for (auto& sc : engine.scene)
                for (int i = 0; i < NTRACKS; i++) sc.tp[i].mute = i != atoi(argv[4]) - 1;
        return renderWav(argv[2], atof(argv[3]));
    }
    if (argc >= 3 && !strcmp(argv[1], "--screenshot")) return screenshot(argc, argv);

    lib.init(argc >= 2 ? argv[1] : defaultDataDir());
    if (engine.load(lib.workPath().c_str())) printf("restored %s\n", lib.workPath().c_str());

    host.engine = &engine;
    host.lib = &lib;
    host.lock = lockAudio;
    host.unlock = unlockAudio;
    host.toast = toast;
    host.changed = [] { ui.dirty = false; };
    host.persist = persist;
    host.quit = [] { quit = true; };
#ifdef __EMSCRIPTEN__
    host.canQuit = false;
#endif

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_DisplayMode dm;
    bool fullscreen = getenv("SINUSBOX_FULLSCREEN") ||
                      (SDL_GetCurrentDisplayMode(0, &dm) == 0 && dm.w <= 800 && dm.h <= 600);
    int scale = fullscreen ? 1 : 2;
    int winW = SCREEN_W * scale, winH = SCREEN_H * scale;
    if (const char* sz = getenv("SINUSBOX_SIZE")) sscanf(sz, "%dx%d", &winW, &winH);  // test aid, e.g. 1024x768
    SDL_Window* win = SDL_CreateWindow("Sinusbox", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, winW, winH,
                                       fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_RESIZABLE);
    gRen = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!gRen) gRen = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!getenv("SINUSBOX_PLAIN")) presenter.init(gRen);  // SINUSBOX_PLAIN: draw straight to the screen
    if (!presenter.ok) SDL_RenderSetLogicalSize(gRen, SCREEN_W, SCREEN_H);
    SDL_ShowCursor(fullscreen ? SDL_DISABLE : SDL_ENABLE);
    uiInit(gRen);
    pollPower();

    SDL_AudioSpec want{}, have{};
    want.freq = 48000;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
#ifdef __EMSCRIPTEN__
    want.samples = 2048;  // browsers need a bigger buffer to stay glitch-free
#else
    want.samples = 512;
#endif
    want.callback = audioCallback;
    audioDev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (!audioDev) fprintf(stderr, "audio: %s\n", SDL_GetError());
    else SDL_PauseAudioDevice(audioDev, 0);
    if (const char* f = getenv("SINUSBOX_SNAP")) {  // test aid: draw a few frames, save the screen as BMP, quit
        for (int i = 0; i < 30; i++) frame();
        presenter.snap = f;
        frame();
        return 0;
    }
    lastAutosave = SDL_GetTicks();

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop(frame, 0, 1);
#else
    while (!quit) {
        frame();
        if (!(SDL_GetWindowFlags(win) & SDL_WINDOW_SHOWN)) SDL_Delay(16);
    }
    saveWork();
    if (audioDev) SDL_CloseAudioDevice(audioDev);
    SDL_Quit();
#endif
    return 0;
}
