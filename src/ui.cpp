// Minimal monochrome UI: one warm accent, everything else greys.
#include "ui.h"

#include <cstdio>
#include "font.h"

namespace {

struct Col { Uint8 r, g, b; };
const Col BG = {11, 11, 10};
const Col FG = {226, 222, 212};
const Col MID = {140, 137, 130};
const Col DIM = {78, 76, 72};
const Col FAINT = {34, 33, 31};
const Col ACC = {236, 98, 46};

SDL_Texture* fontTex = nullptr;

void color(SDL_Renderer* r, Col c) { SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255); }
void rect(SDL_Renderer* r, int x, int y, int w, int h, Col c) {
    color(r, c);
    SDL_Rect q{x, y, w, h};
    SDL_RenderFillRect(r, &q);
}
void frame(SDL_Renderer* r, int x, int y, int w, int h, Col c) {
    color(r, c);
    SDL_Rect q{x, y, w, h};
    SDL_RenderDrawRect(r, &q);
}
int text(SDL_Renderer* r, int x, int y, const std::string& s, Col c) {
    SDL_SetTextureColorMod(fontTex, c.r, c.g, c.b);
    for (char ch : s) {
        if (ch >= 32 && ch < 127) {
            SDL_Rect src{(ch - 32) * FONT_W, 0, FONT_W, FONT_H};
            SDL_Rect dst{x, y, FONT_W, FONT_H};
            SDL_RenderCopy(r, fontTex, &src, &dst);
        }
        x += FONT_W;
    }
    return x;
}
int textRight(SDL_Renderer* r, int xr, int y, const std::string& s, Col c) {
    return text(r, xr - int(s.size()) * FONT_W, y, s, c);
}

void drawHeader(SDL_Renderer* r, const Engine& e, const UIState& ui) {
    text(r, 12, 8, "GROOVEBOX", FG);
    text(r, 96, 8, "/ SELF-EVOLVING", DIM);
    char b[64];
    snprintf(b, sizeof b, "%.1f BPM", double(e.bpm));
    int x = 360;
    if (e.glitch) text(r, 268, 8, "GLITCH", ACC);
    if (ui.lockHeld) text(r, 220, 8, "LOCK", ACC);
    text(r, x, 8, b, ui.selectHeld ? FG : MID);
    snprintf(b, sizeof b, "%s %s", rootName(e), scaleName(e));
    text(r, 460, 8, b, MID);
    // play state: filled square = playing
    if (e.playing) rect(r, 614, 10, 12, 12, ACC);
    else frame(r, 614, 10, 12, 12, MID);
    rect(r, 12, 32, 616, 1, FAINT);
}

void drawTracks(SDL_Renderer* r, const Engine& e, const UIState& ui) {
    const int y0 = 42, rowH = 46, cx = 150, cw = 14;
    for (int i = 0; i < NTRACKS; i++) {
        const Track& t = e.t[i];
        int y = y0 + i * rowH;
        bool sel = i == ui.track;
        if (sel) rect(r, 12, y + 2, 3, rowH - 8, ACC);
        Col nameCol = t.mute ? DIM : (sel ? FG : MID);
        char b[32];
        snprintf(b, sizeof b, "%d %s", i + 1, engineName(t.engine));
        int nx = text(r, 24, y + 4, b, nameCol);
        if (t.env[V_EVO] > 0.02f) text(r, nx + 4, y + 4, "~", sel ? FG : DIM);
        if (t.mute) text(r, 24, y + 22, "MUTE", DIM);
        else text(r, 24, y + 22, paramText(e, t, PG_SEQ, Q_MODE, t.seq[Q_MODE]), DIM);

        int len = seqLen(t), m = seqMode(t);
        int dens = ival(t.seq[Q_DENS], 33);
        for (int s = 0; s < len; s++) {
            int x = cx + s * cw;
            bool g;
            if (m == M_EUCL) g = euclid(s, len, std::min(dens, len), ival(t.seq[Q_ROT], 32) % len);
            else g = t.histGate[s];
            bool cur = e.playing && s == t.cur;
            bool locked = false;
            for (float l : t.lock[s]) if (l >= 0.f) { locked = true; break; }
            const int base = y + 32;
            if (g) {
                int h = 6 + int(t.histPitch[s] * 18.f);
                rect(r, x, base - h, cw - 4, h, cur ? ACC : (t.mute ? DIM : (sel ? FG : MID)));
            } else {
                rect(r, x, base - 2, cw - 4, 2, cur ? ACC : FAINT);
            }
            if (locked) rect(r, x + 3, base + 4, cw - 10, 3, sel ? ACC : MID);
        }
        // level
        int lv = std::min(36, int(t.meter * 40.f));
        rect(r, 616, y + 6, 6, 36, FAINT);
        if (lv > 0) rect(r, 616, y + 42 - lv, 6, lv, t.mute ? DIM : MID);
    }
    rect(r, 12, y0 + NTRACKS * rowH, 616, 1, FAINT);
}

