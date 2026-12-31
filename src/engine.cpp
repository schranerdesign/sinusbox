#include "engine.h"

#include <cstdio>
#include <cstring>

// ---------------------------------------------------------------- tables

static const float RATE_MUL[8] = {0.5f, 2.f / 3.f, 1.f, 4.f / 3.f, 2.f, 4.f, 8.f, 16.f};
static const char* RATE_NAME[8] = {"1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4", "1/2", "1/1"};
static const char* MODE_NAME[M_COUNT] = {"EUCLID", "TURING", "LOGIC", "CHAOS", "CARTES"};
static const char* OP_NAME[5] = {"AND", "OR", "XOR", "NAND", "A-B"};
static const char* PATH_NAME[4] = {"FORWARD", "PINGPONG", "DIAGONAL", "DRUNK"};
static const float DTIME_MUL[6] = {1, 2, 3, 4, 6, 8};
static const char* DTIME_NAME[6] = {"1/16", "1/8", "3/16", "1/4", "3/8", "1/2"};
static const char* SCALE_NAME[6] = {"MINOR", "DORIAN", "PHRYG", "MAJOR", "PENTA", "CHROM"};
static const int SCALES[6][12] = {
    {0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10}, {0, 1, 3, 5, 7, 8, 10},
    {0, 2, 4, 5, 7, 9, 11}, {0, 3, 5, 7, 10},       {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}};
static const int SCALE_LEN[6] = {7, 7, 7, 7, 5, 12};
static const char* NOTE_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char* CHORD_NAME[7] = {"OFF", "MIN7", "MIN9", "MIN11", "SUS4", "MINOR", "FIFTH"};
static const int CHORDS[7][4] = {{0, 0, 0, 0},  {0, 3, 7, 10}, {0, 3, 10, 14}, {0, 7, 10, 17},
                                 {0, 5, 7, 12}, {0, 3, 7, 12}, {0, 7, 12, 19}};
