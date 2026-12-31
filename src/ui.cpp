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
const Col YEL = {255, 206, 48};     // complementary accent: p-locks, the acid smiley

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
    // logo: SINUS cut out of a violet block, BOX in the yellow accent
    rect(r, 9, 7, 5 * FONT_W + 5, FONT_H + 2, FG);
    text(r, 12, 8, "SINUS", BG);
    text(r, 12 + 5 * FONT_W + 4, 8, "BOX", YEL);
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

// one small picture per engine, 14 x 13; the acid smiley is drawn in colour on its own
const char* ICON[E_COUNT][13] = {
    {"..............", "..............", "...####.......", "..#....#......", ".#......#.....", "#........#...#", "..........#.#.", "...........#..", "..............", "##############", "..............", ".#.#.#.#.#.#.#", ".............."},  // BASSLINE
    {"..............", "..............", "..............", "..............", "..............", "..............", "..............", "..............", "..............", "..............", "..............", "..............", ".............."},  // ACID
    {"....######....", "..##......##..", ".#..........#.", ".#....##....#.", "#....####....#", "#....####....#", "#.....##.....#", ".#..........#.", ".#..........#.", "..##......##..", "....######....", "...#......#...", "..#........#.."},  // KICK
    {"....######....", "..##......##..", ".#...####...#.", ".#..#....#..#.", "#..#..##..#..#", "#..#.####.#..#", "#..#.####.#..#", "#..#..##..#..#", ".#..#....#..#.", ".#...####...#.", "..##......##..", "....######....", ".............."},  // BASSKICK
    {"..............", "..##########..", ".#..........#.", ".############.", ".#..........#.", ".#.#.#.#.#.##.", ".##.#.#.#.#.#.", ".#..........#.", ".############.", "..............", "...#......#...", "..#........#..", ".............."},  // SNARE
    {".....#.#.#....", "....#.#.#.#...", "....#.#.#.#...", "....#.#.#.#.#.", "....#######.#.", "..#.#.......#.", "..##.......#..", "...#.......#..", "....#.....#...", ".....#####....", "..............", "#.#........#.#", ".............."},  // CLAP
    {"......##......", "..##########..", "......##......", "..##########..", "......##......", "......##......", "......##......", "......##......", "......##......", ".....####.....", "....#.##.#....", "...#..##..#...", "..#...##...#.."},  // HIHAT
    {"......#.......", "......#.......", "..#...#...#...", "...#..#..#....", "....#.#.#.....", ".....###......", "#############.", ".....###......", "....#.#.#.....", "...#..#..#....", "..#...#...#...", "......#.......", "......#......."},  // METAL
    {"...........#..", "..........#...", ".........#....", "........#.....", "..#####.######", ".#.....#.....#", ".#############", ".#...........#", ".#...........#", ".#############", "..............", "..............", ".............."},  // RIM
    {"..............", "...########...", "..#........#..", "..##########..", "..#........#..", "..#.#....#.#..", "..#..#..#..#..", "..#...##...#..", "..#..#..#..#..", "..#.#....#.#..", "..#........#..", "..##########..", ".............."},  // TOM
    {"..............", "..............", "######..#####.", "#....#..#...#.", "######..#####.", "#....#..#...#.", ".#..#....#.#..", ".#..#....#.#..", ".#..#....#.#..", "..##......#...", "..##########..", "..............", ".............."},  // PERC
    {"......##......", "......##......", ".....####.....", "....#....#....", "....#....#....", "...#......#...", "...#......#...", "..#........#..", "..#........#..", ".#..........#.", ".############.", "......##......", ".............."},  // COWBELL
    {"....#####.....", "...#.#.#.#....", "..#.#.#.#.#...", "..##.#.#.#.#..", "..#.#.#.#.#...", "...#.#.#.#....", "....#####.....", "......##......", "......##......", "......##......", "......##......", ".....####.....", ".............."},  // SHAKER
    {"..............", "........####..", ".......####...", "......####....", ".....####.....", "....#######...", "......####....", ".....####.....", "....###.......", "...##.........", "..#...........", "..............", ".............."},  // ZAP
    {"..............", "..............", "....#.....#...", "...##....##...", "..#.#...#.#...", ".#..#..#..#..#", "#...#.#...#.#.", "....##....##..", "....#.....#...", "..............", "..............", "..............", ".............."},  // VA
    {"..............", ".###.....###..", "#...#...#...#.", "#...#####...#.", "#...#...#...#.", ".###.....###..", "..............", "..............", "..#.....#.....", ".#.#...#.#...#", "#...#.#...#.#.", ".....#.....#..", ".............."},  // FM
    {"..............", "......###.....", ".....#...#..#.", "....#.....##..", "..###.....#...", ".#...#..##....", "#.....##......", "..............", "...###........", "..#...#...#...", ".#.....#.#....", "........#.....", ".............."},  // WTABLE
    {"#.............", "##............", "#.#...........", "#..#..........", "#...#.........", "#.#..#........", "#.#...#.......", "#.#.#..#......", "#.#.#...#.....", "#.#.#.#..#....", "#.#.#.#...#...", "###########...", ".............."},  // PLUCK
    {"..............", "..............", "...#.....#....", "....#...#.....", "...#######....", "..##.###.##...", ".###########..", ".#.#######.#..", ".#.#.....#.#..", "....##.##.....", "..............", "..............", ".............."},  // CHIP
    {"..............", "..............", ".####...####..", "#....###....#.", "..............", "..####...####.", ".#....###....#", "..............", ".####...####..", "#....###....#.", "..............", "..............", ".............."},  // HAZE
    {"..............", "......###.....", "....##...#....", "..##......##..", ".#..........#.", "#............#", ".############.", "..............", "..#..#...#..#.", "....#..#...#..", "..#....#..#...", "..............", ".............."},  // CLOUD
    {"..............", "...########...", "..#..#..#..#..", ".#..#....#..#.", "##############", ".#...#..#...#.", "..#...##...#..", "...#..##..#...", "....#.##.#....", ".....####.....", "......##......", "..............", ".............."},  // GLASS
    {"..............", ".......####...", "..........#...", "##########....", "..............", "#############.", "..............", "########......", "........#.....", ".......#......", "..............", "..............", ".............."},  // AIR
};