void drawParams(SDL_Renderer* r, const Engine& e, const UIState& ui) {
    const Track& t = e.t[ui.track];
    static const char* pages[PG_COUNT] = {"SOUND", "SEQUENCE", "ENVELOPE", "EFFECTS"};
    int y = 284, x = 12;
    for (int p = 0; p < PG_COUNT; p++) {
        bool on = p == ui.page;
        int x2 = text(r, x, y, pages[p], on ? FG : DIM);
        if (on) rect(r, x, y + 18, x2 - x, 2, ACC);
        x = x2 + 24;
    }
    char b[32];
    if (ui.page == PG_FX) snprintf(b, sizeof b, "GLOBAL");
    else snprintf(b, sizeof b, "TRACK %d  %s", ui.track + 1, engineName(t.engine));
    textRight(r, 628, y, b, MID);

    // 4 columns = 4 shoulder buttons, each with a vertical and a horizontal "encoder"
    static const char* colName[4] = {"L1", "L2", "R1", "R2"};
    const float* arr = ui.page == PG_SND ? t.snd : ui.page == PG_SEQ ? t.seq : ui.page == PG_ENV ? t.env : e.fx;
    bool lockable = ui.page == PG_SND || ui.page == PG_ENV;
    const int cw = 154, top = 318;
    for (int c = 0; c < 4; c++) {
        int cx = 12 + c * cw + (c >= 2 ? 8 : 0);
        bool act = ui.activeCol == c;
        text(r, cx, top, colName[c], act ? ACC : DIM);
        for (int a = 0; a < 2; a++) {
            int idx = c * 2 + a;
            int py = top + 24 + a * 52;
            float base = arr[idx];
            float lockv = NO_LOCK;
            if (lockable) lockv = t.lock[t.cur][ui.page == PG_SND ? idx : 8 + idx];
            float shown = lockv >= 0.f ? lockv : base;
            text(r, cx, py, a == 0 ? "^v" : "<>", act ? MID : FAINT);
            text(r, cx + 24, py, paramLabel(t, ui.page, idx), act ? FG : MID);
            textRight(r, cx + cw - 16, py + 18, paramText(e, t, ui.page, idx, shown), lockv >= 0.f ? ACC : (act ? FG : MID));
            int bw = cw - 16, by = py + 40;
            rect(r, cx, by, bw, 2, FAINT);
            int steps = paramSteps(t, ui.page, idx);
            if (steps > 0 && steps <= 12) {
                int seg = bw / steps;
                for (int k = 0; k < steps; k++)
                    rect(r, cx + k * seg, by, seg - 2, 2, k == ival(shown, steps) ? (act ? FG : MID) : FAINT);
            } else {
                rect(r, cx, by, int(bw * shown), 2, act ? FG : MID);
            }
            if (lockable) {  // effective value incl. evolution
                float ev = t.eff[ui.page == PG_SND ? idx : 8 + idx];
                if (std::fabs(ev - shown) > 0.01f) rect(r, cx + int(bw * ev) - 1, by - 3, 2, 8, ACC);
            }
        }
    }
}

void drawFooter(SDL_Renderer* r, const UIState& ui) {
    std::string hint;
    if (ui.selectHeld) hint = "SELECT+  ^v TEMPO  <> FINE  A SOLO  B CLEAR LOCKS  Y REWILD  START SAVE";
    else if (ui.lockHeld) hint = "LOCK: TURN A PARAM TO LOCK IT ON THE PLAYING STEPS";
    else hint = "^v TRACK  <> PAGE  SHOULDER+DPAD EDIT  B LOCK  X GLITCH  Y IMPULSE  A MUTE";
    if (!ui.toast.empty() && SDL_GetTicks() < ui.toastUntil) {
        text(r, 12, 458, ui.toast, ACC);
        return;
    }
    text(r, 12, 458, hint, DIM);
}

}  // namespace

void uiInit(SDL_Renderer* r) {
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, 95 * FONT_W, FONT_H, 32, SDL_PIXELFORMAT_ARGB8888);
    Uint32* px = static_cast<Uint32*>(s->pixels);
    int pitch = s->pitch / 4;
    for (int g = 0; g < 95; g++)
        for (int y = 0; y < FONT_H; y++)
            for (int x = 0; x < FONT_W; x++)
                px[y * pitch + g * FONT_W + x] = (FONT_DATA[g][y] & (0x80 >> x)) ? 0xFFFFFFFFu : 0x00FFFFFFu;
    fontTex = SDL_CreateTextureFromSurface(r, s);
    SDL_SetTextureBlendMode(fontTex, SDL_BLENDMODE_BLEND);
    SDL_FreeSurface(s);
}

void uiDraw(SDL_Renderer* r, const Engine& e, const UIState& ui) {
    color(r, BG);
    SDL_RenderClear(r);
    drawHeader(r, e, ui);
    drawTracks(r, e, ui);
    drawParams(r, e, ui);
    drawFooter(r, ui);
}