static const float FM_RATIO[8] = {0.5f, 1.f, 1.414f, 2.f, 2.5f, 3.f, 3.5f, 7.f};
static const char* FM_RATIO_NAME[8] = {"0.5", "1", "1.41", "2", "2.5", "3", "3.5", "7"};
static const char* TYPE_NAME[E_COUNT] = {"KICK", "METAL", "PERC", "VA", "FM", "WTABLE", "PLUCK", "CHIP"};
static const char* TRACK_NAME[NTRACKS] = {"BASS", "KICK", "HAT", "PERC", "CHORD", "CHORD"};
static const float TRACK_BASE[NTRACKS] = {36.f, 48.f, 60.f, 60.f, 48.f, 60.f};  // melodic types
static const float DRUM_BASE[3] = {31.f, 56.f, 50.f};
static const float TYPE_GAIN[E_COUNT] = {0.95f, 0.30f, 0.45f, 0.55f, 0.36f, 0.42f, 2.2f, 0.10f};
static const float LFO_DIV[10] = {128, 64, 32, 16, 8, 4, 2, 1, 0.5f, 0.25f};  // in 16ths
static const char* LFO_DIV_NAME[10] = {"8 BAR", "4 BAR", "2 BAR", "1 BAR", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64"};
static const char* LFO_SHAPE_NAME[6] = {"SINE", "TRI", "SAW", "SQUARE", "S+H", "DRIFT"};
static const int LFO_DEST[10] = {S_CUTOFF, S_RESO, S_TIMBRE, S_CHAR, S_DRIVE, S_TUNE, 8 + V_VOL, 8 + V_DEC, LK_DLY, LK_REV};
static const char* LFO_DEST_NAME[10] = {"CUTOFF", "RESO", "TIMBRE", "CHAR", "DRIVE", "TUNE", "VOLUME", "DECAY", "DELAY", "REVERB"};
static const int FX_PAGE_MAP[8] = {-1, -1, F_DTIME, F_DFDBK, F_DTONE, F_RSIZE, F_RDAMP, F_CRUSH};
static const int MASTER_PAGE_MAP[8] = {-2, F_SWING, F_SCALE, F_ROOT, F_LEVEL, -1, -1, -1};  // -2: tempo

// 8 single-cycle frames, from sine to grit; positions morph between neighbours.
static constexpr int WT_N = 2048, WT_FRAMES = 8;
static float WT[WT_FRAMES][WT_N];

static void buildWavetable() {
    static bool built = false;
    if (built) return;
    built = true;
    for (int f = 0; f < WT_FRAMES; f++) {
        float peak = 0.f;
        for (int i = 0; i < WT_N; i++) {
            double ph = double(i) / WT_N, v = 0.0;
            for (int h = 1; h <= 40; h++) {
                double a = 0.0, phase = 0.0;
                switch (f) {
                    case 0: a = h == 1 ? 1.0 : 0.0; break;
                    case 1: a = h == 1 ? 1.0 : h == 2 ? 0.5 : h == 3 ? 0.22 : 0.0; break;
                    case 2: a = (h % 2) ? ((h / 2) % 2 ? -1.0 : 1.0) / double(h * h) : 0.0; break;
                    case 3: a = (1.0 + 2.0 * std::exp(-(h - 3.0) * (h - 3.0) / 2.0) + 1.5 * std::exp(-(h - 8.0) * (h - 8.0) / 4.0)) / h; break;
                    case 4: a = 1.0 / h; break;
                    case 5: a = (h % 2) ? 1.0 / h : 0.0; break;
                    case 6: { int r = int(std::lround(std::sqrt(double(h)))); a = r * r == h ? 1.0 / std::sqrt(double(h)) : 0.0; break; }
                    default: a = 1.0 / std::sqrt(double(h)); phase = double(hash32(uint32_t(h) * 77u) % 1000) / 1000.0; break;
                }
                if (a != 0.0) v += a * std::sin(TAU * (ph * h + phase));
            }
            WT[f][i] = float(v);
            peak = std::max(peak, std::fabs(float(v)));
        }
        for (float& x : WT[f]) x /= peak;
    }
}

static inline float wtRead(float pos, float ph) {
    float fp = clamp01(pos) * float(WT_FRAMES - 1);
    int f0 = std::min(int(fp), WT_FRAMES - 2);
    float ff = fp - float(f0);
    float ip = ph * float(WT_N);
    int i0 = int(ip) & (WT_N - 1), i1 = (i0 + 1) & (WT_N - 1);
    float fr = ip - std::floor(ip);
    float a = WT[f0][i0] + (WT[f0][i1] - WT[f0][i0]) * fr;
    float b = WT[f0 + 1][i0] + (WT[f0 + 1][i1] - WT[f0 + 1][i0]) * fr;
    return a + (b - a) * ff;
}

// ---------------------------------------------------------------- helpers

int ival(float v, int steps) {
    int r = int(std::lround(v * float(steps - 1)));
    return r < 0 ? 0 : (r > steps - 1 ? steps - 1 : r);
}
int seqMode(const TrackParams& p) { return ival(p.seq[Q_MODE], M_COUNT); }
int seqLen(const TrackParams& p) { return ival(p.seq[Q_LEN], 32) + 1; }
int engineType(const TrackParams& p) { return ival(p.snd[S_TYPE], E_COUNT); }
const char* trackName(int i) { return TRACK_NAME[i]; }
const char* engineName(int type) { return TYPE_NAME[type]; }
const char* modeName(int m) { return MODE_NAME[m]; }
const char* scaleName(const Engine& e, int sc) { return SCALE_NAME[ival(e.scene[sc].fx[F_SCALE], 6)]; }
const char* rootName(const Engine& e, int sc) { return NOTE_NAME[ival(e.scene[sc].fx[F_ROOT], 12)]; }

bool euclid(int i, int len, int hits, int rot) {
    if (hits <= 0 || len <= 0) return false;
    int j = (i + rot) % len;
    return (j * hits) % len < hits;
}

static int snapToScale(int semi, int scale) {
    int oct = semi / 12, rem = semi % 12, best = 0;
    for (int k = 0; k < SCALE_LEN[scale]; k++)
        if (SCALES[scale][k] <= rem) best = SCALES[scale][k];
    return oct * 12 + best;
}

static float cutoffHz(float v) { return 20.f * std::pow(1000.f, v); }
static float atkSec(float v) { return 0.001f * std::pow(2000.f, v); }
static float decSec(float v) { return 0.005f * std::pow(800.f, v); }
static float gateSteps(float v) { return 0.05f * std::pow(80.f, v); }
static float steps(int value, int n) { return float(value) / float(n - 1); }

int lockIndex(int page, int idx) {
    if (page == PG_ENGINE) return idx == S_TYPE ? -1 : idx;
    if (page == PG_ENV) return 8 + idx;
    if (page == PG_FX && idx < 2) return LK_DLY + idx;
    return -1;
}

// ---------------------------------------------------------------- metadata

int paramSteps(const TrackParams& p, int page, int i) {
    int type = engineType(p);
    switch (page) {
        case PG_ENGINE:
            if (i == S_TYPE) return E_COUNT;
            if (i == S_TUNE) return 49;
            if (i == S_CHAR && type == E_FM) return 8;
            if (i == S_AUX && !isDrum(type)) return 7;
            return 0;
        case PG_SEQ: {
            int m = seqMode(p);
            switch (i) {
                case Q_MODE: return M_COUNT;
                case Q_LEN: return 32;
                case Q_DENS: return 33;
                case Q_ROT: return m == M_EUCL ? 32 : m == M_LOGIC ? 33 : m == M_CART ? 4 : 0;
                case Q_MUT: return m == M_LOGIC ? 5 : m == M_CART ? 8 : 0;
                case Q_RANGE: return 25;
                case Q_RATE: return 8;
            }
            return 0;
        }
        case PG_LFO:
            switch (i % 4) {
                case 0: return 10;
                case 2: return 10;
                case 3: return 6;
            }
            return 0;
        case PG_FX:
            return i == 2 ? 6 : 0;
        case PG_MASTER:
            return i == 2 ? 6 : i == 3 ? 12 : 0;
    }
    return 0;
}

const char* paramLabel(const TrackParams& p, int page, int i) {
    static const char* timbre[E_COUNT] = {"PUNCH", "NOISE", "NOISE", "WAVE", "INDEX", "WAVE", "BRIGHT", "DUTY"};
    static const char* chr[E_COUNT] = {"SWEEP", "SPREAD", "SWEEP", "F.ENV", "RATIO", "W.ENV", "RING", "ARP"};
    static const char* env[8] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE", "GATE", "VOLUME", "EVOLVE", "SPEED"};
    static const char* lfo[8] = {"RATE 1", "DEPTH 1", "DEST 1", "SHAPE 1", "RATE 2", "DEPTH 2", "DEST 2", "SHAPE 2"};
    static const char* fx[8] = {"DELAY", "REVERB", "D.TIME", "D.FDBK", "D.TONE", "R.SIZE", "R.DAMP", "CRUSH"};
    static const char* mst[8] = {"TEMPO", "SWING", "SCALE", "ROOT", "LEVEL", "", "", ""};
    int type = engineType(p);
    switch (page) {
        case PG_ENGINE:
            switch (i) {
                case S_TYPE: return "ENGINE";
                case S_TUNE: return "TUNE";
                case S_CUTOFF: return "CUTOFF";
                case S_RESO: return "RESO";
                case S_TIMBRE: return timbre[type];
                case S_CHAR: return chr[type];
                case S_DRIVE: return "DRIVE";
                case S_AUX: return isDrum(type) ? "CRUSH" : "CHORD";
            }
            return "";
        case PG_SEQ: {
            int m = seqMode(p);
            switch (i) {
                case Q_MODE: return "MODE";
                case Q_LEN: return "LENGTH";
                case Q_DENS: return m == M_EUCL ? "HITS" : m == M_LOGIC ? "HITS A" : "DENS";
                case Q_ROT:
                    return m == M_EUCL ? "ROTATE" : m == M_LOGIC ? "HITS B" : m == M_TURING ? "OCTAVE" : m == M_CART ? "PATH" : "SEED";
                case Q_MUT: return m == M_LOGIC ? "LOGIC" : m == M_CHAOS ? "CHAOS" : m == M_CART ? "Y EVERY" : "MUTATE";
                case Q_RATCH: return "RATCHET";
                case Q_RANGE: return "RANGE";
                case Q_RATE: return "RATE";
            }
            return "";
        }
        case PG_ENV: return env[i];
        case PG_LFO: return lfo[i];
        case PG_FX: return fx[i];
        case PG_MASTER: return mst[i];
    }
    return "";
}

static std::string pct(float v) { char b[16]; snprintf(b, sizeof b, "%d%%", int(std::lround(v * 100.f))); return b; }
static std::string secs(float s) {
    char b[16];
    if (s < 1.f) snprintf(b, sizeof b, "%dMS", int(std::lround(s * 1000.f)));
    else snprintf(b, sizeof b, "%.2fS", double(s));
    return b;
}

std::string paramText(const Engine& e, int sc, const TrackParams& p, int page, int i, float v) {
    char b[24];
    int n = paramSteps(p, page, i), type = engineType(p);
    switch (page) {
        case PG_ENGINE:
            switch (i) {
                case S_TYPE: return TYPE_NAME[ival(v, n)];
                case S_TUNE: snprintf(b, sizeof b, "%+d", ival(v, n) - 24); return b;
                case S_CUTOFF: {
                    float hz = cutoffHz(v);
                    if (hz < 1000.f) snprintf(b, sizeof b, "%dHZ", int(hz));
                    else snprintf(b, sizeof b, "%.1fK", double(hz / 1000.f));
                    return b;
                }
                case S_TIMBRE:
                    if (type == E_CHIP) return pct(0.06f + 0.44f * v);
                    return pct(v);
                case S_CHAR:
                    if (type == E_FM) return FM_RATIO_NAME[ival(v, n)];
                    if (type == E_CHIP) {
                        if (v < 0.05f) return "OFF";
                        snprintf(b, sizeof b, "%dHZ", int(8.f + v * 42.f));
                        return b;
                    }
                    return pct(v);
                case S_AUX:
                    if (!isDrum(type)) return CHORD_NAME[ival(v, n)];
                    return pct(v);
            }
            return pct(v);
        case PG_SEQ: {
            int m = seqMode(p), len = seqLen(p);
            switch (i) {
                case Q_MODE: return MODE_NAME[ival(v, n)];
                case Q_LEN: snprintf(b, sizeof b, "%d", ival(v, n) + 1); return b;
                case Q_DENS:
                    if (m == M_EUCL || m == M_LOGIC) { snprintf(b, sizeof b, "%d", std::min(ival(v, n), len)); return b; }
                    return pct(float(ival(v, n)) / 32.f);
                case Q_ROT:
                    if (m == M_EUCL) { snprintf(b, sizeof b, "%d", ival(v, n) % len); return b; }
                    if (m == M_LOGIC) { snprintf(b, sizeof b, "%d", std::min(ival(v, n), std::max(1, len - 1))); return b; }
                    if (m == M_CART) return PATH_NAME[ival(v, n)];
                    return pct(v);
                case Q_MUT:
                    if (m == M_LOGIC) return OP_NAME[ival(v, n)];
                    if (m == M_CHAOS) { snprintf(b, sizeof b, "%.2f", double(3.4f + 0.6f * v)); return b; }
                    if (m == M_CART) { snprintf(b, sizeof b, "%d", ival(v, n) + 1); return b; }
                    return pct(v);
                case Q_RANGE: snprintf(b, sizeof b, "%dST", ival(v, n)); return b;
                case Q_RATE: return RATE_NAME[ival(v, n)];
            }
            return pct(v);
        }
        case PG_ENV:
            switch (i) {
                case V_ATK: return secs(atkSec(v));
                case V_DEC: case V_REL: return secs(decSec(v));
                case V_GATE: snprintf(b, sizeof b, "%.2f", double(gateSteps(v))); return b;
            }
            return pct(v);
        case PG_LFO:
            switch (i % 4) {
                case 0: return LFO_DIV_NAME[ival(v, n)];
                case 1: snprintf(b, sizeof b, "%+d%%", int(std::lround((v - 0.5f) * 200.f))); return b;
                case 2: return LFO_DEST_NAME[ival(v, n)];
                default: return LFO_SHAPE_NAME[ival(v, n)];
            }
        case PG_FX:
            switch (i) {
                case 2: return DTIME_NAME[ival(v, n)];
                case 3: return pct(v * 1.1f);
            }
            return pct(v);
        case PG_MASTER:
            switch (i) {
                case 0: snprintf(b, sizeof b, "%.1f", double(e.bpm)); return b;
                case 1: return pct(0.5f + 0.25f * v);
                case 2: return SCALE_NAME[ival(v, n)];
                case 3: return NOTE_NAME[ival(v, n)];
                case 4: return pct(v);
            }
            return "";
    }
    (void)sc;
    return "";
}

// Pointer to the stored value behind a page slot (nullptr: tempo or empty slot).
static float* paramRef(Engine& e, int sc, int track, int page, int i) {
    TrackParams& p = e.scene[sc].tp[track];
    switch (page) {
        case PG_ENGINE: return &p.snd[i];
        case PG_SEQ: return &p.seq[i];
        case PG_ENV: return &p.env[i];
        case PG_LFO: return &p.lfo[i];
        case PG_FX: return i < 2 ? &p.send[i] : &e.scene[sc].fx[FX_PAGE_MAP[i]];
        case PG_MASTER: return MASTER_PAGE_MAP[i] >= 0 ? &e.scene[sc].fx[MASTER_PAGE_MAP[i]] : nullptr;
    }
    return nullptr;
}

float paramValue(const Engine& e, int sc, int track, int page, int i) {
    if (page == PG_MASTER && i == 0) return (e.bpm - 40.f) / 200.f;
    float* r = paramRef(const_cast<Engine&>(e), sc, track, page, i);
    return r ? *r : 0.f;
}

// ---------------------------------------------------------------- setup

void Engine::init() {
    buildWavetable();
    dl.init(17); dr.init(17);
    gL.init(17); gR.init(17);
    rev.init();
    for (int i = 0; i < NTRACKS; i++) t[i].rng.s = 0x1234567u * uint32_t(i + 1) + 99u;
}

static void setv(float* a, std::initializer_list<float> v) { int i = 0; for (float x : v) a[i++] = x; }

// The example song: a spherical, melancholic lo-fi carpet at 96 BPM in D minor.
// Scene B lifts it a little: busier bass and drums, wider chords.
void Engine::defaults() {
    bpm = 96.f;
    live = 0;
    queued = -1;
    Scene& A = scene[0];
    //          DTIME        FDBK   TONE   SIZE   DAMP   CRUSH  SWING  SCALE ROOT          LEVEL
    setv(A.fx, {steps(4, 6), 0.50f, 0.30f, 0.86f, 0.55f, 0.12f, 0.32f, 0.f, steps(2, 12), 0.80f});

    struct Def {
        int type;
        std::initializer_list<float> snd, seq, env, lfo;
        float dly, rev;
        uint32_t reg;
    };
    //          TYPE             TUNE  CUT    RESO   TIMBRE CHAR   DRIVE  AUX
    //          MODE             LEN            DENS          ROT/..        MUT    RATCH  RANGE          RATE
    //          ATK    DEC    SUS    REL    GATE   VOL    EVO    SPEED
    //          RATE1           DEPTH1 DEST1          SHAPE1      RATE2          DEPTH2 DEST2          SHAPE2
    const Def defs[NTRACKS] = {
        {E_VA, {steps(E_VA, 8), 0.5f, 0.27f, 0.25f, 0.12f, 0.25f, 0.20f, 0.f},
         {steps(M_TURING, 5), steps(15, 32), steps(9, 33), 0.f, 0.15f, 0.f, steps(7, 25), steps(4, 8)},
         {0.15f, 0.60f, 0.55f, 0.50f, 0.75f, 0.70f, 0.25f, 0.15f},
         {steps(2, 10), 0.60f, steps(0, 10), steps(0, 6), steps(3, 10), 0.5f, steps(2, 10), steps(0, 6)}, 0.05f, 0.12f, 0x9D2Bu},
        {E_KICK, {steps(E_KICK, 8), 0.5f, 0.55f, 0.10f, 0.30f, 0.30f, 0.15f, 0.25f},
         {steps(M_EUCL, 5), steps(15, 32), steps(3, 33), 0.f, 0.f, 0.f, 0.f, steps(2, 8)},
         {0.f, 0.50f, 0.f, 0.35f, 0.30f, 0.75f, 0.05f, 0.20f},
         {steps(3, 10), 0.5f, steps(0, 10), steps(0, 6), steps(3, 10), 0.5f, steps(0, 10), steps(0, 6)}, 0.f, 0.06f, 0xACE1u},
        {E_METAL, {steps(E_METAL, 8), 0.5f, 0.80f, 0.25f, 0.70f, 0.40f, 0.05f, 0.40f},
         {steps(M_TURING, 5), steps(15, 32), steps(14, 33), 0.f, 0.20f, 0.10f, steps(3, 25), steps(2, 8)},
         {0.f, 0.18f, 0.f, 0.12f, 0.06f, 0.32f, 0.40f, 0.40f},
         {steps(3, 10), 0.625f, steps(7, 10), steps(1, 6), steps(3, 10), 0.5f, steps(0, 10), steps(0, 6)}, 0.08f, 0.14f, 0x5A3Cu},
        {E_PERC, {steps(E_PERC, 8), steps(28, 49), 0.60f, 0.45f, 0.35f, 0.25f, 0.10f, 0.30f},
         {steps(M_CART, 5), steps(15, 32), steps(9, 33), steps(3, 4), steps(2, 8), 0.05f, steps(5, 25), steps(2, 8)},
         {0.f, 0.30f, 0.f, 0.25f, 0.10f, 0.42f, 0.35f, 0.30f},
         {steps(3, 10), 0.5f, steps(0, 10), steps(0, 6), steps(3, 10), 0.5f, steps(0, 10), steps(0, 6)}, 0.35f, 0.40f, 0x7777u},
        {E_WAVE, {steps(E_WAVE, 8), 0.5f, 0.40f, 0.15f, 0.35f, 0.20f, 0.08f, steps(2, 7)},
         {steps(M_EUCL, 5), steps(31, 32), steps(3, 33), 0.f, 0.05f, 0.f, steps(5, 25), steps(4, 8)},
         {0.78f, 0.85f, 0.70f, 0.85f, 1.00f, 0.72f, 0.45f, 0.10f},
         {steps(1, 10), 0.65f, steps(0, 10), steps(0, 6), steps(0, 10), 0.70f, steps(2, 10), steps(5, 6)}, 0.30f, 0.75f, 0x1F0Fu},
        {E_FM, {steps(E_FM, 8), 0.5f, 0.50f, 0.10f, 0.35f, steps(1, 8), 0.15f, steps(1, 7)},
         {steps(M_TURING, 5), steps(15, 32), steps(7, 33), 0.10f, 0.08f, 0.f, steps(7, 25), steps(4, 8)},
         {0.10f, 0.62f, 0.25f, 0.60f, 0.50f, 0.52f, 0.40f, 0.20f},
         {steps(3, 10), 0.56f, steps(5, 10), steps(5, 6), steps(3, 10), 0.5f, steps(0, 10), steps(0, 6)}, 0.50f, 0.55f, 0x3C3Cu},
    };
    for (int i = 0; i < NTRACKS; i++) {
        TrackParams& p = A.tp[i];
        const Def& d = defs[i];
        setv(p.snd, d.snd);
        setv(p.seq, d.seq);
        setv(p.env, d.env);
        setv(p.lfo, d.lfo);
        p.send[0] = d.dly;
        p.send[1] = d.rev;
        p.mute = false;
        p.clearLocks();
        t[i].reg = d.reg;
        t[i].cartSeed = d.reg * 2654435761u;
    }

    Scene& B = scene[1];
    B = A;
    B.tp[0].seq[Q_DENS] = steps(13, 33);
    B.tp[0].seq[Q_RANGE] = steps(10, 25);
    B.tp[0].snd[S_CUTOFF] = 0.33f;
    B.tp[1].seq[Q_DENS] = steps(4, 33);
    B.tp[2].seq[Q_DENS] = steps(18, 33);
    B.tp[2].seq[Q_RATCH] = 0.2f;
    B.tp[3].seq[Q_ROT] = steps(2, 4);
    B.tp[4].snd[S_AUX] = steps(3, 7);
    B.tp[4].snd[S_CUTOFF] = 0.48f;
    B.tp[5].snd[S_AUX] = steps(4, 7);
    B.tp[5].seq[Q_DENS] = steps(9, 33);
    B.fx[F_DFDBK] = 0.58f;

    for (int i = 0; i < NTRACKS; i++) computeEff(i);
}

void Engine::setPlaying(bool p) {
    if (p && !playing) {
        now = 0.0;
        lastBar = -1;
        for (auto& tr : t) { tr.count = 0; tr.next = 0.0; tr.ratchLeft = 0; }
    }
    if (!p)
        for (auto& tr : t) { tr.v.env.off(); tr.ratchLeft = 0; }
    playing = p;
}

void Engine::launch(int sc) {
    if (!playing) { live = sc; queued = -1; return; }
    queued = sc == live ? -1 : sc;
}

// ---------------------------------------------------------------- editing

void Engine::edit(int sc, int ti, int page, int idx, int sign, float accel, bool lock) {
    if (page == PG_MASTER && idx == 0) {
        bpm = std::max(40.f, std::min(240.f, bpm + float(sign) * (accel > 1.f ? 2.f : 1.f)));
        return;
    }
    float* ref = paramRef(*this, sc, ti, page, idx);
    if (!ref) return;
    TrackParams& p = scene[sc].tp[ti];
    int n = paramSteps(p, page, idx);
    float delta = n ? float(sign) / float(n - 1) : float(sign) * 0.01f * accel;
    int li = lockIndex(page, idx);
    if (lock && li >= 0) {
        float& l = p.lock[t[ti].cur][li];
        float v = clamp01((l >= 0.f ? l : *ref) + delta);
        if (n) v = float(ival(v, n)) / float(n - 1);
        l = v;
        return;
    }
    float v = clamp01(*ref + delta);
    if (n) v = float(ival(v, n)) / float(n - 1);
    *ref = v;
}

// A nudge: new register content, plus small moves on sound and sequence.
// "wild" throws the track much further.
void Engine::impulse(int sc, int ti, bool wild) {
    TrackParams& p = scene[sc].tp[ti];
    Track& tr = t[ti];
    tr.reg = rng.next() | 1u;
    tr.cartSeed = rng.next();
    tr.chaosX = 0.1f + 0.8f * rng.uni();
    float amt = wild ? 0.45f : 0.12f;
    int type = engineType(p);
    const int idx[4] = {S_TIMBRE, S_CUTOFF, S_RESO, S_DRIVE};
    for (int k : idx) p.snd[k] = clamp01(p.snd[k] + rng.bi() * amt);
    if (type != E_FM) p.snd[S_CHAR] = clamp01(p.snd[S_CHAR] + rng.bi() * amt);
    int m = seqMode(p), len = seqLen(p);
    if (m == M_EUCL) p.seq[Q_ROT] = steps(int(rng.next() % uint32_t(len)), 32);
    if (m == M_CHAOS) p.seq[Q_ROT] = rng.uni();
    if (wild) {
        p.seq[Q_MODE] = steps(int(rng.next() % M_COUNT), M_COUNT);
        p.seq[Q_DENS] = steps(2 + int(rng.next() % 9), 33);
        p.seq[Q_MUT] = rng.uni() * 0.5f;
        if (!isDrum(type)) p.snd[S_AUX] = steps(int(rng.next() % 7), 7);
        if (type == E_FM) p.snd[S_CHAR] = rng.uni();
    }
}

// ---------------------------------------------------------------- sequencing

static float lfoShape(int shape, double phase, uint32_t seed) {
    double f = phase - std::floor(phase);
    switch (shape) {
        case 0: return float(std::sin(TAU * f));
        case 1: return float(f < 0.5 ? 4.0 * f - 1.0 : 3.0 - 4.0 * f);
        case 2: return float(2.0 * f - 1.0);
        case 3: return f < 0.5 ? 1.f : -1.f;
        case 4: return float(hash32(uint32_t(int64_t(std::floor(phase))) ^ seed) >> 8) / 8388608.f - 1.f;
        default: {
            int64_t k = int64_t(std::floor(phase));
            float a = float(hash32(uint32_t(k) ^ seed) >> 8) / 8388608.f - 1.f;
            float b = float(hash32(uint32_t(k + 1) ^ seed) >> 8) / 8388608.f - 1.f;
            float s = float(0.5 - 0.5 * std::cos(PI * f));
            return a + (b - a) * s;
        }
    }
}

void Engine::computeEff(int i) {
    Track& tr = t[i];
    const TrackParams& p = scene[live].tp[i];
    const float* row = p.lock[tr.cur];
    for (int k = 0; k < NLOCK; k++) {
        float base = k < 8 ? p.snd[k] : k < 16 ? p.env[k - 8] : p.send[k - 16];
        tr.eff[k] = row[k] >= 0.f && k != S_TYPE ? row[k] : base;
    }
    float e = p.env[V_EVO];
    int type = engineType(p);
    tr.eff[S_TIMBRE] = clamp01(tr.eff[S_TIMBRE] + e * 0.25f * tr.evoCur[0]);
    tr.eff[S_CUTOFF] = clamp01(tr.eff[S_CUTOFF] + e * 0.30f * tr.evoCur[1]);
    if (type == E_FM) tr.eff[8 + V_DEC] = clamp01(tr.eff[8 + V_DEC] + e * 0.2f * tr.evoCur[2]);
    else tr.eff[S_CHAR] = clamp01(tr.eff[S_CHAR] + e * 0.2f * tr.evoCur[2]);

    double pos16 = now / samplesPer16();
    for (int l = 0; l < 2; l++) {
        const float* L = p.lfo + l * 4;
        float depth = (L[1] - 0.5f) * 2.f;
        if (std::fabs(depth) < 0.005f) { tr.lfoOut[l] = 0.f; continue; }
        double phase = pos16 / LFO_DIV[ival(L[0], 10)];
        float v = lfoShape(ival(L[3], 6), phase, uint32_t(i * 2 + l) * 0x9E3779B9u);
        tr.lfoOut[l] = v;
        int dest = LFO_DEST[ival(L[2], 10)];
        float amt = depth * v * 0.5f * (dest == S_TUNE ? 0.1f : 1.f);
        tr.eff[dest] = clamp01(tr.eff[dest] + amt);
    }
}

void Engine::evolveSeq(int i) {
    Track& tr = t[i];
    TrackParams& p = scene[live].tp[i];
    float e = p.env[V_EVO];
    if (tr.rng.uni() >= e * 0.5f) return;
    int m = seqMode(p), len = seqLen(p);
    float s = tr.rng.uni() < 0.5f ? -1.f : 1.f;
    int what = int(tr.rng.next() % 3);
    auto bumpDens = [&] {
        int d = ival(p.seq[Q_DENS], 33) + int(s);
        d = std::max(1, std::min(d, std::max(1, m == M_EUCL || m == M_LOGIC ? len - 1 : 28)));
        p.seq[Q_DENS] = steps(d, 33);
    };
    switch (m) {
        case M_EUCL:
            if (what == 0) bumpDens();
            else p.seq[Q_ROT] = steps((ival(p.seq[Q_ROT], 32) + (s > 0 ? 1 : len - 1)) % len, 32);
            break;
        case M_TURING:
            if (what == 0) bumpDens();
            else p.seq[Q_MUT] = clamp01(p.seq[Q_MUT] + s * 0.04f);
            break;
        case M_LOGIC:
            if (what == 0) bumpDens();
            else if (what == 1) p.seq[Q_ROT] = clamp01(p.seq[Q_ROT] + s / 32.f);
            else p.seq[Q_MUT] = steps(int(tr.rng.next() % 5), 5);
            break;
        case M_CHAOS:
            if (what == 0) bumpDens();
            else p.seq[Q_ROT] = clamp01(p.seq[Q_ROT] + s * 0.03f);
            break;
        case M_CART:
            if (what == 0) bumpDens();
            else if (what == 1) p.seq[Q_ROT] = steps(int(tr.rng.next() % 4), 4);
            else tr.cartSeed ^= 1u << (tr.rng.next() % 16);  // one cell changes
            break;
    }
}

void Engine::stepTrack(int ti, double when) {
    Track& tr = t[ti];
    const TrackParams& p = scene[live].tp[ti];
    const float* fx = scene[live].fx;
    int len = seqLen(p), m = seqMode(p);
    int i = int(tr.count % uint64_t(len));
    if (i == 0 && tr.count > 0) evolveSeq(ti);
    tr.cur = i;

    uint32_t mask = len >= 32 ? 0xFFFFFFFFu : ((1u << len) - 1u);
    float mut = (m == M_EUCL || m == M_TURING) ? p.seq[Q_MUT] : 0.f;
    uint32_t bit = (tr.reg >> (len - 1)) & 1u;
    if (tr.rng.uni() < mut * mut) bit ^= 1u;
    tr.reg = ((tr.reg << 1) | bit) & mask;
    if (tr.reg == 0u) tr.reg = (0x5u & mask) ? (0x5u & mask) : 1u;

    float pitch = len >= 8 ? float((tr.reg >> (len - 8)) & 0xFFu) / 255.f : float(tr.reg) / float(mask);
    float gateVal = float(hash32(tr.reg * 2u + 1u) >> 8) / 16777216.f;
    float vel = (hash32(tr.reg + 77u) & 1u) ? 1.f : 0.72f;
    int dens = ival(p.seq[Q_DENS], 33);
    bool gate = false;
    int octave = 0;

    switch (m) {
        case M_EUCL:
            gate = euclid(i, len, std::min(dens, len), ival(p.seq[Q_ROT], 32) % len);
            break;
        case M_TURING:
            gate = gateVal < float(dens) / 32.f;
            if (tr.rng.uni() < p.seq[Q_ROT] * 0.5f) octave = 12;
            break;
        case M_LOGIC: {
            int lb = std::max(1, len - 1);
            bool a = euclid(i, len, std::min(dens, len), 0);
            bool b = euclid(int(tr.count % uint64_t(lb)), lb, std::min(ival(p.seq[Q_ROT], 33), lb), 0);
            switch (ival(p.seq[Q_MUT], 5)) {
                case 0: gate = a && b; break;
                case 1: gate = a || b; break;
                case 2: gate = a != b; break;
                case 3: gate = !(a && b); break;
                default: gate = a && !b; break;
            }
            break;
        }
        case M_CHAOS: {
            if (i == 0) tr.chaosX = 0.05f + 0.9f * p.seq[Q_ROT];
            float r = 3.4f + 0.6f * p.seq[Q_MUT];
            tr.chaosX = std::min(0.999f, std::max(0.001f, r * tr.chaosX * (1.f - tr.chaosX)));
            gate = tr.chaosX > 1.f - float(dens) / 32.f;
            pitch = tr.chaosX;
            break;
        }
        case M_CART: {
            // a 4x4 grid; X moves every step, Y every K steps, along the chosen path
            int k = ival(p.seq[Q_MUT], 8) + 1;
            switch (ival(p.seq[Q_ROT], 4)) {
                case 0: tr.cartX = i % 4; tr.cartY = (i / k) % 4; break;
                case 1: { int q = i % 6; tr.cartX = q < 4 ? q : 6 - q; tr.cartY = (i / k) % 4; break; }
                case 2: tr.cartX = i % 4; tr.cartY = (i + i / k) % 4; break;
                default:
                    if (i == 0) { tr.cartX = 0; tr.cartY = 0; }
                    else {
                        uint32_t d = hash32(tr.cartSeed ^ uint32_t(i) * 0x9E3779B9u) % 4;
                        if (d == 0) tr.cartX = (tr.cartX + 1) % 4;
                        else if (d == 1) tr.cartX = (tr.cartX + 3) % 4;
                        else if (d == 2) tr.cartY = (tr.cartY + 1) % 4;
                        else tr.cartY = (tr.cartY + 3) % 4;
                    }
                    break;
            }
            uint32_t cell = uint32_t(tr.cartY * 4 + tr.cartX);
            uint32_t h = hash32(tr.cartSeed ^ (cell * 0x45D9F3Bu));
            gate = float(h >> 8) / 16777216.f < float(dens) / 32.f;
            pitch = float(hash32(h) >> 8) / 16777216.f;
            vel = (h & 1u) ? 1.f : 0.75f;
            break;
        }
    }

    int range = ival(p.seq[Q_RANGE], 25);
    int scale = ival(fx[F_SCALE], 6);
    float semi = float(snapToScale(int(pitch * float(range) + 0.5f), scale) + octave);
    if (!isDrum(engineType(p))) semi += float(ival(fx[F_ROOT], 12));

    tr.histGate[i] = gate;
    tr.histPitch[i] = range > 0 ? pitch : 0.5f;

    computeEff(ti);
    if (gate) {
        trigger(ti, semi, vel);
        if (tr.rng.uni() < p.seq[Q_RATCH] * 0.6f) {
            int n = 2 + int(tr.rng.next() % 3);
            tr.ratchLeft = n - 1;
            tr.ratchInterval = tr.stepDur / n;
            tr.ratchNext = when + tr.ratchInterval;
            tr.ratchSemi = semi;
            tr.ratchVel = vel * 0.8f;
        }
    }
}

void Engine::trigger(int ti, float semi, float vel) {
    Track& tr = t[ti];
    const TrackParams& p = scene[live].tp[ti];
    Voice& v = tr.v;
    int type = engineType(p);
    v.noteSemi = semi;
    v.vel = vel;
    v.env.on();
    v.gateLeft = int(gateSteps(tr.eff[8 + V_GATE]) * float(tr.stepDur));
    v.penv = 1.f;
    v.clickEnv = 1.f;
    v.arpIdx = 0;
    v.arpCount = 0;
    if (type == E_KICK || type == E_PERC || type == E_FM)
        for (auto& s : v.sub) { s.o.ph = 0.f; s.m.ph = 0.f; }
    if (type == E_PLUCK) {
        // excite each string with a burst of filtered noise
        float base = TRACK_BASE[ti] + semi + tr.eff[S_TUNE] * 48.f - 24.f;
        int ch = ival(tr.eff[S_AUX], 7), nv = ch ? NSUB : 1;
        float bright = 0.08f + 0.9f * tr.eff[S_TIMBRE];
        for (int k = 0; k < nv; k++) {
            Sub& s = v.sub[k];
            float f = mtof(base + float(CHORDS[ch][k]));
            s.ksLen = std::max(2, std::min(KS_N - 1, int(SR / f)));
            s.ksPos = 0;
            float y = 0.f;
            for (int j = 0; j < s.ksLen; j++) {
                y += (tr.rng.bi() - y) * bright;
                s.ks[j] = y;
            }
        }
    }
}

// ---------------------------------------------------------------- audio

void Engine::renderTrack(int ti, float* dry, float* dsend, float* rsend, int n) {
    Track& tr = t[ti];
    const TrackParams& p = scene[live].tp[ti];
    if (playing) {
        float period = 20.f * std::pow(0.025f, p.env[V_SPEED]);  // 20 s .. 0.5 s
        tr.evoTimer -= float(n) / SR;
        if (tr.evoTimer <= 0.f) {
            for (float& g : tr.evoTgt) g = tr.rng.bi();
            tr.evoTimer = period * (0.5f + tr.rng.uni());
        }
        float c = std::min(1.f, float(n) / (SR * period * 0.5f));
        for (int k = 0; k < 3; k++) tr.evoCur[k] += (tr.evoTgt[k] - tr.evoCur[k]) * c;
    }
    computeEff(ti);

    Voice& v = tr.v;
    const float* e = tr.eff;
    v.env.set(atkSec(e[8 + V_ATK]), decSec(e[8 + V_DEC]), e[8 + V_SUS], decSec(e[8 + V_REL]));
    if (v.env.st == ADSR::IDLE && v.env.v == 0.f) {  // silent voice: skip the work
        tr.meter *= 0.9f;
        for (int s = 0; s < n; s++) tr.tap(0.f);
        return;
    }

    int type = engineType(p);
    bool drum = isDrum(type);
    float tune = e[S_TUNE] * 48.f - 24.f;
    float note = (drum ? DRUM_BASE[type] : TRACK_BASE[ti]) + v.noteSemi + tune;
    float freq = mtof(note);
    float dt = freq / SR;
    float cut = cutoffHz(e[S_CUTOFF]);
    float k = 2.f - 1.9f * e[S_RESO];
    float drive = 1.f + e[S_DRIVE] * e[S_DRIVE] * 10.f;
    float tim = e[S_TIMBRE], chr = e[S_CHAR], aux = e[S_AUX];
    int ch = drum ? 0 : ival(aux, 7);
    int nv = ch ? NSUB : 1;
    float gain = TYPE_GAIN[type] * e[8 + V_VOL] * 1.4f * v.vel * (nv > 1 ? 0.5f : 1.f);
    float muteTarget = p.mute ? 0.f : 1.f;

    float sdt[NSUB];
    for (int j = 0; j < nv; j++) sdt[j] = mtof(note + float(CHORDS[ch][j]) + (j ? 0.06f * float(j) * (j % 2 ? 1.f : -1.f) : 0.f)) / SR;
    float penvCoef = std::exp(-1.f / ((0.004f + 0.12f * chr * chr) * SR));
    float clickCoef = std::exp(-1.f / ((type == E_PERC ? 0.03f : 0.0025f) * SR));
    int hold = drum ? 1 + int(aux * aux * 24.f) : 1;
    float bitsQ = drum && aux > 0.01f ? std::pow(2.f, 12.f - aux * 9.f) : 0.f;
    float ratio = FM_RATIO[ival(chr, 8)];
    float index = tim * tim * 9.f;
    float ksFb = 0.96f + 0.0398f * chr;
    float duty = 0.06f + 0.44f * tim;
    int arpEvery = chr < 0.05f ? 0 : int(SR / (8.f + chr * 42.f));
    static const float metalRatio[6] = {1.f, 1.47f, 1.98f, 2.61f, 3.24f, 4.11f};
    float spread = 0.5f + chr;

    float peak = 0.f;
    for (int s = 0; s < n; s++) {
        if (v.gateLeft > 0 && --v.gateLeft == 0) v.env.off();
        float amp = v.env.tick();
        float x = 0.f;
        switch (type) {
            case E_KICK: {
                v.penv *= penvCoef;
                v.clickEnv *= clickCoef;
                float f = freq * (1.f + tim * 7.f * v.penv);
                x = v.sub[0].o.sine(f / SR) + tr.rng.bi() * v.clickEnv * tim * 0.5f;
                x = softclip(x * drive);
                v.f.process(x, cut, k);
                x = v.f.lp;
                break;
            }
            case E_METAL: {
                float metal = 0.f;
                for (int j = 0; j < 6; j++) metal += v.metal[j].pulse(dt * 4.f * (1.f + (metalRatio[j] - 1.f) * spread), 0.5f);
                x = metal * 0.17f * (1.f - tim) + tr.rng.bi() * tim;
                v.f.process(x, cut, k);
                x = softclip(v.f.hp * drive);
                break;
            }
            case E_PERC: {
                v.penv *= penvCoef;
                v.clickEnv *= clickCoef;
                float tone = v.sub[0].o.sine(dt * (1.f + chr * 3.f * v.penv));
                x = tone * (1.f - tim) + tr.rng.bi() * tim * v.clickEnv;
                v.f.process(x, cut, k);
                x = softclip((v.f.bp * 1.5f + v.f.lp * 0.5f) * drive);
                break;
            }
            case E_VA: {
                for (int j = 0; j < nv; j++) {
                    Osc& o = v.sub[j].o;
                    float d = sdt[j], ph = o.ph;
                    float saw = 2.f * ph - 1.f - polyblep(ph, d), osc;
                    if (tim < 0.5f) {
                        float a = tim * 2.f;
                        osc = std::sin(TAU * ph) * (1.f - a) + saw * a;
                    } else {
                        float a = (tim - 0.5f) * 2.f, pw = 0.5f - a * 0.4f;
                        float pulse = (ph < pw ? 1.f : -1.f) + polyblep(ph, d) - polyblep(std::fmod(ph + 1.f - pw, 1.f), d);
                        osc = saw * (1.f - a) + pulse * a;
                    }
                    o.adv(d);
                    x += osc;
                }
                if (nv == 1) x += v.subOsc.sine(dt * 0.5f) * 0.4f;
                v.f.process(x, cut * std::exp2(chr * 5.f * amp), k);
                x = softclip(v.f.lp * drive);
                break;
            }
            case E_FM: {
                for (int j = 0; j < nv; j++) {
                    Sub& sb = v.sub[j];
                    sb.m.adv(sdt[j] * ratio);
                    float mod = std::sin(TAU * sb.m.ph) * index * amp;
                    x += std::sin(TAU * sb.o.ph + mod);
                    sb.o.adv(sdt[j]);
                }
                v.f.process(x, cut, k);
                x = softclip(v.f.lp * drive);
                break;
            }
            case E_WAVE: {
                float pos = tim + chr * amp * 0.6f;
                for (int j = 0; j < nv; j++) {
                    x += wtRead(pos, v.sub[j].o.ph);
                    v.sub[j].o.adv(sdt[j]);
                }
                v.f.process(x, cut, k);
                x = softclip(v.f.lp * drive);
                break;
            }
            case E_PLUCK: {
                for (int j = 0; j < nv; j++) {
                    Sub& sb = v.sub[j];
                    int a = sb.ksPos, b = (a + 1) % sb.ksLen;
                    float out = sb.ks[a];
                    sb.ks[a] = (out + sb.ks[b]) * 0.5f * ksFb;
                    sb.ksPos = b;
                    x += out;
                }
                v.f.process(x, cut, k);
                x = softclip(v.f.lp * drive);
                break;
            }
            case E_CHIP: {
                if (arpEvery) {
                    if (++v.arpCount >= arpEvery) { v.arpCount = 0; v.arpIdx++; }
                    int notes = ch ? NSUB : 2;
                    int j = v.arpIdx % notes;
                    float semiOff = ch ? float(CHORDS[ch][j]) : float(j * 12);
                    x = v.sub[0].o.pulse(dt * std::exp2(semiOff / 12.f), duty);
                } else {
                    for (int j = 0; j < nv; j++) x += v.sub[j].o.pulse(sdt[j], duty);
                }
                x = std::round(x * 4.f) / 4.f;  // 4-bit-ish steps
                v.f.process(x, cut, k);
                x = softclip(v.f.lp * drive);
                break;
            }
            default: break;
        }
        if (drum) {  // per-track crush: sample-rate and bit reduction
            if (--v.holdCount <= 0) { v.hold = bitsQ > 0.f ? std::round(x * bitsQ) / bitsQ : x; v.holdCount = hold; }
            x = v.hold;
        }
        tr.muteGain += (muteTarget - tr.muteGain) * 0.002f;
        x *= amp * gain * tr.muteGain;
        tr.tap(x);
        dry[s] += x;
        dsend[s] += x * e[LK_DLY];
        rsend[s] += x * e[LK_REV];
        peak = std::max(peak, std::fabs(x));
    }
    tr.meter = std::max(tr.meter * 0.9f, peak);
}

void Engine::master(const float* dry, const float* ds, const float* rs, float* out, int n) {
    const float* fx = scene[live].fx;
    double sp16 = samplesPer16();
    float target = std::min(float(DTIME_MUL[ival(fx[F_DTIME], 6)] * sp16), 120000.f);
    float fb = fx[F_DFDBK] * 1.1f;
    float lpC = 1.f - std::exp(-TAU * 400.f * std::pow(20.f, fx[F_DTONE]) / SR);
    float hpC = 1.f - std::exp(-TAU * 120.f / SR);
    float size = fx[F_RSIZE];
    float damp = 0.08f + 0.6f * (1.f - fx[F_RDAMP]);
    float crush = fx[F_CRUSH];
    float q = std::pow(2.f, 15.f - crush * 11.f);
    int crushHoldN = 1 + int(crush * crush * 16.f);
    float level = fx[F_LEVEL] * 1.15f;

    if (glitch && (!glitchWas || glitchDiv != glitchDivWas)) {
        gLen = std::max(64, int(glitchDiv * sp16));
        gLen = std::min(gLen, gL.mask);
        gStart = (gL.w - gLen) & gL.mask;
        gPos = 0;
    }
    glitchWas = glitch;
    glitchDivWas = glitchDiv;

    float peak = 0.f;
    for (int s = 0; s < n; s++) {
        dTime += (target - dTime) * 0.0004f;  // slewed: changing time bends pitch like tape
        float yl = dl.read(dTime), yr = dr.read(dTime);
        dlLp += (yr - dlLp) * lpC; dlHp += (dlLp - dlHp) * hpC;
        drLp += (yl - drLp) * lpC; drHp += (drLp - drHp) * hpC;
        dl.write(softclip(ds[s] + fb * (dlLp - dlHp)));
        dr.write(softclip(fb * (drLp - drHp)));

        float rl, rr;
        rev.process(rs[s] + (yl + yr) * 0.15f, size, damp, rl, rr);

        float L = dry[s] + yl * 0.8f + rl * 0.7f;
        float R = dry[s] + yr * 0.8f + rr * 0.7f;

        gL.write(L); gR.write(R);
        if (glitch) {
            int idx = (gStart + gPos) & gL.mask;
            float fade = std::min(1.f, std::min(float(gPos), float(gLen - gPos)) / 48.f);
            L = gL.b[idx] * fade;
            R = gR.b[idx] * fade;
            if (++gPos >= gLen) gPos = 0;
        }
        if (crush > 0.001f) {
            if (--crushCount <= 0) {
                crushHold[0] = std::round(L * q) / q;
                crushHold[1] = std::round(R * q) / q;
                crushCount = crushHoldN;
            }
            L = crushHold[0]; R = crushHold[1];
        }
        L = softclip(L * level);
        R = softclip(R * level);
        out[2 * s] = L;
        out[2 * s + 1] = R;
        peak = std::max(peak, std::max(std::fabs(L), std::fabs(R)));
    }
    masterMeter = std::max(masterMeter * 0.9f, peak);
}

void Engine::process(float* out, int frames) {
    float dry[BLOCK], ds[BLOCK], rs[BLOCK];
    int done = 0;
    while (done < frames) {
        int n = std::min(BLOCK, frames - done);
        if (playing) {
            double sp16 = samplesPer16();
            // scene launch on the next bar line: every track restarts its sequence there
            double barLen = sp16 * 16.0;
            int64_t bar = int64_t(now / barLen);
            if (queued >= 0 && bar != lastBar && lastBar >= 0) {
                live = queued;
                queued = -1;
                for (auto& tr : t) { tr.count = 0; tr.next = double(bar) * barLen; tr.ratchLeft = 0; }
            }
            lastBar = bar;
            float sw = scene[live].fx[F_SWING] * 0.5f;
            for (int i = 0; i < NTRACKS; i++) {
                Track& tr = t[i];
                if (now - tr.next > SR) tr.next = now;  // e.g. after a big tempo jump
                while (now >= tr.next) {
                    int rate = ival(scene[live].tp[i].seq[Q_RATE], 8);
                    double d = sp16 * RATE_MUL[rate];
                    if (rate == 2) d *= (tr.count % 2 == 0) ? (1.0 + sw) : (1.0 - sw);
                    tr.stepDur = d;
                    stepTrack(i, tr.next);
                    tr.count++;
                    tr.next += d;
                }
                if (tr.ratchLeft > 0 && now >= tr.ratchNext) {
                    computeEff(i);
                    trigger(i, tr.ratchSemi, tr.ratchVel);
                    tr.ratchLeft--;
                    tr.ratchNext += tr.ratchInterval;
                }
            }
        }
        std::fill(dry, dry + n, 0.f);
        std::fill(ds, ds + n, 0.f);
        std::fill(rs, rs + n, 0.f);
        for (int i = 0; i < NTRACKS; i++) renderTrack(i, dry, ds, rs, n);
        master(dry, ds, rs, out + 2 * done, n);
        if (playing) now += n;
        done += n;
    }
}

// ---------------------------------------------------------------- song files

bool Engine::save(const char* path) const {
    FILE* f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "SINUSBOX 2\nBPM %.2f\nLIVE %d\n", double(bpm), live);
    for (int i = 0; i < NTRACKS; i++) fprintf(f, "REG %d %u %u\n", i, t[i].reg, t[i].cartSeed);
    for (int sc = 0; sc < 2; sc++) {
        const Scene& S = scene[sc];
        fprintf(f, "SCENE %d\nFX", sc);
        for (float x : S.fx) fprintf(f, " %.5f", double(x));
        fprintf(f, "\n");
        for (int i = 0; i < NTRACKS; i++) {
            const TrackParams& p = S.tp[i];
            fprintf(f, "MUTE %d %d\n", i, p.mute ? 1 : 0);
            const float* arrs[4] = {p.snd, p.seq, p.env, p.lfo};
            const char* tags[4] = {"SND", "SEQ", "ENV", "LFO"};
            for (int a = 0; a < 4; a++) {
                fprintf(f, "%s %d", tags[a], i);
                for (int k = 0; k < 8; k++) fprintf(f, " %.5f", double(arrs[a][k]));
                fprintf(f, "\n");
            }
            fprintf(f, "SEND %d %.5f %.5f\n", i, double(p.send[0]), double(p.send[1]));
            for (int s = 0; s < NSTEPS; s++)
                for (int k = 0; k < NLOCK; k++)
                    if (p.lock[s][k] >= 0.f) fprintf(f, "LOCK %d %d %d %.5f\n", i, s, k, double(p.lock[s][k]));
        }
    }
    fclose(f);
    return true;
}

