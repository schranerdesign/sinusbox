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
static const char* TYPE_NAME[E_COUNT] = {"BASSLINE", "ACID",    "KICK",   "BASSKICK", "SNARE", "CLAP", "HIHAT",
                                         "METAL",    "RIM",     "TOM",    "PERC",     "COWBELL", "SHAKER", "ZAP",
                                         "VA",       "FM",      "WTABLE", "PLUCK",    "CHIP",
                                         "HAZE",     "CLOUD",   "GLASS",  "AIR"};
static const float TYPE_BASE[E_COUNT] = {36, 36, 31, 26, 55, 60, 60, 56, 67, 45, 50, 72, 60, 72, 48, 60, 48, 60, 60,
                                         48, 60, 72, 60};
static const float TYPE_GAIN[E_COUNT] = {0.62f, 0.42f, 0.95f, 0.95f, 0.55f, 1.10f, 0.40f, 0.30f, 0.50f, 0.75f,
                                         0.45f, 0.30f, 0.35f, 0.50f, 0.55f, 0.36f, 0.42f, 2.2f,  0.10f,
                                         0.40f, 0.90f, 0.65f, 1.10f};
static const char* SCATTER_NAME[4] = {"STUTTER", "REVERSE", "SLOW", "SHUFFLE"};
static const float LFO_DIV[10] = {128, 64, 32, 16, 8, 4, 2, 1, 0.5f, 0.25f};  // in 16ths
static const char* LFO_DIV_NAME[10] = {"8 BAR", "4 BAR", "2 BAR", "1 BAR", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64"};
static const char* LFO_SHAPE_NAME[6] = {"SINE", "TRI", "SAW", "SQUARE", "S+H", "DRIFT"};
static const int LFO_DEST[10] = {S_CUTOFF, S_RESO, S_TIMBRE, S_CHAR, S_DRIVE, S_TUNE, 8 + V_VOL, 8 + V_DEC, LK_DLY, LK_REV};
static const char* LFO_DEST_NAME[10] = {"CUTOFF", "RESO", "TIMBRE", "CHAR", "DRIVE", "TUNE", "VOLUME", "DECAY", "DELAY", "REVERB"};
static const char* ARP_MODE_NAME[8] = {"OFF", "UP", "DOWN", "UP-DOWN", "RANDOM", "CONVERGE", "PINKY", "THUMB"};
static const char* ARP_CHORD_NAME[8] = {"TRIAD", "7TH", "9TH", "SUS4", "6TH", "5TH", "OCTAVE", "CLUSTER"};
// written as major-key intervals; they are snapped to the song's scale, so they become diatonic
static const int ARP_CHORD[8][5] = {{0, 4, 7}, {0, 4, 7, 11}, {0, 4, 7, 11, 14}, {0, 5, 7}, {0, 4, 7, 9},
                                    {0, 7},    {0},           {0, 2, 4}};
static const int ARP_CHORD_LEN[8] = {3, 4, 5, 3, 4, 2, 1, 3};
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
int seqLen(const TrackParams& p) { return ival(p.seq[Q_LEN], NSTEPS) + 1; }
int seqDens(const TrackParams& p) { return ival(p.seq[Q_DENS], NSTEPS + 1); }
bool hitMode(int m) { return m == M_EUCL || m == M_LOGIC; }
static float densFrac(int d) { return float(std::min(d, NSTEPS)) / float(NSTEPS); }
int engineType(const TrackParams& p) { return ival(p.snd[S_TYPE], E_COUNT); }
const char* engineName(int type) { return TYPE_NAME[type]; }
const char* modeName(int m) { return MODE_NAME[m]; }
const char* scatterName(int t) { return SCATTER_NAME[t & 3]; }
const char* scaleName(const Engine& e, int sc) { return SCALE_NAME[ival(e.scene[sc].fx[F_SCALE], 6)]; }
const char* rootName(const Engine& e, int sc) { return NOTE_NAME[ival(e.scene[sc].fx[F_ROOT], 12)]; }

bool euclid(int i, int len, int hits, int rot) {
    if (hits <= 0 || len <= 0) return false;
    int j = (i + rot) % len;
    return (j * hits) % len < hits;
}

static int snapToScale(int semi, int scale) {
    int oct = semi >= 0 ? semi / 12 : -((-semi + 11) / 12);
    int rem = semi - oct * 12, best = 0;
    for (int k = 0; k < SCALE_LEN[scale]; k++)
        if (SCALES[scale][k] <= rem) best = SCALES[scale][k];
    return oct * 12 + best;
}

static float cutoffHz(float v) { return 20.f * std::pow(1000.f, v); }
static float atkSec(float v) { return 0.001f * std::pow(2000.f, v); }
static float decSec(float v) { return 0.005f * std::pow(800.f, v); }
static float gateSteps(float v) { return 0.05f * std::pow(80.f, v); }
static float glideSec(float v) { return 0.6f * v * v; }
static float acidDecSec(float v) { return 0.03f * std::pow(66.f, v); }
static float tailSec(float v) { return 0.06f + 2.4f * v * v; }
static float openMul(float v) { return 1.f + 14.f * v * v; }
static float grainSec(float v) { return 0.04f + 0.5f * v; }
static float ringSec(float v) { return 0.3f + 5.7f * v * v; }
static float steps(int value, int n) { return float(value) / float(n - 1); }

void envSeconds(const Engine& e, const TrackParams& p, const float* env, float out[5]) {
    int type = engineType(p);
    float stepSec = float(e.samplesPer16() * RATE_MUL[ival(p.seq[Q_RATE], 8)] / SR);
    out[0] = atkSec(env[V_ATK]);
    out[1] = type == E_BASSKICK ? tailSec(p.snd[S_AUX]) : decSec(env[V_DEC]) * (type == E_HIHAT ? openMul(p.snd[S_CHAR]) : 1.f);
    out[2] = type == E_BASSKICK ? 0.f : env[V_SUS];
    out[3] = decSec(env[V_REL]);
    out[4] = (type == E_ACID ? 0.55f : gateSteps(env[V_GATE])) * stepSec;
}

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
            if (i == S_AUX && hasChord(type)) return 7;
            return 0;
        case PG_SEQ: {
            int m = seqMode(p);
            switch (i) {
                case Q_MODE: return M_COUNT;
                case Q_LEN: return NSTEPS;
                case Q_DENS: return NSTEPS + 1;
                case Q_ROT: return m == M_EUCL ? NSTEPS : m == M_LOGIC ? NSTEPS + 1 : m == M_CART ? 4 : 0;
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
        case PG_ARP:
            switch (i) {
                case A_MODE: case A_RATE: case A_CHORD: return 8;
                case A_OCT: return 4;
                case A_NOTES: return 16;
            }
            return 0;
        case PG_FX:
            return i == 2 ? 6 : 0;
        case PG_MASTER:
            return i == 2 ? 6 : i == 3 ? 12 : 0;
    }
    return 0;
}

// Engine page labels: each engine names its macros after what they do there.
static const char* ENGINE_LABEL[E_COUNT][8] = {
    {"ENGINE", "TUNE", "FILTER", "RESO", "SHAPE", "GLIDE", "WARMTH", "SUB"},     // BASSLINE
    {"ENGINE", "TUNE", "CUTOFF", "RESO", "ENVMOD", "DECAY", "DIST", "ACCENT"},   // ACID
    {"ENGINE", "TUNE", "TONE", "RESO", "PUNCH", "SWEEP", "DRIVE", "CRUSH"},      // KICK
    {"ENGINE", "TUNE", "TONE", "CLICK", "PUNCH", "SWEEP", "DRIVE", "TAIL"},      // BASSKICK
    {"ENGINE", "TUNE", "TONE", "RESO", "SNAPPY", "BODY", "DRIVE", "CRUSH"},      // SNARE
    {"ENGINE", "TUNE", "TONE", "RESO", "SPREAD", "ROOM", "DRIVE", "CRUSH"},      // CLAP
    {"ENGINE", "TUNE", "TONE", "RESO", "METAL", "OPEN", "DRIVE", "CRUSH"},       // HIHAT
    {"ENGINE", "TUNE", "CUTOFF", "RESO", "NOISE", "SPREAD", "DRIVE", "CRUSH"},   // METAL
    {"ENGINE", "TUNE", "TONE", "RESO", "CLICK", "WOOD", "DRIVE", "CRUSH"},       // RIM
    {"ENGINE", "TUNE", "TONE", "RESO", "SKIN", "BEND", "DRIVE", "CRUSH"},        // TOM
    {"ENGINE", "TUNE", "CUTOFF", "RESO", "NOISE", "SWEEP", "DRIVE", "CRUSH"},    // PERC
    {"ENGINE", "TUNE", "TONE", "RESO", "DETUNE", "CLANG", "DRIVE", "CRUSH"},     // COWBELL
    {"ENGINE", "TUNE", "TONE", "RESO", "GRAIN", "SWISH", "DRIVE", "CRUSH"},      // SHAKER
    {"ENGINE", "TUNE", "TONE", "RESO", "DEPTH", "SPEED", "DRIVE", "CRUSH"},      // ZAP
    {"ENGINE", "TUNE", "CUTOFF", "RESO", "WAVE", "F.ENV", "DRIVE", "CHORD"},     // VA
    {"ENGINE", "TUNE", "CUTOFF", "RESO", "INDEX", "RATIO", "DRIVE", "CHORD"},    // FM
    {"ENGINE", "TUNE", "CUTOFF", "RESO", "WAVE", "W.ENV", "DRIVE", "CHORD"},     // WTABLE
    {"ENGINE", "TUNE", "CUTOFF", "RESO", "BRIGHT", "RING", "DRIVE", "CHORD"},    // PLUCK
    {"ENGINE", "TUNE", "CUTOFF", "RESO", "DUTY", "ARP", "DRIVE", "CHORD"},       // CHIP
    {"ENGINE", "TUNE", "CUTOFF", "RESO", "DETUNE", "DRIFT", "DRIVE", "CHORD"},   // HAZE
    {"ENGINE", "TUNE", "CUTOFF", "RESO", "DENSITY", "SPRAY", "GRAIN", "CHORD"},  // CLOUD
    {"ENGINE", "TUNE", "TONE", "RESO", "INHARM", "RING", "DRIVE", "CHORD"},      // GLASS
    {"ENGINE", "TUNE", "CUTOFF", "RESO", "SWEEP", "GUST", "DRIVE", "CHORD"},     // AIR
};

const char* paramLabel(const TrackParams& p, int page, int i) {
    static const char* env[8] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE", "GATE", "VOLUME", "EVOLVE", "SPEED"};
    static const char* lfo[8] = {"RATE 1", "DEPTH 1", "DEST 1", "SHAPE 1", "RATE 2", "DEPTH 2", "DEST 2", "SHAPE 2"};
    static const char* arp[8] = {"MODE", "RATE", "CHORD", "OCTAVES", "GATE", "NOTES", "SKIP", "ACCENT"};
    static const char* fx[8] = {"DELAY", "REVERB", "D.TIME", "D.FDBK", "D.TONE", "R.SIZE", "R.DAMP", "CRUSH"};
    static const char* mst[8] = {"TEMPO", "SWING", "SCALE", "ROOT", "LEVEL", "", "", ""};
    int type = engineType(p);
    switch (page) {
        case PG_ENGINE: return ENGINE_LABEL[type][i];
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
        case PG_ENV:
            if (i == V_GATE && type == E_ACID) return "SLIDE";
            if (i == V_DEC && type == E_BASSKICK) return "(TAIL)";
            return env[i];
        case PG_LFO: return lfo[i];
        case PG_ARP: return arp[i];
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
static std::string hz(float f) {
    char b[16];
    if (f < 1000.f) snprintf(b, sizeof b, "%dHZ", int(f));
    else snprintf(b, sizeof b, "%.1fK", double(f / 1000.f));
    return b;
}
static float acidSlideProb(float gate) { return clamp01((gateSteps(gate) - 0.5f) / 1.5f); }

std::string paramText(const Engine& e, int sc, const TrackParams& p, int page, int i, float v) {
    char b[24];
    int n = paramSteps(p, page, i), type = engineType(p);
    switch (page) {
        case PG_ENGINE:
            switch (i) {
                case S_TYPE: return TYPE_NAME[ival(v, n)];
                case S_TUNE: snprintf(b, sizeof b, "%+d", ival(v, n) - 24); return b;
                case S_CUTOFF: return hz(cutoffHz(v));
                case S_TIMBRE:
                    if (type == E_CHIP) return pct(0.06f + 0.44f * v);
                    return pct(v);
                case S_CHAR:
                    if (type == E_FM) return FM_RATIO_NAME[ival(v, n)];
                    if (type == E_BASSLINE) return v < 0.02f ? "OFF" : secs(glideSec(v));
                    if (type == E_ACID) return secs(acidDecSec(v));
                    if (type == E_GLASS) return secs(ringSec(v));
                    if (type == E_CHIP) {
                        if (v < 0.05f) return "OFF";
                        snprintf(b, sizeof b, "%dHZ", int(8.f + v * 42.f));
                        return b;
                    }
                    return pct(v);
                case S_DRIVE:
                    if (type == E_CLOUD) return secs(grainSec(v));
                    return pct(v);
                case S_AUX:
                    if (hasChord(type)) return CHORD_NAME[ival(v, n)];
                    if (type == E_BASSKICK) return secs(tailSec(v));
                    return pct(v);
            }
            return pct(v);
        case PG_SEQ: {
            int m = seqMode(p), len = seqLen(p);
            switch (i) {
                case Q_MODE: return MODE_NAME[ival(v, n)];
                case Q_LEN: snprintf(b, sizeof b, "%d", ival(v, n) + 1); return b;
                case Q_DENS:
                    if (hitMode(m)) { snprintf(b, sizeof b, "%d", std::min(ival(v, n), len)); return b; }
                    return pct(densFrac(ival(v, n)));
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
                case V_GATE:
                    if (type == E_ACID) return pct(acidSlideProb(v));
                    snprintf(b, sizeof b, "%.2f", double(gateSteps(v)));
                    return b;
            }
            return pct(v);
        case PG_LFO:
            switch (i % 4) {
                case 0: return LFO_DIV_NAME[ival(v, n)];
                case 1: snprintf(b, sizeof b, "%+d%%", int(std::lround((v - 0.5f) * 200.f))); return b;
                case 2: return LFO_DEST_NAME[ival(v, n)];
                default: return LFO_SHAPE_NAME[ival(v, n)];
            }
        case PG_ARP:
            switch (i) {
                case A_MODE: return ARP_MODE_NAME[ival(v, n)];
                case A_RATE: return RATE_NAME[ival(v, n)];
                case A_CHORD: return ARP_CHORD_NAME[ival(v, n)];
                case A_OCT: snprintf(b, sizeof b, "%d", ival(v, n) + 1); return b;
                case A_GATE: return pct(0.1f + 0.9f * v);
                case A_NOTES:
                    if (ival(v, n) == 15) return "ENDLESS";
                    snprintf(b, sizeof b, "%d", ival(v, n) + 1);
                    return b;
            }
            return pct(v);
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
        case PG_ARP: return &p.arp[i];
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
static float ty(int type) { return steps(type, E_COUNT); }

// The example song: a spherical, melancholic lo-fi carpet at 96 BPM in D minor.
// Scene B lifts it: busier bass and drums, wider chords, and the acid line comes in.
void Engine::defaults() {
    bpm = 96.f;
    live = 0;
    queued = -1;
    Scene& A = scene[0];
    //          DTIME        FDBK   TONE   SIZE   DAMP   CRUSH  SWING  SCALE ROOT          LEVEL
    setv(A.fx, {steps(4, 6), 0.50f, 0.30f, 0.86f, 0.55f, 0.12f, 0.32f, 0.f, steps(2, 12), 0.80f});

    struct Def {
        std::initializer_list<float> snd, seq, env, lfo, arp;
        float dly, rev;
        uint32_t reg;
    };
    const float ARP_OFF = 0.f;
    // snd: TYPE TUNE CUT RESO TIMBRE CHAR DRIVE AUX     seq: MODE LEN DENS ROT MUT RATCH RANGE RATE
    // env: ATK DEC SUS REL GATE VOL EVO SPEED           lfo: RATE DEPTH DEST SHAPE (x2)
    // arp: MODE RATE CHORD OCT GATE NOTES SKIP ACCENT
    const Def defs[NTRACKS] = {
        // 1 dub bass
        {{ty(E_BASSLINE), 0.5f, 0.30f, 0.15f, 0.15f, 0.35f, 0.30f, 0.50f},
         {steps(M_TURING, 5), steps(15, 64), steps(18, 65), 0.f, 0.15f, 0.f, steps(7, 25), steps(4, 8)},
         {0.15f, 0.60f, 0.60f, 0.50f, 0.75f, 0.70f, 0.25f, 0.15f},
         {steps(2, 10), 0.60f, steps(0, 10), steps(0, 6), steps(3, 10), 0.5f, steps(2, 10), steps(0, 6)},
         {ARP_OFF, steps(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.05f, 0.12f, 0x9D2Bu},
        // 2 kick
        {{ty(E_KICK), 0.5f, 0.55f, 0.10f, 0.30f, 0.30f, 0.15f, 0.25f},
         {steps(M_EUCL, 5), steps(15, 64), steps(3, 65), 0.f, 0.f, 0.f, 0.f, steps(2, 8)},
         {0.f, 0.50f, 0.f, 0.35f, 0.30f, 0.75f, 0.05f, 0.20f},
         {steps(3, 10), 0.5f, steps(0, 10), steps(0, 6), steps(3, 10), 0.5f, steps(0, 10), steps(0, 6)},
         {ARP_OFF, steps(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.f, 0.06f, 0xACE1u},
        // 3 hihat
        {{ty(E_HIHAT), 0.5f, 0.84f, 0.20f, 0.55f, 0.10f, 0.10f, 0.20f},
         {steps(M_TURING, 5), steps(15, 64), steps(28, 65), 0.f, 0.20f, 0.10f, steps(3, 25), steps(2, 8)},
         {0.f, 0.18f, 0.f, 0.12f, 0.06f, 0.32f, 0.40f, 0.40f},
         {steps(3, 10), 0.625f, steps(7, 10), steps(1, 6), steps(3, 10), 0.5f, steps(0, 10), steps(0, 6)},
         {ARP_OFF, steps(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.08f, 0.14f, 0x5A3Cu},
        // 4 rim clicks, wandering on the cartesian grid
        {{ty(E_RIM), 0.5f, 0.70f, 0.35f, 0.40f, 0.30f, 0.10f, 0.15f},
         {steps(M_CART, 5), steps(15, 64), steps(18, 65), steps(3, 4), steps(2, 8), 0.05f, steps(5, 25), steps(2, 8)},
         {0.f, 0.30f, 0.f, 0.25f, 0.10f, 0.42f, 0.35f, 0.30f},
         {steps(3, 10), 0.5f, steps(0, 10), steps(0, 6), steps(3, 10), 0.5f, steps(0, 10), steps(0, 6)},
         {ARP_OFF, steps(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.35f, 0.40f, 0x7777u},
        // 5 pad: wavetable min9
        {{ty(E_WAVE), 0.5f, 0.40f, 0.15f, 0.35f, 0.20f, 0.08f, steps(2, 7)},
         {steps(M_EUCL, 5), steps(31, 64), steps(3, 65), 0.f, 0.05f, 0.f, steps(5, 25), steps(4, 8)},
         {0.78f, 0.85f, 0.70f, 0.85f, 1.00f, 0.72f, 0.45f, 0.10f},
         {steps(1, 10), 0.65f, steps(0, 10), steps(0, 6), steps(0, 10), 0.70f, steps(2, 10), steps(5, 6)},
         {ARP_OFF, steps(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.30f, 0.75f, 0x1F0Fu},
        // 6 glass bells, drifting
        {{ty(E_GLASS), 0.5f, 0.62f, 0.10f, 0.35f, 0.55f, 0.10f, steps(2, 7)},
         {steps(M_TURING, 5), steps(15, 64), steps(14, 65), 0.10f, 0.08f, 0.f, steps(7, 25), steps(4, 8)},
         {0.10f, 0.62f, 0.25f, 0.60f, 0.50f, 0.52f, 0.40f, 0.20f},
         {steps(3, 10), 0.56f, steps(5, 10), steps(5, 6), steps(3, 10), 0.5f, steps(0, 10), steps(0, 6)},
         {ARP_OFF, steps(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.50f, 0.55f, 0x3C3Cu},
        // 7 plucked arpeggio
        {{ty(E_PLUCK), 0.5f, 0.55f, 0.10f, 0.40f, 0.60f, 0.05f, 0.f},
         {steps(M_EUCL, 5), steps(15, 64), steps(2, 65), steps(4, 64), 0.05f, 0.f, steps(5, 25), steps(2, 8)},
         {0.f, 0.55f, 0.f, 0.45f, 0.40f, 0.45f, 0.40f, 0.25f},
         {steps(0, 10), 0.68f, steps(0, 10), steps(0, 6), steps(3, 10), 0.5f, steps(0, 10), steps(0, 6)},
         {steps(3, 8), steps(2, 8), steps(1, 8), steps(1, 4), 0.45f, steps(7, 16), 0.20f, 0.30f}, 0.45f, 0.50f, 0x2468u},
        // 8 acid line (silent in scene A, comes in with scene B)
        {{ty(E_ACID), 0.5f, 0.28f, 0.72f, 0.55f, 0.35f, 0.30f, 0.55f},
         {steps(M_TURING, 5), steps(15, 64), steps(40, 65), 0.20f, 0.10f, 0.f, steps(12, 25), steps(2, 8)},
         {0.f, 0.45f, 0.60f, 0.20f, 0.62f, 0.50f, 0.35f, 0.30f},
         {steps(1, 10), 0.75f, steps(0, 10), steps(1, 6), steps(3, 10), 0.5f, steps(0, 10), steps(0, 6)},
         {ARP_OFF, steps(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.25f, 0.15f, 0xB00Bu},
    };
    for (int i = 0; i < NTRACKS; i++) {
        TrackParams& p = A.tp[i];
        const Def& d = defs[i];
        setv(p.snd, d.snd);
        setv(p.seq, d.seq);
        setv(p.env, d.env);
        setv(p.lfo, d.lfo);
        setv(p.arp, d.arp);
        p.send[0] = d.dly;
        p.send[1] = d.rev;
        p.mute = false;
        p.clearLocks();
        t[i].reg = d.reg;
        t[i].cartSeed = d.reg * 2654435761u;
    }
    A.tp[7].mute = true;

    Scene& B = scene[1];
    B = A;
    B.tp[0].seq[Q_DENS] = steps(26, 65);
    B.tp[0].seq[Q_RANGE] = steps(10, 25);
    B.tp[0].snd[S_CUTOFF] = 0.33f;
    B.tp[1].seq[Q_DENS] = steps(4, 65);
    B.tp[2].seq[Q_DENS] = steps(36, 65);
    B.tp[2].seq[Q_RATCH] = 0.2f;
    {   // a clap on the backbeat
        TrackParams& c = B.tp[3];
        setv(c.snd, {ty(E_CLAP), 0.5f, 0.62f, 0.30f, 0.35f, 0.45f, 0.15f, 0.10f});
        setv(c.seq, {steps(M_EUCL, 5), steps(15, 64), steps(2, 65), steps(4, 64), 0.f, 0.f, 0.f, steps(2, 8)});
        c.env[V_DEC] = 0.45f;
        c.send[0] = 0.20f;
        c.send[1] = 0.35f;
    }
    setv(B.tp[4].snd, {ty(E_CLOUD), 0.5f, 0.55f, 0.10f, 0.50f, 0.45f, 0.40f, steps(3, 7)});
    B.tp[5].snd[S_AUX] = steps(4, 7);
    B.tp[5].seq[Q_DENS] = steps(18, 65);
    B.tp[6].arp[A_MODE] = steps(4, 8);
    B.tp[7].mute = false;
    B.fx[F_DFDBK] = 0.58f;

    for (int i = 0; i < NTRACKS; i++) computeEff(i);
}

void Engine::setPlaying(bool p) {
    if (p && !playing) {
        now = 0.0;
        lastBar = -1;
        for (auto& tr : t) { tr.count = 0; tr.next = 0.0; tr.ratchLeft = 0; tr.arpLeft = 0; }
    }
    if (!p)
        for (auto& tr : t) { tr.v.env.off(); tr.ratchLeft = 0; tr.arpLeft = 0; }
    playing = p;
}

void Engine::launch(int sc) {
    if (!playing) { live = sc; queued = -1; return; }
    queued = sc == live ? -1 : sc;
}

// ---------------------------------------------------------------- editing

void Engine::edit(int sc, int ti, int page, int idx, int sign, float accel, int lockStep) {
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
    if (lockStep >= 0 && lockStep < NSTEPS && li >= 0) {
        float& l = p.lock[lockStep][li];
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
// "wild" throws the track much further (but keeps its engine).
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
    if (m == M_EUCL) p.seq[Q_ROT] = steps(int(rng.next() % uint32_t(len)), NSTEPS);
    if (m == M_CHAOS) p.seq[Q_ROT] = rng.uni();
    if (wild) {
        int nm = int(rng.next() % M_COUNT), d = 2 + int(rng.next() % 9);
        p.seq[Q_MODE] = steps(nm, M_COUNT);
        p.seq[Q_DENS] = steps(hitMode(nm) ? d : 2 * d, NSTEPS + 1);  // hits, or d/32 as a density
        p.seq[Q_MUT] = rng.uni() * 0.5f;
        if (hasChord(type)) p.snd[S_AUX] = steps(int(rng.next() % 7), 7);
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
        bool hits = hitMode(m);
        int d = seqDens(p) + int(s) * (hits ? 1 : 2);
        d = hits ? std::max(1, std::min(d, std::max(1, len - 1))) : std::max(2, std::min(d, 56));
        p.seq[Q_DENS] = steps(d, NSTEPS + 1);
    };
    switch (m) {
        case M_EUCL:
            if (what == 0) bumpDens();
            else p.seq[Q_ROT] = steps((ival(p.seq[Q_ROT], NSTEPS) + (s > 0 ? 1 : len - 1)) % len, NSTEPS);
            break;
        case M_TURING:
            if (what == 0) bumpDens();
            else p.seq[Q_MUT] = clamp01(p.seq[Q_MUT] + s * 0.04f);
            break;
        case M_LOGIC:
            if (what == 0) bumpDens();
            else if (what == 1) p.seq[Q_ROT] = clamp01(p.seq[Q_ROT] + s / float(NSTEPS));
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
    int len = seqLen(p), m = seqMode(p);
    int i = int(tr.count % uint64_t(len));
    if (i == 0 && tr.count > 0) evolveSeq(ti);
    tr.cur = i;

    uint64_t mask = len >= 64 ? ~uint64_t(0) : ((uint64_t(1) << len) - 1u);
    // registers seeded with 32 bits or less get their upper half filled once a sequence needs it
    if (len > 32 && (tr.reg >> 32) == 0) tr.reg |= uint64_t(hash32(uint32_t(tr.reg) ^ 0x51ED27u) | 1u) << 32;
    float mut = (m == M_EUCL || m == M_TURING) ? p.seq[Q_MUT] : 0.f;
    uint64_t bit = (tr.reg >> (len - 1)) & 1u;
    if (tr.rng.uni() < mut * mut) bit ^= 1u;
    tr.reg = ((tr.reg << 1) | bit) & mask;
    if (tr.reg == 0u) tr.reg = (0x5u & mask) ? (0x5u & mask) : 1u;

    uint32_t r32 = uint32_t(tr.reg ^ (tr.reg >> 32));  // equals the register while it fits in 32 bits
    float pitch = len >= 8 ? float((tr.reg >> (len - 8)) & 0xFFu) / 255.f : float(tr.reg) / float(mask);
    float gateVal = float(hash32(r32 * 2u + 1u) >> 8) / 16777216.f;
    float vel = (hash32(r32 + 77u) & 1u) ? 1.f : 0.72f;
    int dens = seqDens(p);
    bool gate = false;
    int octave = 0;

    switch (m) {
        case M_EUCL:
            gate = euclid(i, len, std::min(dens, len), ival(p.seq[Q_ROT], NSTEPS) % len);
            break;
        case M_TURING:
            gate = gateVal < densFrac(dens);
            if (tr.rng.uni() < p.seq[Q_ROT] * 0.5f) octave = 12;
            break;
        case M_LOGIC: {
            int lb = std::max(1, len - 1);
            bool a = euclid(i, len, std::min(dens, len), 0);
            bool b = euclid(int(tr.count % uint64_t(lb)), lb, std::min(ival(p.seq[Q_ROT], NSTEPS + 1), lb), 0);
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
            gate = tr.chaosX > 1.f - densFrac(dens);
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
            gate = float(h >> 8) / 16777216.f < densFrac(dens);
            pitch = float(hash32(h) >> 8) / 16777216.f;
            vel = (h & 1u) ? 1.f : 0.75f;
            break;
        }
    }

    int range = ival(p.seq[Q_RANGE], 25);
    float rel = pitch * float(range) + 0.5f + float(octave);  // scale-relative, before snapping

    tr.histGate[i] = gate;
    tr.histPitch[i] = range > 0 ? pitch : 0.5f;

    computeEff(ti);
    if (!gate) return;

    if (ival(p.arp[A_MODE], 8) != 0) {  // the arpeggiator takes the note and plays it out
        tr.arpRel = std::floor(rel);
        tr.arpVel = vel;
        tr.arpStep = 0;
        int notes = ival(p.arp[A_NOTES], 16);
        tr.arpLeft = notes == 15 ? 1 << 30 : notes + 1;
        tr.arpInterval = samplesPer16() * RATE_MUL[ival(p.arp[A_RATE], 8)];
        tr.arpNext = when;
        tr.ratchLeft = 0;
        return;
    }
    tr.arpLeft = 0;
    playNote(ti, std::floor(rel), vel, -1);
    if (tr.rng.uni() < p.seq[Q_RATCH] * 0.6f) {
        int n = 2 + int(tr.rng.next() % 3);
        tr.ratchLeft = n - 1;
        tr.ratchInterval = tr.stepDur / n;
        tr.ratchNext = when + tr.ratchInterval;
        tr.ratchSemi = std::floor(rel);
        tr.ratchVel = vel * 0.8f;
    }
}

// rel: scale-relative semitones from the sequencer; snapped here and moved to the song's root
void Engine::playNote(int ti, float rel, float vel, int gateSamples) {
    const TrackParams& p = scene[live].tp[ti];
    const float* fx = scene[live].fx;
    int type = engineType(p);
    float semi = float(snapToScale(int(rel), ival(fx[F_SCALE], 6)));
    if (followsRoot(type)) semi += float(ival(fx[F_ROOT], 12));
    trigger(ti, semi, vel, gateSamples);
}

static int arpIndex(int mode, int i, int n, uint32_t seed) {
    if (n <= 1) return 0;
    switch (mode) {
        case 1: return i % n;                    // up
        case 2: return n - 1 - i % n;            // down
        case 3: { int per = 2 * n - 2, j = i % per; return j < n ? j : per - j; }  // up-down
        case 4: return int(hash32(uint32_t(i) * 0x9E3779B9u ^ seed) % uint32_t(n));  // random
        case 5: { int j = i % n; return j % 2 == 0 ? j / 2 : n - 1 - j / 2; }  // converge: outside in
        case 6: return i % 2 ? n - 1 : (i / 2) % (n - 1);  // pinky: the top note between every step
        default: return i % 2 ? 0 : 1 + (i / 2) % (n - 1);  // thumb: the bottom note between every step
    }
}

void Engine::arpNote(int ti) {
    Track& tr = t[ti];
    const TrackParams& p = scene[live].tp[ti];
    int mode = ival(p.arp[A_MODE], 8);
    int chord = ival(p.arp[A_CHORD], 8), clen = ARP_CHORD_LEN[chord];
    int oct = ival(p.arp[A_OCT], 4) + 1, n = clen * oct;
    int k = arpIndex(mode, tr.arpStep, n, uint32_t(tr.reg ^ (tr.reg >> 32)));
    tr.arpStep++;
    if (tr.rng.uni() < p.arp[A_SKIP] * 0.7f) return;  // a rest
    float rel = tr.arpRel + float(ARP_CHORD[chord][k % clen] + 12 * (k / clen));
    float vel = tr.rng.uni() < p.arp[A_ACCENT] ? 1.f : 0.72f;
    if (p.arp[A_ACCENT] < 0.01f) vel = tr.arpVel;
    int gate = std::max(64, int(tr.arpInterval * (0.1f + 0.9f * p.arp[A_GATE])));
    computeEff(ti);
    playNote(ti, rel, vel, gate);
}

void Engine::trigger(int ti, float semi, float vel, int gateSamples) {
    Track& tr = t[ti];
    const TrackParams& p = scene[live].tp[ti];
    Voice& v = tr.v;
    int type = engineType(p);
    bool sounding = v.env.st == ADSR::ATT || v.env.st == ADSR::DEC;
    // 303 slide: a note that arrives while the last one is still held glides and does not retrigger
    bool legato = type == E_ACID && sounding && v.gateLeft > 0;
    v.tgtSemi = semi;
    if (type == E_ACID) v.glide = legato ? 0.065f : 0.f;
    else if (type == E_BASSLINE) v.glide = sounding ? glideSec(tr.eff[S_CHAR]) : 0.f;
    else v.glide = 0.f;
    if (v.glide <= 0.f) v.curSemi = semi;

    int gate = gateSamples >= 0 ? gateSamples : int(gateSteps(tr.eff[8 + V_GATE]) * float(tr.stepDur));
    if (type == E_ACID && gateSamples < 0)  // GATE is the slide chance: a slid note is held into the next step
        gate = int(float(tr.stepDur) * (tr.rng.uni() < acidSlideProb(tr.eff[8 + V_GATE]) ? 1.15f : 0.55f));
    v.gateLeft = gate;
    if (legato) return;

    v.vel = vel;
    v.accent = vel >= 1.f;
    v.env.on();
    v.penv = 1.f;
    v.clickEnv = 1.f;
    v.fenv = 1.f;
    v.arpIdx = 0;
    v.arpCount = 0;
    v.age = 0;
    v.lp1 = 1.f;
    if (type == E_GLASS)
        for (auto& m : v.mode) { m[0] = 1.f; m[1] = 0.8f * vel; m[2] = 0.6f * vel; }
    if (isDrum(type) || type == E_FM)
        for (auto& s : v.sub) { s.o.ph = 0.f; s.m.ph = 0.f; }
    if (type == E_PLUCK) {
        // excite each string with a burst of filtered noise
        float base = TYPE_BASE[type] + semi + tr.eff[S_TUNE] * 48.f - 24.f;
        int ch = ival(tr.eff[S_AUX], 7), nv = ch && tr.arpLeft == 0 ? NSUB : 1;
        float bright = 0.08f + 0.9f * tr.eff[S_TIMBRE];
        for (int k = 0; k < nv; k++) {
            Sub& s = v.sub[k];
            float f = mtof(base + float(nv > 1 ? CHORDS[ch][k] : 0));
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
    int type = engineType(p);
    float tim = e[S_TIMBRE], chr = e[S_CHAR], aux = e[S_AUX];
    if (type == E_BASSKICK) v.env.set(atkSec(e[8 + V_ATK]), tailSec(aux), 0.f, decSec(e[8 + V_REL]));
    else if (type == E_HIHAT) v.env.set(atkSec(e[8 + V_ATK]), decSec(e[8 + V_DEC]) * openMul(chr), e[8 + V_SUS], decSec(e[8 + V_REL]));
    else v.env.set(atkSec(e[8 + V_ATK]), decSec(e[8 + V_DEC]), e[8 + V_SUS], decSec(e[8 + V_REL]));
    if (v.env.st == ADSR::IDLE && v.env.v == 0.f) {  // silent voice: skip the work
        tr.meter *= 0.9f;
        return;
    }

    if (v.glide > 0.f) v.curSemi += (v.tgtSemi - v.curSemi) * (1.f - std::exp(-float(n) / (v.glide * SR)));
    else v.curSemi = v.tgtSemi;

    bool drum = isDrum(type);
    float tune = e[S_TUNE] * 48.f - 24.f;
    float note = TYPE_BASE[type] + v.curSemi + tune;
    float freq = mtof(note);
    float dt = freq / SR;
    float cut = cutoffHz(e[S_CUTOFF]);
    float reso = e[S_RESO];
    float k = 2.f - 1.9f * reso;
    float drive = 1.f + e[S_DRIVE] * e[S_DRIVE] * 10.f;
    int ch = hasChord(type) && tr.arpLeft == 0 ? ival(aux, 7) : 0;  // the arpeggiator plays single notes
    int nv = ch ? NSUB : 1;
    float gain = TYPE_GAIN[type] * e[8 + V_VOL] * 1.4f * v.vel * (nv > 1 ? 0.5f : 1.f);
    float muteTarget = p.mute ? 0.f : 1.f;

    float sdt[NSUB];
    for (int j = 0; j < nv; j++) sdt[j] = mtof(note + float(CHORDS[ch][j]) + (j ? 0.06f * float(j) * (j % 2 ? 1.f : -1.f) : 0.f)) / SR;
    float penvCoef = std::exp(-1.f / ((0.004f + 0.12f * chr * chr) * SR));
    float clickSec = type == E_PERC || type == E_TOM ? 0.03f : type == E_SHAKER ? 0.01f + 0.08f * chr
                   : type == E_COWBELL ? 0.02f : 0.0025f;
    float clickCoef = std::exp(-1.f / (clickSec * SR));
    bool crushes = isDrum(type) && type != E_BASSKICK;
    // drums
    float snPitchCoef = std::exp(-1.f / (0.02f * SR));
    float snBodyCoef = std::exp(-1.f / ((0.04f + 0.25f * chr * chr) * SR));
    float rimCoef = std::exp(-1.f / ((0.008f + 0.06f * chr) * SR));
    float tomCoef = std::exp(-1.f / (0.06f * SR));
    float zapCoef = std::exp(-1.f / ((0.003f + 0.15f * chr * chr) * SR));
    int clapGap = int((0.005f + 0.02f * tim) * SR);
    float clapRoom = (0.04f + 0.5f * chr * chr) * SR;
    // dreamy engines: slow random drift, gusts and a slow sweep, moved once per block
    float bsec = float(n) / SR;
    if (tr.rng.uni() < bsec / 0.8f) v.driftTgt = tr.rng.bi();
    if (tr.rng.uni() < bsec / 0.35f) v.gustTgt = 0.3f + 0.7f * tr.rng.uni();
    v.drift += (v.driftTgt - v.drift) * std::min(1.f, bsec / 0.6f);
    v.gust += (v.gustTgt - v.gust) * std::min(1.f, bsec / 0.25f);
    v.sweepPh += bsec * 0.07f;
    if (v.sweepPh > 1.f) v.sweepPh -= 1.f;
    float hazeDet = std::exp2(tim * 30.f / 1200.f), hazeDrift = std::exp2(v.drift * chr * 0.35f / 12.f);
    float grainRate = (3.f + tim * tim * 80.f) / SR, grainLen = grainSec(e[S_DRIVE]) * SR;
    float glassR2 = 2.f + tim * 0.76f, glassR3 = 3.f + tim * 2.4f, ring = ringSec(chr) * SR;
    float glassC[3] = {std::exp(-1.f / ring), std::exp(-1.f / (ring * 0.6f)), std::exp(-1.f / (ring * 0.35f))};
    float airK = 2.f - 1.98f * reso, airGust = 1.f - chr + chr * v.gust;
    float airMul[NSUB];
    for (int j = 0; j < NSUB; j++) airMul[j] = std::exp2(tim * std::sin(TAU * v.sweepPh + float(j)));
    int hold = crushes ? 1 + int(aux * aux * 24.f) : 1;
    float bitsQ = crushes && aux > 0.01f ? std::pow(2.f, 12.f - aux * 9.f) : 0.f;
    float ratio = FM_RATIO[ival(chr, 8)];
    float index = tim * tim * 9.f;
    float ksFb = 0.96f + 0.0398f * chr;
    float duty = 0.06f + 0.44f * tim;
    int arpEvery = chr < 0.05f ? 0 : int(SR / (8.f + chr * 42.f));
    static const float metalRatio[6] = {1.f, 1.47f, 1.98f, 2.61f, 3.24f, 4.11f};
    float spread = 0.5f + chr;
    // acid
    float acidDecCoef = std::exp(-1.f / ((v.accent ? 0.6f : 1.f) * acidDecSec(chr) * SR));
    float envAmt = tim * 5.f + (v.accent ? aux * 2.5f : 0.f);
    float acidK = 2.f - 1.97f * reso;
    float dist = 1.f + e[S_DRIVE] * e[S_DRIVE] * 14.f;
    if (type == E_ACID && v.accent) gain *= 1.f + 0.7f * aux;
    // bassline
    float warmth = 1.f + e[S_DRIVE] * 4.f;

    float peak = 0.f;
    for (int s = 0; s < n; s++) {
        if (v.gateLeft > 0 && --v.gateLeft == 0) v.env.off();
        float amp = v.env.tick();
        v.age++;
        float x = 0.f;
        switch (type) {
            case E_BASSLINE: {
                Osc& o = v.sub[0].o;
                float ph = o.ph;
                float sine = std::sin(TAU * ph), tri = 4.f * std::fabs(ph - 0.5f) - 1.f;
                float osc;
                if (tim < 0.5f) osc = sine + (tri - sine) * tim * 2.f;
                else {
                    float saw = 2.f * ph - 1.f - polyblep(ph, dt);
                    osc = tri + (saw - tri) * (tim - 0.5f) * 2.f;
                }
                o.adv(dt);
                x = osc + v.subOsc.sine(dt * 0.5f) * aux * 0.9f;
                v.f.process(x, cut * (1.f + 0.6f * amp), k);
                x = softclip(v.f.lp * warmth) / std::min(warmth, 1.6f);
                break;
            }
            case E_ACID: {
                Osc& o = v.sub[0].o;
                float saw = 2.f * o.ph - 1.f - polyblep(o.ph, dt);
                o.adv(dt);
                v.fenv *= acidDecCoef;
                float fc = std::min(cut * std::exp2(v.fenv * envAmt), 16000.f);
                v.f.process(saw, fc, acidK);
                v.lp1 += (v.f.lp - v.lp1) * std::min(1.f, TAU * fc / SR);  // third pole: 18 dB like the diode ladder
                x = softclip(v.lp1 * dist * 1.5f) * (1.f / std::sqrt(dist));
                break;
            }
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
            case E_BASSKICK: {
                v.penv *= penvCoef;
                v.clickEnv *= clickCoef;
                float f = freq * (1.f + tim * 6.f * v.penv);
                x = v.sub[0].o.sine(f / SR) + tr.rng.bi() * v.clickEnv * reso * 1.2f;
                x = softclip(x * drive);
                v.f.process(x, cut, 1.4f);
                x = v.f.lp;
                break;
            }
            case E_SNARE: {  // two drum-head modes with a pitch drop, plus filtered noise (the wires)
                v.penv *= snPitchCoef;
                v.fenv *= snBodyCoef;
                float f = freq * (1.f + 0.6f * v.penv) / SR;
                float body = 0.65f * v.sub[0].o.sine(f) + 0.35f * v.sub[1].o.sine(f * 1.63f);
                v.f.process(tr.rng.bi(), cut, k);
                float wires = (v.f.hp + v.f.bp) * 0.6f;
                x = softclip((body * v.fenv * (1.f - 0.5f * tim) + wires * tim * 1.3f) * drive);
                break;
            }
            case E_CLAP: {  // three quick bursts of band-passed noise, then a short room tail
                int a = v.age;
                float ce = a < 3 * clapGap ? std::exp(-float(a % std::max(1, clapGap)) / (0.0025f * SR))
                                           : 0.7f * std::exp(-float(a - 3 * clapGap) / clapRoom);
                v.f.process(tr.rng.bi(), cut, k);
                x = softclip(v.f.bp * ce * 2.5f * drive);
                break;
            }
            case E_HIHAT: {  // six square waves at the classic analog ratios, mixed with noise, high-passed
                static const float hatRatio[6] = {1.f, 1.483f, 1.8f, 2.546f, 2.63f, 3.897f};
                float f0 = dt * 0.786f, metal = 0.f;
                for (int j = 0; j < 6; j++) metal += v.metal[j].pulse(f0 * hatRatio[j], 0.5f);
                x = metal * (1.f / 6.f) * tim + tr.rng.bi() * (1.f - tim) * 0.7f;
                v.f.process(x, cut, k);
                x = softclip(v.f.hp * drive * 1.4f);
                break;
            }
            case E_RIM: {  // two short high tones and a click through a band-pass
                v.fenv *= rimCoef;
                v.clickEnv *= clickCoef;
                float tone = (v.sub[0].o.sine(dt) + 0.6f * v.sub[1].o.sine(dt * 2.73f)) * v.fenv;
                v.f.process(tone + tr.rng.bi() * v.clickEnv * tim, cut, k);
                x = softclip((v.f.bp * 1.5f + tone * 0.3f) * drive);
                break;
            }
            case E_TOM: {  // a falling sine with a breath of noise on the skin
                v.penv *= tomCoef;
                v.clickEnv *= clickCoef;
                x = v.sub[0].o.sine(dt * (1.f + chr * 2.f * v.penv)) + tr.rng.bi() * tim * 0.4f * v.clickEnv;
                v.f.process(x, cut, k);
                x = softclip(v.f.lp * drive);
                break;
            }
            case E_COWBELL: {  // two detuned squares through a band-pass, with a hard first strike
                v.clickEnv *= clickCoef;
                x = 0.5f * (v.sub[0].o.pulse(dt, 0.5f) + v.sub[1].o.pulse(dt * (1.3f + 0.4f * tim), 0.5f));
                v.f.process(x, cut, k);
                x = softclip(v.f.bp * 2.f * drive) * (1.f + chr * 2.f * v.clickEnv);
                break;
            }
            case E_SHAKER: {  // noise in random grains, with a swelling start
                v.clickEnv *= clickCoef;
                if (--v.arpCount <= 0) {
                    v.lp1 = tr.rng.uni() < 1.f - tim * 0.8f ? 1.f : 0.15f;
                    v.arpCount = 1 + int(tim * tim * 300.f);
                }
                v.f.process(tr.rng.bi() * v.lp1, cut, k);
                x = softclip(v.f.hp * drive) * (1.f - chr * v.clickEnv);
                break;
            }
            case E_ZAP: {  // a sine thrown down from very high: lasers, glitch drops
                v.penv *= zapCoef;
                x = v.sub[0].o.sine(dt * (1.f + tim * 40.f * v.penv));
                v.f.process(x, cut, k);
                x = softclip(v.f.lp * drive);
                break;
            }
            case E_HAZE: {  // two detuned saws per note, wandering slowly out of tune
                for (int j = 0; j < nv; j++) {
                    Sub& sb = v.sub[j];
                    float d = sdt[j] * hazeDrift, d1 = d * hazeDet, d2 = d / hazeDet;
                    float s1 = 2.f * sb.o.ph - 1.f - polyblep(sb.o.ph, d1);
                    float s2 = 2.f * sb.m.ph - 1.f - polyblep(sb.m.ph, d2);
                    sb.o.adv(d1);
                    sb.m.adv(d2);
                    x += (s1 + s2) * 0.5f;
                }
                if (nv == 1) x += v.subOsc.sine(dt * 0.5f) * 0.3f;
                v.f.process(x, cut, k);
                x = softclip(v.f.lp * drive);
                break;
            }
            case E_CLOUD: {  // short sine grains around the chord, scattered over octaves
                if (tr.rng.uni() < grainRate) {
                    for (auto& g : v.grain) {
                        if (g.on) continue;
                        static const float SPRAY[6] = {0.f, 12.f, -12.f, 7.f, 19.f, 24.f};
                        int j = int(tr.rng.next() % uint32_t(nv));
                        float semi = tr.rng.uni() < chr ? SPRAY[1 + tr.rng.next() % 5] : 0.f;
                        g = {tr.rng.uni(), sdt[j] * std::exp2(semi / 12.f), 0.f, grainLen, 0.4f + 0.6f * tr.rng.uni(), true};
                        break;
                    }
                }
                for (auto& g : v.grain) {
                    if (!g.on) continue;
                    float w = std::sin(PI * g.pos / g.len);
                    x += std::sin(TAU * g.ph) * w * w * g.amp;
                    g.ph += g.dt;
                    if (g.ph >= 1.f) g.ph -= 1.f;
                    if (++g.pos >= g.len) g.on = false;
                }
                v.f.process(x, cut, k);
                x = softclip(v.f.lp * 0.8f);
                break;
            }
            case E_GLASS: {  // three ringing modes per note, from harmonic to bell-like
                for (int j = 0; j < nv; j++) {
                    Sub& sb = v.sub[j];
                    float* m = v.mode[j];
                    x += std::sin(TAU * sb.o.ph) * m[0] + 0.5f * std::sin(TAU * sb.m.ph) * m[1] +
                         0.3f * std::sin(TAU * v.metal[j].ph) * m[2];
                    sb.o.adv(sdt[j]);
                    sb.m.adv(sdt[j] * glassR2);
                    v.metal[j].adv(sdt[j] * glassR3);
                    for (int q = 0; q < 3; q++) m[q] *= glassC[q];
                }
                v.f.process(x, cut, k);
                x = softclip(v.f.lp * drive);
                break;
            }
            case E_AIR: {  // noise through resonant bands at the chord notes: wind, breath, whistles
                float nz = tr.rng.bi();
                for (int j = 0; j < nv; j++) {
                    v.band[j].process(nz, sdt[j] * SR * airMul[j], airK);
                    x += v.band[j].bp;
                }
                v.f.process(x * airGust, cut, 1.4f);
                x = softclip(v.f.lp * drive);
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
        if (crushes) {  // per-track crush: sample-rate and bit reduction
            if (--v.holdCount <= 0) { v.hold = bitsQ > 0.f ? std::round(x * bitsQ) / bitsQ : x; v.holdCount = hold; }
            x = v.hold;
        }
        tr.muteGain += (muteTarget - tr.muteGain) * 0.002f;
        x *= amp * gain * tr.muteGain;
        dry[s] += x;
        dsend[s] += x * e[LK_DLY];
        rsend[s] += x * e[LK_REV];
        peak = std::max(peak, std::fabs(x));
    }
    (void)drum;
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
    bool scat = scatter && !glitch;
    if (scat && !scatterWas) { sW0 = gL.w; sSeed = rng.next() | 1u; }
    if (scat && (!scatterWas || scatterType != sTypeWas)) sPos = 0;
    scatterWas = scat;
    sTypeWas = scatterType;
    int unit = std::max(64, std::min(int(sp16), gL.mask / 9));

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

        if (!scat) { gL.write(L); gR.write(R); }  // while scattering, the captured bar stays as it was
        if (scat) {
            float src, env;
            switch (scatterType & 3) {
                case 0: {  // stutter: the last 1/16 repeated, gated in 1/32s
                    int in = sPos % unit, half = std::max(1, unit / 2), loc = sPos % half;
                    float open = float(half) * 0.6f;
                    src = float(sW0 - unit + in);
                    env = float(loc) < open ? std::min(1.f, std::min(float(loc), open - float(loc)) / 48.f) : 0.f;
                    break;
                }
                case 1: {  // reverse: the last beat played backwards
                    int len = 4 * unit, in = sPos % len;
                    src = float(sW0 - 1 - in);
                    env = std::min(1.f, float(std::min(in, len - in)) / 48.f);
                    break;
                }
                case 2: {  // slow: the last 1/8 at half speed, an octave down
                    float len = float(2 * unit), pos = std::fmod(float(sPos) * 0.5f, len);
                    src = float(sW0) - len + pos;
                    env = std::min(1.f, std::min(pos, len - pos) / 24.f);
                    break;
                }
                default: {  // shuffle: the last half bar in 1/16 slices, in a new order, some reversed
                    int k = sPos / unit, in = sPos % unit;
                    uint32_t h = hash32(uint32_t(k) * 0x9E3779B9u ^ sSeed);
                    int slice = int(h % 8u);
                    bool rev = ((h >> 8) & 3u) == 0u;
                    src = float(sW0 - 8 * unit + slice * unit + (rev ? unit - 1 - in : in));
                    env = std::min(1.f, float(std::min(in, unit - in)) / 48.f);
                    break;
                }
            }
            int i0 = int(std::floor(src));
            float fr = src - float(i0);
            float l0 = gL.b[i0 & gL.mask], l1 = gL.b[(i0 + 1) & gL.mask];
            float r0 = gR.b[i0 & gR.mask], r1 = gR.b[(i0 + 1) & gR.mask];
            L = (l0 + (l1 - l0) * fr) * env;
            R = (r0 + (r1 - r0) * fr) * env;
            sPos++;
        }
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
        scope[scopeW] = 0.5f * (L + R);
        scopeW = (scopeW + 1) & (SCOPE_N - 1);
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
                for (auto& tr : t) { tr.count = 0; tr.next = double(bar) * barLen; tr.ratchLeft = 0; tr.arpLeft = 0; }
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
                    playNote(i, tr.ratchSemi, tr.ratchVel, -1);
                    tr.ratchLeft--;
                    tr.ratchNext += tr.ratchInterval;
                }
                if (tr.arpLeft > 0 && now >= tr.arpNext) {
                    if (now - tr.arpNext > SR) tr.arpNext = now;
                    arpNote(i);
                    tr.arpLeft--;
                    tr.arpNext += tr.arpInterval;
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
    fprintf(f, "SINUSBOX 6\nBPM %.2f\nLIVE %d\n", double(bpm), live);
    for (int i = 0; i < NTRACKS; i++) fprintf(f, "REG %d %llu %u\n", i, (unsigned long long)t[i].reg, t[i].cartSeed);
    for (int sc = 0; sc < 2; sc++) {
        const Scene& S = scene[sc];
        fprintf(f, "SCENE %d\nFX", sc);
        for (float x : S.fx) fprintf(f, " %.5f", double(x));
        fprintf(f, "\n");
        for (int i = 0; i < NTRACKS; i++) {
            const TrackParams& p = S.tp[i];
            fprintf(f, "MUTE %d %d\n", i, p.mute ? 1 : 0);
            const float* arrs[5] = {p.snd, p.seq, p.env, p.lfo, p.arp};
            const char* tags[5] = {"SND", "SEQ", "ENV", "LFO", "ARP"};
            for (int a = 0; a < 5; a++) {
                fprintf(f, "%s %d", tags[a], i);
                for (int k = 0; k < 8; k++) fprintf(f, " %.5f", double(arrs[a][k]));
                fprintf(f, "\n");
            }
            fprintf(f, "SEND %d %.5f %.5f\n", i, double(p.send[0]), double(p.send[1]));
            fprintf(f, "TYPE %d %s\n", i, TYPE_NAME[engineType(p)]);  // by name: safe when engines are added
            for (int s = 0; s < NSTEPS; s++)
                for (int k = 0; k < NLOCK; k++)
                    if (p.lock[s][k] >= 0.f) fprintf(f, "LOCK %d %d %d %.5f\n", i, s, k, double(p.lock[s][k]));
        }
    }
    fclose(f);
    return true;
}

// Files before version 6 knew at most 32 steps: LENGTH 1..32, DENS 0..32 (hits, or a density in 32nds)
// and ROTATE 0..31 / HITS B 0..32. Same values, new scale: the song plays exactly as before.
static void upgradeSeq32(float* q) {
    int m = ival(q[Q_MODE], M_COUNT), d = ival(q[Q_DENS], 33);
    q[Q_LEN] = steps(ival(q[Q_LEN], 32), NSTEPS);
    q[Q_DENS] = steps(hitMode(m) ? d : 2 * d, NSTEPS + 1);
    if (m == M_EUCL) q[Q_ROT] = steps(ival(q[Q_ROT], 32), NSTEPS);
    if (m == M_LOGIC) q[Q_ROT] = steps(ival(q[Q_ROT], 33), NSTEPS + 1);
}

bool Engine::load(const char* path) {
    FILE* f = fopen(path, "r");
    if (!f) return false;
    char line[512];
    if (!fgets(line, sizeof line, f)) { fclose(f); return false; }
    // version 2: six tracks and eight engines. Tracks 7 and 8 come from the example song, muted.
    int ver = 0;
    if (sscanf(line, "SINUSBOX %d", &ver) != 1 || ver < 2 || ver > 6) { fclose(f); return false; }
    bool v2 = ver == 2;
    if (v2) defaults();
    for (auto& S : scene)
        for (auto& p : S.tp) { p.clearLocks(); if (!v2) std::fill(p.arp, p.arp + 8, 0.f); }
    if (v2)
        for (auto& S : scene) {
            S.tp[6].mute = S.tp[7].mute = true;
            for (int i = 0; i < 6; i++) std::fill(S.tp[i].arp, S.tp[i].arp + 8, 0.f);
        }
    // engine numbers of older files
    static const int V2_TYPE[8] = {E_KICK, E_METAL, E_PERC, E_VA, E_FM, E_WAVE, E_PLUCK, E_CHIP};
    static const int V3_TYPE[11] = {E_BASSLINE, E_ACID, E_KICK, E_BASSKICK, E_METAL, E_PERC,
                                    E_VA, E_FM, E_WAVE, E_PLUCK, E_CHIP};
    queued = -1;
    int sc = 0;
    while (fgets(line, sizeof line, f)) {
        int i, a, c;
        unsigned long long u1;
        unsigned u2;
        float x[F_COUNT], val, val2;
        char tag[16];
        if (sscanf(line, "BPM %f", &val) == 1) bpm = std::max(40.f, std::min(240.f, val));
        else if (sscanf(line, "LIVE %d", &a) == 1) live = a & 1;
        else if (sscanf(line, "SCENE %d", &a) == 1) sc = a & 1;
        else if (sscanf(line, "REG %d %llu %u", &i, &u1, &u2) == 3 && i >= 0 && i < NTRACKS) { t[i].reg = u1; t[i].cartSeed = u2; }
        else if (sscanf(line, "FX %f %f %f %f %f %f %f %f %f %f", &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6], &x[7],
                        &x[8], &x[9]) == F_COUNT)
            for (int k = 0; k < F_COUNT; k++) scene[sc].fx[k] = clamp01(x[k]);
        else if (sscanf(line, "TYPE %d %15s", &i, tag) == 2 && i >= 0 && i < NTRACKS) {
            for (int k = 0; k < E_COUNT; k++)
                if (!strcmp(tag, TYPE_NAME[k])) scene[sc].tp[i].snd[S_TYPE] = steps(k, E_COUNT);
        } else if (sscanf(line, "MUTE %d %d", &i, &a) == 2 && i >= 0 && i < NTRACKS) scene[sc].tp[i].mute = a != 0;
        else if (sscanf(line, "SEND %d %f %f", &i, &val, &val2) == 3 && i >= 0 && i < NTRACKS) {
            scene[sc].tp[i].send[0] = clamp01(val);
            scene[sc].tp[i].send[1] = clamp01(val2);
        } else if (sscanf(line, "LOCK %d %d %d %f", &i, &a, &c, &val) == 4 && i >= 0 && i < NTRACKS && a >= 0 &&
                   a < NSTEPS && c >= 0 && c < NLOCK)
            scene[sc].tp[i].lock[a][c] = clamp01(val);
        else if (sscanf(line, "%15s %d %f %f %f %f %f %f %f %f", tag, &i, &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6],
                        &x[7]) == 10 && i >= 0 && i < NTRACKS) {
            TrackParams& p = scene[sc].tp[i];
            float* dst = !strcmp(tag, "SND") ? p.snd : !strcmp(tag, "SEQ") ? p.seq : !strcmp(tag, "ENV") ? p.env
                       : !strcmp(tag, "LFO") ? p.lfo : !strcmp(tag, "ARP") ? p.arp : nullptr;
            if (dst) for (int k = 0; k < 8; k++) dst[k] = clamp01(x[k]);
            if (ver == 2 && dst == p.snd) p.snd[S_TYPE] = steps(V2_TYPE[ival(x[0], 8)], E_COUNT);
            if (ver == 3 && dst == p.snd) p.snd[S_TYPE] = steps(V3_TYPE[ival(x[0], 11)], E_COUNT);
            if (ver == 4 && dst == p.snd) p.snd[S_TYPE] = steps(ival(x[0], 19), E_COUNT);
            if (ver <= 5 && dst == p.seq) upgradeSeq32(p.seq);
        }
    }
    fclose(f);
    for (int i = 0; i < NTRACKS; i++) computeEff(i);
    return true;
}
