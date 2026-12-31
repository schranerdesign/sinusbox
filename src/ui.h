#pragma once
#include <SDL.h>

#include <string>

#include "engine.h"
#include "library.h"
#include "menu.h"

constexpr int SCREEN_W = 640, SCREEN_H = 480;

struct UIState {
    int track = 0;
    int page = PG_ENGINE;
    int editScene = 0;      // scene shown and edited (0 = A, 1 = B)
    int activeCol = -1;     // shoulder column held, by screen position: 0=L1 1=L2 2=R2 3=R1
    bool lockHeld = false;  // B held: edits become p-locks
    bool selectHeld = false;
    bool scatterHeld = false;  // Y held: scatter, D-pad picks the kind
    bool stepMode = false;  // editing single steps of the selected track
    int stepCursor = 0;
    bool dirty = false;     // changed since the song was loaded or saved
    // battery: hasBattery false = desktop, show a symbolic icon
    bool hasBattery = false, charging = false;
    int batteryPct = 100;
    std::string toast;
    Uint32 toastUntil = 0;
};

void uiInit(SDL_Renderer* r);
void uiDraw(SDL_Renderer* r, const Engine& e, const UIState& ui, const Menu& menu, const Library& lib);