bool Engine::load(const char* path) {
    FILE* f = fopen(path, "r");
    if (!f) return false;
    char line[512];
    if (!fgets(line, sizeof line, f) || strncmp(line, "SINUSBOX 2", 10) != 0) { fclose(f); return false; }
    for (auto& S : scene)
        for (auto& p : S.tp) p.clearLocks();
    queued = -1;
    int sc = 0;
    while (fgets(line, sizeof line, f)) {
        int i, a, c;
        unsigned u1, u2;
        float x[F_COUNT], val, v2;
        char tag[8];
        if (sscanf(line, "BPM %f", &val) == 1) bpm = std::max(40.f, std::min(240.f, val));
        else if (sscanf(line, "LIVE %d", &a) == 1) live = a & 1;
        else if (sscanf(line, "SCENE %d", &a) == 1) sc = a & 1;
        else if (sscanf(line, "REG %d %u %u", &i, &u1, &u2) == 3 && i >= 0 && i < NTRACKS) { t[i].reg = u1; t[i].cartSeed = u2; }
        else if (sscanf(line, "FX %f %f %f %f %f %f %f %f %f %f", &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6], &x[7],
                        &x[8], &x[9]) == F_COUNT)
            for (int k = 0; k < F_COUNT; k++) scene[sc].fx[k] = clamp01(x[k]);
        else if (sscanf(line, "MUTE %d %d", &i, &a) == 2 && i >= 0 && i < NTRACKS) scene[sc].tp[i].mute = a != 0;
        else if (sscanf(line, "SEND %d %f %f", &i, &val, &v2) == 3 && i >= 0 && i < NTRACKS) {
            scene[sc].tp[i].send[0] = clamp01(val);
            scene[sc].tp[i].send[1] = clamp01(v2);
        } else if (sscanf(line, "LOCK %d %d %d %f", &i, &a, &c, &val) == 4 && i >= 0 && i < NTRACKS && a >= 0 &&
                   a < NSTEPS && c >= 0 && c < NLOCK)
            scene[sc].tp[i].lock[a][c] = clamp01(val);
        else if (sscanf(line, "%7s %d %f %f %f %f %f %f %f %f", tag, &i, &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6],
                        &x[7]) == 10 && i >= 0 && i < NTRACKS) {
            TrackParams& p = scene[sc].tp[i];
            float* dst = !strcmp(tag, "SND") ? p.snd : !strcmp(tag, "SEQ") ? p.seq : !strcmp(tag, "ENV") ? p.env
                       : !strcmp(tag, "LFO") ? p.lfo : nullptr;
            if (dst) for (int k = 0; k < 8; k++) dst[k] = clamp01(x[k]);
        }
    }
    fclose(f);
    for (int i = 0; i < NTRACKS; i++) computeEff(i);
    return true;
}
