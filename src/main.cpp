// Groovebox: SDL front end, input mapping, offline render and screenshot modes.
//
//   groovebox [project-file]                 run (default file: groovebox.proj)
//   groovebox --render out.wav SECONDS       render the default project offline
//   groovebox --screenshot out.bmp           draw one frame to a BMP after 8 s of play
#include <SDL.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

#include "engine.h"
#include "ui.h"

namespace {

enum Btn { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_A, B_B, B_X, B_Y, B_L1, B_L2, B_R1, B_R2, B_START, B_SELECT, B_MENU, B_COUNT };

Engine engine;
UIState ui;
SDL_AudioDeviceID audioDev = 0;
const char* projectPath = "groovebox.proj";
bool held[B_COUNT] = {};
Uint32 downAt[B_COUNT] = {}, lastRep[B_COUNT] = {};
std::vector<int> shoulders;  // columns in press order
bool quit = false;

#ifdef __EMSCRIPTEN__
// The browser has no lasting files: mirror the project file into localStorage.
EM_JS(void, webRestore, (const char* path), {
    try {
        const t = localStorage.getItem("groovebox.proj");
        if (t) FS.writeFile(UTF8ToString(path), t);
    } catch (e) {}
});
EM_JS(void, webPersist, (const char* path), {
    try { localStorage.setItem("groovebox.proj", FS.readFile(UTF8ToString(path), {encoding: "utf8"})); } catch (e) {}
});
Uint32 lastAutosave = 0;
#endif

void audioCallback(void*, Uint8* stream, int bytes) {
    engine.process(reinterpret_cast<float*>(stream), bytes / int(sizeof(float) * 2));
}

struct AudioLock {
    AudioLock() { if (audioDev) SDL_LockAudioDevice(audioDev); }
    ~AudioLock() { if (audioDev) SDL_UnlockAudioDevice(audioDev); }
};

void toast(const char* msg) {
    ui.toast = msg;
    ui.toastUntil = SDL_GetTicks() + 1400;
}

int colOf(Btn b) { return b == B_L1 ? 0 : b == B_L2 ? 1 : b == B_R1 ? 2 : 3; }
bool isShoulder(Btn b) { return b == B_L1 || b == B_L2 || b == B_R1 || b == B_R2; }
bool isDir(Btn b) { return b <= B_RIGHT; }

// Returns true if this direction press is an "encoder" action that should auto-repeat.
bool direction(Btn b, bool repeat, float accel) {
    bool vertical = b == B_UP || b == B_DOWN;
    int sign = (b == B_UP || b == B_RIGHT) ? 1 : -1;
    AudioLock lk;
    if (!shoulders.empty()) {
        int col = shoulders.back();
        int idx = col * 2 + (vertical ? 0 : 1);
        bool lock = held[B_B] && (ui.page == PG_SND || ui.page == PG_ENV);
        engine.edit(ui.track, ui.page, idx, sign, accel, lock);
        return true;
    }
    if (held[B_SELECT]) {
        float d = vertical ? 1.f : 0.1f;
        engine.bpm = std::max(40.f, std::min(240.f, engine.bpm + sign * d));
        return true;
    }
    if (held[B_X]) {
        engine.glitchDiv = b == B_UP ? 1.f : b == B_RIGHT ? 0.5f : b == B_LEFT ? 2.f : 4.f;
        return false;
    }
    if (repeat) return false;
    if (vertical) ui.track = (ui.track - sign + NTRACKS) % NTRACKS;
    else ui.page = (ui.page + sign + PG_COUNT) % PG_COUNT;
    return false;
}

void press(Btn b) {
    if (held[b]) return;
    held[b] = true;
    downAt[b] = lastRep[b] = SDL_GetTicks();
    if (isShoulder(b)) { shoulders.push_back(colOf(b)); return; }
    if (isDir(b)) { direction(b, false, 1.f); return; }
    AudioLock lk;
    switch (b) {
        case B_A:
            if (held[B_SELECT]) {
                bool soloed = true;
                for (int i = 0; i < NTRACKS; i++) soloed &= (i == ui.track) != engine.t[i].mute;
                for (int i = 0; i < NTRACKS; i++) engine.t[i].mute = soloed ? false : i != ui.track;
                toast(soloed ? "SOLO OFF" : "SOLO");
            } else {
                engine.t[ui.track].mute = !engine.t[ui.track].mute;
            }
            break;
        case B_B:
            if (held[B_SELECT]) { engine.clearLocks(ui.track); toast("LOCKS CLEARED"); }
            break;
        case B_X: engine.glitch = true; break;
        case B_Y:
            engine.impulse(ui.track, held[B_SELECT]);
            toast(held[B_SELECT] ? "REWILD" : "IMPULSE");
            break;
        case B_START:
            if (held[B_SELECT]) {
                toast(engine.save(projectPath) ? "SAVED" : "SAVE FAILED");
#ifdef __EMSCRIPTEN__
                webPersist(projectPath);
#endif
            }
            else engine.setPlaying(!engine.playing);
            break;
        case B_MENU: toast("HOLD TO QUIT"); break;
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
}

void repeats() {
    Uint32 now = SDL_GetTicks();
#ifndef __EMSCRIPTEN__
    if (held[B_MENU] && now - downAt[B_MENU] > 900) quit = true;  // quit only when held
#endif
    for (int b = B_UP; b <= B_RIGHT; b++) {
        if (!held[b]) continue;
        Uint32 age = now - downAt[b];
        if (age < 260) continue;
        Uint32 every = age > 1200 ? 25 : 50;
        if (now - lastRep[b] >= every) {
            lastRep[b] = now;
            direction(Btn(b), true, age > 1200 ? 3.f : 1.f);
        }
    }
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
        case SDLK_e: return B_R1;
        case SDLK_r: return B_R2;
        case SDLK_RETURN: case SDLK_SPACE: return B_START;
        case SDLK_BACKSPACE: case SDLK_RSHIFT: return B_SELECT;
        case SDLK_ESCAPE: return B_MENU;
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
    ui.activeCol = shoulders.empty() ? -1 : shoulders.back();
    ui.lockHeld = held[B_B] && !held[B_SELECT];
    ui.selectHeld = held[B_SELECT];
}

int renderWav(const char* path, double seconds) {
    engine.setPlaying(true);
    int frames = int(seconds * SR);
    std::vector<float> buf(size_t(frames) * 2);
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < frames; i += 512) engine.process(buf.data() + size_t(i) * 2, std::min(512, frames - i));
    double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::vector<int16_t> pcm(buf.size());
    double sum = 0; float peak = 0; int bad = 0;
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

SDL_Renderer* gRen = nullptr;


void frame() {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) handle(ev);
    repeats();
    syncUi();
    uiDraw(gRen, engine, ui);
    SDL_RenderPresent(gRen);
#ifdef __EMSCRIPTEN__
    if (SDL_GetTicks() - lastAutosave > 10000) {
        lastAutosave = SDL_GetTicks();
        { AudioLock lk; engine.save(projectPath); }
        webPersist(projectPath);
    }
#endif
}

}  // namespace

