// Minimal UI: black ground, everything drawn in shades of one violet.
#include "ui.h"

#include <cstdio>
#include <vector>

#include "font.h"

namespace {

struct Col { Uint8 r, g, b; };
const Col BG = {6, 5, 9};
const Col HI = {236, 222, 255};    // brightest: playhead, active value
const Col FG = {182, 140, 255};    // text and marks
const Col MID = {124, 92, 190};
const Col DIM = {72, 54, 112};
const Col FAINT = {30, 23, 46};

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
int text(SDL_Renderer* r, int x, int y, const std::string& s, Col c, int scale = 1) {
    SDL_SetTextureColorMod(fontTex, c.r, c.g, c.b);
    for (char ch : s) {
        if (ch >= 32 && ch < 127) {
            SDL_Rect src{(ch - 32) * FONT_W, 0, FONT_W, FONT_H};
            SDL_Rect dst{x, y, FONT_W * scale, FONT_H * scale};
            SDL_RenderCopy(r, fontTex, &src, &dst);
        }
        x += FONT_W * scale;
    }
    return x;
}
int textRight(SDL_Renderer* r, int xr, int y, const std::string& s, Col c) {
    return text(r, xr - int(s.size()) * FONT_W, y, s, c);
}
void textCenter(SDL_Renderer* r, int cx, int y, const std::string& s, Col c, int scale = 1) {
    text(r, cx - int(s.size()) * FONT_W * scale / 2, y, s, c, scale);
}
std::string clip(const std::string& s, size_t n) { return s.size() <= n ? s : s.substr(0, n - 1) + "."; }

void battery(SDL_Renderer* r, int x, int y, const UIState& ui) {
    Col c = ui.hasBattery ? (ui.batteryPct <= 15 && !ui.charging ? HI : FG) : DIM;
    frame(r, x, y, 22, 12, c);
    rect(r, x + 22, y + 3, 2, 6, c);
    int fill = ui.hasBattery ? std::max(1, ui.batteryPct * 18 / 100) : 18;
    rect(r, x + 2, y + 2, fill, 8, c);
    char b[16];
    if (ui.hasBattery) snprintf(b, sizeof b, "%s%d%%", ui.charging ? "+" : "", ui.batteryPct);
    else snprintf(b, sizeof b, "AC");
    textRight(r, x - 6, y - 2, b, c);
}

void drawHeader(SDL_Renderer* r, const Engine& e, const UIState& ui, const Library& lib) {
    text(r, 12, 8, "SINUSBOX", FG);
    std::string song = lib.song.empty() ? "UNSAVED" : lib.project + " / " + lib.song;
    if (ui.dirty) song += " *";
    text(r, 92, 8, clip(song, 22), lib.song.empty() ? DIM : MID);
    // scenes: the playing one, and the one being edited or queued
    const char* nm[2] = {"A", "B"};
    int x = text(r, 278, 8, "SCENE ", DIM);
    x = text(r, x, 8, nm[e.live], HI);
    if (e.queued >= 0 && (SDL_GetTicks() / 300) % 2 == 0) text(r, x + 8, 8, std::string(">") + nm[e.queued], HI);
    else if (ui.editScene != e.live) text(r, x + 8, 8, std::string("EDIT ") + nm[ui.editScene], FG);
    char b[32];
    snprintf(b, sizeof b, "%.1f BPM", double(e.bpm));
    text(r, 424, 8, b, ui.selectHeld ? HI : FG);
    snprintf(b, sizeof b, "%s %s", rootName(e, ui.editScene), scaleName(e, ui.editScene));
    text(r, 498, 8, clip(b, 8), MID);
    battery(r, 602, 10, ui);
    rect(r, 12, 32, 616, 1, FAINT);
}

// --- per-track sound visualisation, drawn into a w*h box at (x,y)

float scopeGain(const Track& t) {
    float m = 0.f;
    for (float v : t.scope) m = std::max(m, std::fabs(v));
    return m > 0.002f ? 0.9f / m : 0.f;
}

void vizScope(SDL_Renderer* r, const Track& t, int type, int x, int y, int w, int h, Col c) {
    static const int stepFor[E_COUNT] = {6, 2, 3, 5, 3, 4, 4, 3};
    int step = stepFor[type];
    int N = Track::SCOPE_N, span = w * step;
    float g = scopeGain(t);
    // trigger on a rising zero crossing so the shape stands still
    int start = (t.scopeW - span - 1 + N) & (N - 1);
    for (int k = 0; k < N - span - 2; k++) {
        int i = (t.scopeW - span - 2 - k + 2 * N) & (N - 1);
        if (t.scope[i] <= 0.f && t.scope[(i + 1) & (N - 1)] > 0.f) { start = i; break; }
    }
    std::vector<SDL_Point> pts(static_cast<size_t>(w));
    for (int px = 0; px < w; px++) {
        float v = t.scope[(start + px * step) & (N - 1)] * g;
        pts[size_t(px)] = {x + px, y + h / 2 - int(v * float(h / 2))};
    }
    color(r, c);
    SDL_RenderDrawLines(r, pts.data(), w);
}

// Phase portrait: x(t) against x(t - d). Timbre becomes a slowly turning shape.
void vizOrbit(SDL_Renderer* r, const Track& t, int type, int x, int y, int w, int h, Col c) {
    const int N = Track::SCOPE_N, d = type == E_KICK || type == E_VA ? 40 : 9, n = 360;
    float g = scopeGain(t);
    int cx = x + w / 2, cy = y + h / 2, rad = h / 2;
    std::vector<SDL_Point> pts(n);
    for (int k = 0; k < n; k++) {
        int i = (t.scopeW - 1 - k + N) & (N - 1);
        float a = t.scope[i] * g, b = t.scope[(i - d + N) & (N - 1)] * g;
        pts[size_t(k)] = {cx + int(a * float(rad) * 1.6f), cy - int(b * float(rad))};
    }
    color(r, c);
    SDL_RenderDrawLines(r, pts.data(), n);
}

// Mirrored loudness history (about 3 s), newest on the right.
void vizTrail(SDL_Renderer* r, const Track& t, int x, int y, int w, int h, Col c) {
    float m = 0.f;
    for (float v : t.hist) m = std::max(m, v);
    float g = m > 0.002f ? 1.f / m : 0.f;
    int bars = w / 2;
    for (int k = 0; k < bars; k++) {
        float v = t.hist[(t.histW - 1 - k + 2 * Track::HIST_N) % Track::HIST_N] * g;
        int hh = std::max(1, int(v * float(h / 2)));
        rect(r, x + w - 2 - k * 2, y + h / 2 - hh, 1, hh * 2, c);
    }
}

void drawTracks(SDL_Renderer* r, const Engine& e, const UIState& ui) {
    const int y0 = 40, rowH = 39, cx = 150, cw = 10, vx = 482, vw = 144;
    for (int i = 0; i < NTRACKS; i++) {
        const Track& t = e.t[i];
        const TrackParams& p = e.scene[ui.editScene].tp[i];
        bool liveView = ui.editScene == e.live;
        int y = y0 + i * rowH;
        bool sel = i == ui.track;
        if (sel) rect(r, 12, y + 2, 3, rowH - 6, HI);
        char b[32];
        snprintf(b, sizeof b, "%d %s", i + 1, trackName(i));
        int nx = text(r, 24, y + 3, b, p.mute ? DIM : (sel ? HI : MID));
        if (p.env[V_EVO] > 0.02f) text(r, nx + 4, y + 3, "~", sel ? FG : DIM);
        std::string sub = p.mute ? "MUTE" : std::string(engineName(engineType(p))) + " " + modeName(seqMode(p));
        text(r, 24, y + 20, clip(sub, 14), DIM);

        int len = seqLen(p), m = seqMode(p), dens = ival(p.seq[Q_DENS], 33);
        for (int s = 0; s < len; s++) {
            int x = cx + s * cw;
            bool g = m == M_EUCL ? euclid(s, len, std::min(dens, len), ival(p.seq[Q_ROT], 32) % len)
                                 : (liveView ? t.histGate[s] : false);
            bool cur = e.playing && liveView && s == t.cur;
            bool locked = false;
            for (float l : p.lock[s]) if (l >= 0.f) { locked = true; break; }
            const int base = y + 31;
            if (g) {
                int h = 4 + int(t.histPitch[s] * 16.f);
                rect(r, x, base - h, cw - 3, h, cur ? HI : (p.mute ? DIM : (sel ? FG : MID)));
            } else {
                rect(r, x, base - 2, cw - 3, 2, cur ? HI : FAINT);
            }
            if (locked) rect(r, x + 2, base + 3, cw - 7, 2, sel ? HI : MID);
        }
        // sound picture (always what is playing)
        int type = engineType(e.live_(i));
        Col vc = e.live_(i).mute ? DIM : (sel ? FG : MID);
        rect(r, vx, y + 2, vw, 1, FAINT);
        rect(r, vx, y + 35, vw, 1, FAINT);
        switch (ui.viz) {
            case VIZ_SCOPE: vizScope(r, t, type, vx, y + 4, vw, 30, vc); break;
            case VIZ_ORBIT: vizOrbit(r, t, type, vx, y + 4, vw, 30, vc); break;
            default: vizTrail(r, t, vx, y + 4, vw, 30, vc); break;
        }
    }
    rect(r, 12, y0 + NTRACKS * rowH + 1, 616, 1, FAINT);
}

void drawParams(SDL_Renderer* r, const Engine& e, const UIState& ui) {
    const Track& t = e.t[ui.track];
    const TrackParams& p = e.scene[ui.editScene].tp[ui.track];
    bool liveView = ui.editScene == e.live;
    static const char* pages[PG_COUNT] = {"ENGINE", "SEQUENCE", "ENVELOPE", "LFO", "EFFECTS", "MASTER"};
    int y = 282, x = 12;
    for (int pg = 0; pg < PG_COUNT; pg++) {
        bool on = pg == ui.page;
        int x2 = text(r, x, y, pages[pg], on ? HI : DIM);
        if (on) rect(r, x, y + 18, x2 - x, 2, FG);
        x = x2 + 22;
    }
    char b[32];
    if (ui.page == PG_MASTER) snprintf(b, sizeof b, "GLOBAL");
    else snprintf(b, sizeof b, "%d %s", ui.track + 1, trackName(ui.track));
    textRight(r, 628, y, b, MID);

    static const char* colName[4] = {"L1", "L2", "R1", "R2"};
    const int cw = 154, top = 316;
    for (int c = 0; c < 4; c++) {
        int cx = 12 + c * cw + (c >= 2 ? 8 : 0);
        bool act = ui.activeCol == c;
        text(r, cx, top, colName[c], act ? HI : DIM);
        for (int a = 0; a < 2; a++) {
            int idx = c * 2 + a;
            const char* label = paramLabel(p, ui.page, idx);
            if (!*label) continue;
            int py = top + 24 + a * 52;
            float base = paramValue(e, ui.editScene, ui.track, ui.page, idx);
            int li = lockIndex(ui.page, idx);
            float lockv = li >= 0 ? p.lock[t.cur][li] : NO_LOCK;
            float shown = lockv >= 0.f ? lockv : base;
            text(r, cx, py, a == 0 ? "^v" : "<>", act ? MID : FAINT);
            text(r, cx + 24, py, label, act ? HI : MID);
            textRight(r, cx + cw - 16, py + 18, paramText(e, ui.editScene, p, ui.page, idx, shown),
                      lockv >= 0.f ? HI : (act ? FG : MID));
            int bw = cw - 16, by = py + 40;
            rect(r, cx, by, bw, 2, FAINT);
            int steps = paramSteps(p, ui.page, idx);
            if (steps > 0 && steps <= 12) {
                int seg = bw / steps;
                for (int k = 0; k < steps; k++)
                    rect(r, cx + k * seg, by, seg - 2, 2, k == ival(shown, steps) ? (act ? HI : FG) : FAINT);
            } else if (ui.page == PG_LFO && idx % 4 == 1) {  // bipolar depth: grow from the middle
                int mid = cx + bw / 2, w = int(float(bw) * (shown - 0.5f));
                rect(r, w >= 0 ? mid : mid + w, by, std::max(1, std::abs(w)), 2, act ? HI : MID);
                rect(r, mid, by - 2, 1, 6, DIM);
            } else {
                rect(r, cx, by, int(float(bw) * shown), 2, act ? HI : MID);
            }
            if (li >= 0 && liveView) {  // effective value: LFOs and evolution
                float ev = t.eff[li];
                if (std::fabs(ev - shown) > 0.01f) rect(r, cx + int(float(bw) * ev) - 1, by - 3, 2, 8, HI);
            }
        }
    }
}

void footer(SDL_Renderer* r, const UIState& ui, const std::string& hint) {
    if (!ui.toast.empty() && SDL_GetTicks() < ui.toastUntil) text(r, 12, 458, clip(ui.toast, 76), HI);
    else text(r, 12, 458, clip(hint, 76), DIM);
}

// --- MENU screen

void drawMenu(SDL_Renderer* r, const Menu& m, const Library& lib, const UIState& ui) {
    std::string head = m.mode == Menu::NAME ? m.title() : (m.level == 0 ? "PROJECTS" : "PROJECTS / " + m.project);
    text(r, 12, 46, clip(head, 76), HI);
    rect(r, 12, 68, 616, 1, FAINT);

    if (m.mode == Menu::NAME) {
        // field
        frame(r, 120, 96, 400, 48, MID);
        int tx = text(r, 136, 104, m.name, HI, 2);
        if ((SDL_GetTicks() / 400) % 2 == 0) rect(r, tx + 2, 106, 12, 28, FG);
        char cnt[16];
        snprintf(cnt, sizeof cnt, "%d/%d", int(m.name.size()), NAME_MAX_LEN);
        textRight(r, 520, 150, cnt, DIM);
        // character grid
        const int gx = 60, gy = 184, cwid = 52, chei = 52;
        for (int i = 0; i < NAME_CELLS; i++) {
            int x = gx + (i % NAME_COLS) * cwid, y = gy + (i / NAME_COLS) * chei;
            bool sel = i == m.grid;
            std::string lbl = i == NAME_CELLS - 1 ? "OK" : (NAME_GRID[i] == ' ' ? "SPC" : std::string(1, NAME_GRID[i]));
            if (sel) rect(r, x + 2, y + 2, cwid - 4, chei - 4, FG);
            else frame(r, x + 2, y + 2, cwid - 4, chei - 4, FAINT);
            textCenter(r, x + cwid / 2, y + chei / 2 - 8, lbl, sel ? BG : (i == NAME_CELLS - 1 ? FG : MID));
        }
        footer(r, ui, "DPAD MOVE  A TYPE  B DELETE  START OK  MENU CANCEL");
        return;
    }

    // list
    const int top = 80, rowH = 24, visible = 15;
    int first = std::max(0, std::min(m.cursor - visible / 2, int(m.items.size()) - visible));
    for (int k = 0; k < visible && first + k < int(m.items.size()); k++) {
        int i = first + k, y = top + k * rowH;
        bool sel = i == m.cursor && m.mode == Menu::LIST;
        bool entry = i < m.entries;
        bool isOpen = entry && ((m.level == 0 && m.items[i] == lib.project) ||
                                (m.level == 1 && m.project == lib.project && m.items[i] == lib.song));
        if (i == m.cursor) rect(r, 12, y + 1, 3, rowH - 4, sel ? HI : DIM);
        text(r, 28, y + 3, clip(m.items[i], 40), sel ? HI : (entry ? FG : MID));
        if (isOpen) textRight(r, 628, y + 3, m.level == 0 ? "OPEN" : "PLAYING", DIM);
        else if (m.level == 0 && entry) {
            char n[24];
            snprintf(n, sizeof n, "%d SONGS", int(lib.songs(m.items[i]).size()));
            textRight(r, 628, y + 3, n, DIM);
        }
    }
    if (m.entries == 0)
        text(r, 28, top + int(m.items.size()) * rowH + 12,
             m.level == 0 ? "NO PROJECTS YET. CREATE ONE TO SAVE SONGS." : "NO SONGS YET IN THIS PROJECT.", DIM);

    if (m.mode == Menu::OPTIONS) {
        int h = 40 + int(m.opts.size()) * 26, y = 240 - h / 2;
        rect(r, 180, y, 280, h, BG);
        frame(r, 180, y, 280, h, MID);
        text(r, 196, y + 10, clip(m.target, 30), DIM);
        for (int i = 0; i < int(m.opts.size()); i++) {
            bool sel = i == m.optCursor;
            if (sel) rect(r, 188, y + 34 + i * 26, 264, 22, FG);
            text(r, 200, y + 37 + i * 26, m.opts[i], sel ? BG : FG);
        }
        footer(r, ui, "A SELECT  B BACK");
        return;
    }
    if (m.mode == Menu::CONFIRM) {
        rect(r, 80, 190, 480, 100, BG);
        frame(r, 80, 190, 480, 100, FG);
        textCenter(r, 320, 214, clip(m.question, 56), HI);
        textCenter(r, 320, 252, "A YES      B NO", MID);
        footer(r, ui, "A CONFIRM  B CANCEL");
        return;
    }
    footer(r, ui, m.level == 0 ? "A OPEN  Y OPTIONS  B/MENU CLOSE" : "A LOAD  Y OPTIONS  B BACK  MENU CLOSE");
}

}  // namespace