void icon(SDL_Renderer* r, int type, int x, int y, Col c) {
    for (int j = 0; j < 13; j++)
        for (int i = 0; i < 14; i++)
            if (ICON[type][j][i] == '#') rect(r, x + i, y + j, 1, 1, c);
}

// the raver smiley for acid tracks
void smiley(SDL_Renderer* r, int x, int y) {
    static const char* px[13] = {
        "....YYYYYY....", "..YYYYYYYYYY..", ".YYYYYYYYYYYY.", ".YYYKYYYYKYYY.", "YYYYKYYYYKYYYY",
        "YYYYKYYYYKYYYY", "YYYYYYYYYYYYYY", "YYKYYYYYYYYKYY", "YYYKYYYYYYKYYY", ".YYYKYYYYKYYY.",
        ".YYYYKKKKYYYY.", "..YYYYYYYYYY..", "....YYYYYY...."};
    for (int j = 0; j < 13; j++)
        for (int i = 0; i < 14; i++) {
            char c = px[j][i];
            if (c == 'Y') rect(r, x + i, y + j, 1, 1, YEL);
            else if (c == 'K') rect(r, x + i, y + j, 1, 1, BG);
        }
}

// --- tracks: 8 rows, 16 large steps each

const int TR_Y0 = 38, TR_ROWH = 25, CELL_X0 = 128, CELL_W = 30, CELL_IW = 26, CELL_H = 19;
int cellX(int c) { return CELL_X0 + c * CELL_W + (c / 4) * 4; }

