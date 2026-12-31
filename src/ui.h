#pragma once
#include <SDL.h>

#include <string>

#include "engine.h"
#include "library.h"
#include "menu.h"

constexpr int SCREEN_W = 640, SCREEN_H = 480;

enum VizMode { VIZ_SCOPE, VIZ_ORBIT, VIZ_TRAIL, VIZ_COUNT };

struct UIState {
    int track = 0;
    int page = PG_ENGINE;
    int editScene = 0;      // scene shown and edited (0 = A, 1 = B)
    int activeCol = -1;     // shoulder column held: 0=L1 1=L2 2=R1 3=R2
    bool lockHeld = false;  // B held: edits become p-locks
    bool selectHeld = false;
    int viz = VIZ_SCOPE;
    bool dirty = false;     // changed since the song was loaded or saved
    // battery: hasBattery false = desktop, show a symbolic icon
    bool hasBattery = false, charging = false;
    int batteryPct = 100;
    std::string toast;
    Uint32 toastUntil = 0;
};

const char* vizName(int v);
void uiInit(SDL_Renderer* r);
void uiDraw(SDL_Renderer* r, const Engine& e, const UIState& ui, const Menu& menu, const Library& lib);
