#pragma once
#include <SDL.h>
#include <string>
#include "engine.h"

constexpr int SCREEN_W = 640, SCREEN_H = 480;

struct UIState {
    int track = 0;
    int page = PG_SND;
    int activeCol = -1;     // shoulder column held: 0=L1 1=L2 2=R1 3=R2
    bool lockHeld = false;  // B held: edits become p-locks
    bool selectHeld = false;
    std::string toast;
    Uint32 toastUntil = 0;
};

void uiInit(SDL_Renderer* r);
void uiDraw(SDL_Renderer* r, const Engine& e, const UIState& ui);