void drawTracks(SDL_Renderer* r, const Engine& e, const UIState& ui) {
    bool liveView = ui.editScene == e.live;
    for (int i = 0; i < NTRACKS; i++) {
        const Track& t = e.t[i];
        const TrackParams& p = e.scene[ui.editScene].tp[i];
        int type = engineType(p);
        int y = TR_Y0 + i * TR_ROWH;
        bool sel = i == ui.track;
        if (sel) rect(r, 12, y + 3, 3, CELL_H, ui.stepMode ? YEL : HI);
        char b[32];
        snprintf(b, sizeof b, "%d %s", i + 1, engineName(type));
        if (p.mute) {  // muted: number, name and picture struck through
            int x2 = text(r, 22, y + 4, b, DIM);
            icon(r, type, 107, y + 6, DIM);
            rect(r, 20, y + 12, std::max(x2, 121) - 18, 2, sel ? FG : MID);
        } else {
            text(r, 22, y + 4, b, sel ? HI : MID);
            int bob = t.meter > 0.04f && liveView ? 1 : 0;  // the picture hops while the track sounds
            if (type == E_ACID) smiley(r, 107, y + 6 - bob);
            else icon(r, type, 107, y + 6 - bob, sel ? FG : MID);
        }

        int len = seqLen(p), m = seqMode(p), dens = ival(p.seq[Q_DENS], 33);
        int pages = (len + 15) / 16;
        int page = 0;
        if (ui.stepMode && sel) page = ui.stepCursor / 16;
        else if (e.playing && liveView) page = t.cur / 16;
        page = std::min(page, pages - 1);
        for (int c = 0; c < 16; c++) {
            int s = page * 16 + c, x = cellX(c), cy = y + 3;
            if (s >= len) {
                rect(r, x + CELL_IW / 2 - 1, cy + CELL_H / 2 - 1, 2, 2, FAINT);
                continue;
            }
            bool g = m == M_EUCL ? euclid(s, len, std::min(dens, len), ival(p.seq[Q_ROT], 32) % len)
                                 : (liveView && t.histGate[s]);
            bool cur = e.playing && liveView && s == t.cur;
            bool locked = p.stepLocked(s);
            Col on = p.mute ? FAINT : (sel ? FG : MID);
            if (g) {
                float pitch = liveView ? t.histPitch[s] : 0.5f;
                int h = 6 + int(pitch * float(CELL_H - 6));
                rect(r, x, cy + CELL_H - h, CELL_IW, h, cur && !p.mute ? HI : on);
            }
            frame(r, x, cy, CELL_IW, CELL_H, cur && !p.mute ? HI : (g ? on : FAINT));
            if (p.mute) rect(r, x, cy + CELL_H / 2, CELL_IW, 1, DIM);  // a line through the muted row
            if (locked) {
                frame(r, x, cy, CELL_IW, CELL_H, YEL);
                rect(r, x, cy, CELL_IW, 3, YEL);
            }
            if (ui.stepMode && sel && s == ui.stepCursor) {
                frame(r, x - 2, cy - 2, CELL_IW + 4, CELL_H + 4, HI);
                frame(r, x - 3, cy - 3, CELL_IW + 6, CELL_H + 6, HI);
            }
        }
        if (pages > 1)
            for (int pg = 0; pg < pages; pg++) rect(r, 624, y + 6 + pg * 7, 3, 5, pg == page ? FG : FAINT);
    }
    rect(r, 12, TR_Y0 + NTRACKS * TR_ROWH + 2, 616, 1, FAINT);
}