const char* vizName(int v) {
    static const char* n[VIZ_COUNT] = {"SCOPE", "ORBIT", "TRAIL"};
    return n[v];
}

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

void uiDraw(SDL_Renderer* r, const Engine& e, const UIState& ui, const Menu& menu, const Library& lib) {
    color(r, BG);
    SDL_RenderClear(r);
    drawHeader(r, e, ui, lib);
    if (menu.open) {
        drawMenu(r, menu, lib, ui);
        return;
    }
    drawTracks(r, e, ui);
    drawParams(r, e, ui);
    std::string hint;
    if (ui.selectHeld) hint = "SELECT+ ^v TEMPO <> SCENE  A SOLO  B CLR  X VIEW  Y WILD  L1 COPY  START SAVE";
    else if (ui.lockHeld) hint = "LOCK: TURN A PARAMETER TO LOCK IT ON THE PLAYING STEPS";
    else if (e.glitch) hint = "GLITCH: DPAD SETS LENGTH  ^ 1/16  > 1/32  < 1/8  v 1/4";
    else if (ui.editScene != e.live) hint = "EDITING THE OTHER SCENE  A LAUNCH IT AT THE NEXT BAR";
    else hint = "SHOULDER+DPAD EDIT  B LOCK  X GLITCH  Y IMPULSE  SELECT MUTE  MENU SONGS";
    footer(r, ui, hint);
}