int main(int argc, char** argv) {
    engine.init();
    engine.defaults();

    if (argc >= 4 && !strcmp(argv[1], "--render")) {
        if (argc >= 5)  // optional: solo one track (1-based) for testing
            for (int i = 0; i < NTRACKS; i++) engine.t[i].mute = i != atoi(argv[4]) - 1;
        return renderWav(argv[2], atof(argv[3]));
    }

    bool shot = argc >= 3 && !strcmp(argv[1], "--screenshot");
    if (!shot && argc >= 2) projectPath = argv[1];
#ifdef __EMSCRIPTEN__
    webRestore(projectPath);
#endif
    if (!shot && engine.load(projectPath)) printf("loaded %s\n", projectPath);

    if (shot) {
        SDL_Init(SDL_INIT_VIDEO);
        SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, SCREEN_W, SCREEN_H, 32, SDL_PIXELFORMAT_ARGB8888);
        SDL_Renderer* r = SDL_CreateSoftwareRenderer(s);
        uiInit(r);
        engine.setPlaying(true);
        std::vector<float> buf(1024);
        for (int i = 0; i < int(8 * SR / 512); i++) engine.process(buf.data(), 512);
        ui.track = 2;
        ui.page = argc >= 4 ? atoi(argv[3]) : PG_SND;
        ui.activeCol = 0;
        uiDraw(r, engine, ui);
        SDL_RenderPresent(r);
        SDL_SaveBMP(s, argv[2]);
        SDL_Quit();
        return 0;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_DisplayMode dm;
    bool fullscreen = getenv("GROOVEBOX_FULLSCREEN") ||
                      (SDL_GetCurrentDisplayMode(0, &dm) == 0 && dm.w <= 800 && dm.h <= 600);
    int scale = fullscreen ? 1 : 2;
    SDL_Window* win = SDL_CreateWindow("groovebox", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       SCREEN_W * scale, SCREEN_H * scale,
                                       fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_RESIZABLE);
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    gRen = ren;
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    SDL_RenderSetLogicalSize(ren, SCREEN_W, SCREEN_H);
    SDL_ShowCursor(fullscreen ? SDL_DISABLE : SDL_ENABLE);
    uiInit(ren);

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

#ifdef __EMSCRIPTEN__
    (void)win;
    emscripten_set_main_loop(frame, 0, 1);
#else
    while (!quit) {
        frame();
        if (!(SDL_GetWindowFlags(win) & SDL_WINDOW_SHOWN)) SDL_Delay(16);
    }
    if (audioDev) SDL_CloseAudioDevice(audioDev);
    engine.save(projectPath);
    SDL_Quit();
#endif
    return 0;
}