// the amplitude envelope as a curve: attack, decay to sustain while the note is held, release
void drawEnvelope(SDL_Renderer* r, const Engine& e, const UIState& ui, const TrackParams& p, const float* env) {
    const int x0 = 12, w = 616, y0 = 400, h = 46;
    float t[5];
    envSeconds(e, p, env, t);
    float atk = 1.6f * t[0];                  // time the attack needs to reach the top
    float hold = std::max(t[4], atk + 0.02f);  // note held: attack, then decay towards sustain
    float rel = 5.f * t[3];
    // each phase gets a width by the square root of its length, so short and long both stay readable
    float wa = std::sqrt(atk), wh = std::sqrt(hold - atk), wr = std::sqrt(rel), sum = wa + wh + wr;
    int pa = int(float(w) * wa / sum), ph = int(float(w) * wh / sum);
    float relFrom = 0.f;
    {   // level at the moment the note is let go
        float tt = hold - atk;
        relFrom = t[2] + (1.f - t[2]) * std::exp(-tt / std::max(t[1], 0.0005f));
    }
    rect(r, x0, y0 + h, w, 1, FAINT);
    int prevY = y0 + h;
    for (int x = 0; x < w; x++) {
        float v;
        if (x < pa) {
            float tt = atk * float(x) / float(std::max(1, pa));
            v = std::min(1.f, 1.25f * (1.f - std::exp(-tt / std::max(t[0], 0.0005f))));
        } else if (x < pa + ph) {
            float tt = (hold - atk) * float(x - pa) / float(std::max(1, ph));
            v = t[2] + (1.f - t[2]) * std::exp(-tt / std::max(t[1], 0.0005f));
        } else {
            float tt = rel * float(x - pa - ph) / float(std::max(1, w - pa - ph));
            v = relFrom * std::exp(-tt / std::max(t[3], 0.0005f));
        }
        int y = y0 + h - int(v * float(h));
        rect(r, x0 + x, y + 2, 1, y0 + h - y - 2, FAINT);  // filled below the line
        int top = std::min(y, prevY), bot = std::max(y, prevY);
        rect(r, x0 + x, top, 1, bot - top + 2, FG);       // the line, 2 px, joined
        prevY = y;
    }
    // where the note is let go
    for (int yy = y0; yy < y0 + h; yy += 4) rect(r, x0 + pa + ph, yy, 1, 2, DIM);
    // the voice right now
    if (ui.editScene == e.live) {
        float lv = e.t[ui.track].v.env.v;
        if (lv > 0.001f) rect(r, x0 + w + 2, y0 + h - int(std::min(1.f, lv) * float(h)) - 1, 6, 3, HI);
    }
}

void drawParams(SDL_Renderer* r, const Engine& e, const UIState& ui) {
    const Track& t = e.t[ui.track];
    const TrackParams& p = e.scene[ui.editScene].tp[ui.track];
    bool liveView = ui.editScene == e.live;
    static const char* pages[PG_COUNT] = {"ENGINE", "SEQUENCE", "ENVELOPE", "LFO", "ARP", "EFFECTS", "MASTER"};
    int y = 246, x = 12;
    for (int pg = 0; pg < PG_COUNT; pg++) {
        bool on = pg == ui.page;
        int x2 = text(r, x, y, pages[pg], on ? HI : DIM);
        if (on) rect(r, x, y + 18, x2 - x, 2, FG);
        x = x2 + 16;
    }
    char b[32];
    if (ui.stepMode) snprintf(b, sizeof b, "STEP %d/%d", ui.stepCursor + 1, seqLen(p));
    else if (ui.page == PG_MASTER) snprintf(b, sizeof b, "GLOBAL");
    else snprintf(b, sizeof b, "%d %s", ui.track + 1, engineName(engineType(p)));
    textRight(r, 628, y, b, ui.stepMode ? YEL : MID);

    // screen columns, left to right; the right pair matches where R2 and R1 sit on the device
    static const char* colName[4] = {"L1", "L2", "R2", "R1"};
    const int cw = 154, top = 274;
    int lockStep = ui.stepMode ? ui.stepCursor : t.cur;
    for (int c = 0; c < 4; c++) {
        int cx = 12 + c * cw + (c >= 2 ? 8 : 0);
        bool act = ui.activeCol == c;
        text(r, cx, top, colName[c], act ? HI : DIM);
        for (int a = 0; a < 2; a++) {
            int idx = c * 2 + a;
            const char* label = paramLabel(p, ui.page, idx);
            if (!*label) continue;
            int py = top + 22 + a * 54;
            float base = paramValue(e, ui.editScene, ui.track, ui.page, idx);
            int li = lockIndex(ui.page, idx);
            float lockv = li >= 0 ? p.lock[lockStep][li] : NO_LOCK;
            float shown = lockv >= 0.f ? lockv : base;
            bool dimmed = ui.stepMode && li < 0;  // in step edit only lockable values change per step
            text(r, cx, py, a == 0 ? "^v" : "<>", act ? MID : FAINT);
            text(r, cx + 24, py, label, dimmed ? DIM : (act ? HI : MID));
            textRight(r, cx + cw - 16, py + 18, paramText(e, ui.editScene, p, ui.page, idx, shown),
                      lockv >= 0.f ? YEL : (dimmed ? DIM : (act ? FG : MID)));
            int bw = cw - 16, by = py + 40;
            rect(r, cx, by, bw, 2, FAINT);
            int steps = paramSteps(p, ui.page, idx);
            Col bar = lockv >= 0.f ? YEL : (act ? HI : MID);
            if (steps > 0 && steps <= 16) {
                int seg = bw / steps;
                for (int k = 0; k < steps; k++)
                    rect(r, cx + k * seg, by, std::max(1, seg - 2), 2, k == ival(shown, steps) ? bar : FAINT);
            } else if (ui.page == PG_LFO && idx % 4 == 1) {  // bipolar depth: grow from the middle
                int mid = cx + bw / 2, w = int(float(bw) * (shown - 0.5f));
                rect(r, w >= 0 ? mid : mid + w, by, std::max(1, std::abs(w)), 2, bar);
                rect(r, mid, by - 2, 1, 6, DIM);
            } else {
                rect(r, cx, by, int(float(bw) * shown), 2, bar);
            }
            if (li >= 0 && liveView && !ui.stepMode) {  // effective value: LFOs and evolution
                float ev = t.eff[li];
                if (std::fabs(ev - shown) > 0.01f) rect(r, cx + int(float(bw) * ev) - 1, by - 3, 2, 8, HI);
            }
        }
    }
    if (ui.page == PG_ENV) {  // curve of what is shown: base values, or this step's locks in step edit
        float env[8];
        for (int k = 0; k < 8; k++) {
            float l = p.lock[lockStep][8 + k];
            env[k] = (ui.stepMode || ui.lockHeld) && l >= 0.f ? l : p.env[k];
        }
        drawEnvelope(r, e, ui, p, env);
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
    if (ui.scatterHeld)
        hint = std::string("SCATTER ") + scatterName(e.scatterType) + ":  ^ STUTTER  > REVERSE  v SLOW  < SHUFFLE";
    else if (ui.stepMode) hint = "STEP EDIT  <> STEP  ^v PAGE  SHOULDER+DPAD LOCK  B CLEAR STEP  A DONE";
    else if (ui.selectHeld) hint = "SEL+ ^v TEMPO  <> SCENE  A SOLO/LAUNCH  B CLR LOCKS  Y WILD  L1 COPY";
    else if (ui.lockHeld) hint = "LOCK: TURN A PARAMETER TO LOCK IT ON THE PLAYING STEPS";
    else if (e.glitch) hint = "GLITCH: DPAD SETS LENGTH  ^ 1/16  > 1/32  < 1/8  v 1/4";
    else if (ui.editScene != e.live) hint = "EDITING THE OTHER SCENE  SELECT+A LAUNCHES IT AT THE NEXT BAR";
    else hint = "SHOULDER+DPAD EDIT  A STEPS  B LOCK  X GLITCH  Y IMPULSE/SCATTER";
    footer(r, ui, hint);
}
