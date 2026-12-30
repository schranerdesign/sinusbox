#include "engine.h"

#include <cstdio>
#include <cstring>

// ---------------------------------------------------------------- tables

static const float RATE_MUL[8] = {0.5f, 2.f / 3.f, 1.f, 4.f / 3.f, 2.f, 4.f, 8.f, 16.f};
static const char* RATE_NAME[8] = {"1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4", "1/2", "1/1"};
static const char* MODE_NAME[M_COUNT] = {"EUCLID", "TURING", "LOGIC", "CHAOS"};
static const char* OP_NAME[5] = {"AND", "OR", "XOR", "NAND", "A-B"};
static const float DTIME_MUL[6] = {1, 2, 3, 4, 6, 8};
static const char* DTIME_NAME[6] = {"1/16", "1/8", "3/16", "1/4", "3/8", "1/2"};
static const char* SCALE_NAME[6] = {"MINOR", "DORIAN", "PHRYG", "MAJOR", "PENTA", "CHROM"};
static const int SCALES[6][12] = {
    {0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10}, {0, 1, 3, 5, 7, 8, 10},
    {0, 2, 4, 5, 7, 9, 11}, {0, 3, 5, 7, 10},       {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}};
static const int SCALE_LEN[6] = {7, 7, 7, 7, 5, 12};
static const char* NOTE_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char* CHORD_NAME[6] = {"MIN7", "MIN9", "MIN11", "SUS4", "MINOR", "FIFTH"};
static const int CHORDS[6][4] = {{0, 3, 7, 10}, {0, 3, 10, 14}, {0, 7, 10, 17},
                                 {0, 5, 7, 12}, {0, 3, 7, 12},  {0, 7, 12, 19}};
static const float BLIP_RATIO[8] = {0.5f, 1.f, 1.414f, 2.f, 2.5f, 3.f, 3.5f, 7.f};
static const char* BLIP_RATIO_NAME[8] = {"0.5", "1", "1.41", "2", "2.5", "3", "3.5", "7"};
static const char* ENGINE_NAME[E_COUNT] = {"KICK", "HAT", "BASS", "CHORD", "BLIP"};
static const float ENGINE_BASE[E_COUNT] = {31.f, 56.f, 36.f, 48.f, 60.f};  // midi
static const float ENGINE_GAIN[E_COUNT] = {0.95f, 0.32f, 0.55f, 0.30f, 0.30f};

// ---------------------------------------------------------------- helpers

int ival(float v, int steps) {
    int r = int(std::lround(v * float(steps - 1)));
    return r < 0 ? 0 : (r > steps - 1 ? steps - 1 : r);
}
int seqMode(const Track& t) { return ival(t.seq[Q_MODE], M_COUNT); }
int seqLen(const Track& t) { return ival(t.seq[Q_LEN], 32) + 1; }
const char* engineName(EngineType e) { return ENGINE_NAME[e]; }
const char* scaleName(const Engine& e) { return SCALE_NAME[ival(e.fx[F_SCALE], 6)]; }
const char* rootName(const Engine& e) { return NOTE_NAME[ival(e.fx[F_ROOT], 12)]; }

bool euclid(int i, int len, int hits, int rot) {
    if (hits <= 0 || len <= 0) return false;
    int j = (i + rot) % len;
    return (j * hits) % len < hits;
}

static bool charIsDiscrete(const Track& t) { return t.engine == E_CHORD || t.engine == E_BLIP; }

// Snap a semitone offset down to the nearest note of the current scale.
static int snapToScale(int semi, int scale) {
    int oct = semi / 12, rem = semi % 12, best = 0;
    for (int k = 0; k < SCALE_LEN[scale]; k++)
        if (SCALES[scale][k] <= rem) best = SCALES[scale][k];
    return oct * 12 + best;
}

static float tuneSemis(float v) { return float(ival(v, 49) - 24); }
static float cutoffHz(float v) { return 20.f * std::pow(1000.f, v); }
static float atkSec(float v) { return 0.001f * std::pow(2000.f, v); }
static float decSec(float v) { return 0.005f * std::pow(800.f, v); }
static float gateSteps(float v) { return 0.05f * std::pow(80.f, v); }

// ---------------------------------------------------------------- metadata

int paramSteps(const Track& t, int page, int i) {
    switch (page) {
        case PG_SND:
            if (i == S_TUNE) return 49;
            if (i == S_CHAR && t.engine == E_CHORD) return 6;
            if (i == S_CHAR && t.engine == E_BLIP) return 8;
            return 0;
        case PG_SEQ: {
            int m = seqMode(t);
            switch (i) {
                case Q_MODE: return M_COUNT;
                case Q_LEN: return 32;
                case Q_DENS: return 33;
                case Q_ROT: return m == M_EUCL ? 32 : (m == M_LOGIC ? 33 : 0);
                case Q_MUT: return m == M_LOGIC ? 5 : 0;
                case Q_RANGE: return 25;
                case Q_RATE: return 8;
            }
            return 0;
        }
        case PG_FX:
            if (i == F_DTIME) return 6;
            if (i == F_SCALE) return 6;
            if (i == F_ROOT) return 12;
            return 0;
    }
    return 0;
}

const char* paramLabel(const Track& t, int page, int i) {
    static const char* timbre[E_COUNT] = {"PUNCH", "NOISE", "WAVE", "DETUNE", "INDEX"};
    static const char* chr[E_COUNT] = {"SWEEP", "DECIM", "F.ENV", "CHORD", "RATIO"};
    static const char* snd[8] = {"TUNE", "", "CUTOFF", "RESO", "DRIVE", "", "DELAY", "REVERB"};
    static const char* env[8] = {"ATTACK", "DECAY", "SUSTN", "RELEASE", "GATE", "VOLUME", "EVOLVE", "SPEED"};
    static const char* fx[8] = {"D.TIME", "D.FDBK", "D.TONE", "R.SIZE", "SWING", "CRUSH", "SCALE", "ROOT"};
    switch (page) {
        case PG_SND:
            if (i == S_TIMBRE) return timbre[t.engine];
            if (i == S_CHAR) return chr[t.engine];
            return snd[i];
        case PG_SEQ: {
            int m = seqMode(t);
            switch (i) {
                case Q_MODE: return "MODE";
                case Q_LEN: return "LENGTH";
                case Q_DENS: return m == M_EUCL ? "HITS" : (m == M_LOGIC ? "HITS A" : "DENS");
                case Q_ROT: return m == M_EUCL ? "ROTATE" : m == M_LOGIC ? "HITS B" : m == M_TURING ? "OCTAVE" : "SEED";
                case Q_MUT: return m == M_LOGIC ? "LOGIC" : m == M_CHAOS ? "CHAOS" : "MUTATE";
                case Q_RATCH: return "RATCHET";
                case Q_RANGE: return "RANGE";
                case Q_RATE: return "RATE";
            }
            return "";
        }
        case PG_ENV: return env[i];
        case PG_FX: return fx[i];
    }
    return "";
}

static std::string pct(float v) { char b[16]; snprintf(b, sizeof b, "%d%%", int(std::lround(v * 100.f))); return b; }
static std::string secs(float s) {
    char b[16];
    if (s < 1.f) snprintf(b, sizeof b, "%dMS", int(std::lround(s * 1000.f)));
    else snprintf(b, sizeof b, "%.2fS", s);
    return b;
}

std::string paramText(const Engine& e, const Track& t, int page, int i, float v) {
    char b[24];
    int n = paramSteps(t, page, i);
    switch (page) {
        case PG_SND:
            switch (i) {
                case S_TUNE: snprintf(b, sizeof b, "%+d", int(tuneSemis(v))); return b;
                case S_CUTOFF: {
                    float hz = cutoffHz(v);
                    if (hz < 1000.f) snprintf(b, sizeof b, "%dHZ", int(hz));
                    else snprintf(b, sizeof b, "%.1fK", hz / 1000.f);
                    return b;
                }
                case S_CHAR:
                    if (t.engine == E_CHORD) return CHORD_NAME[ival(v, n)];
                    if (t.engine == E_BLIP) return BLIP_RATIO_NAME[ival(v, n)];
                    return pct(v);
            }
            return pct(v);
        case PG_SEQ: {
            int m = seqMode(t), len = seqLen(t);
            switch (i) {
                case Q_MODE: return MODE_NAME[ival(v, n)];
                case Q_LEN: snprintf(b, sizeof b, "%d", ival(v, n) + 1); return b;
                case Q_DENS:
                    if (m == M_EUCL || m == M_LOGIC) { snprintf(b, sizeof b, "%d", std::min(ival(v, n), len)); return b; }
                    return pct(ival(v, n) / 32.f);
                case Q_ROT:
                    if (m == M_EUCL) { snprintf(b, sizeof b, "%d", ival(v, n) % len); return b; }
                    if (m == M_LOGIC) { snprintf(b, sizeof b, "%d", std::min(ival(v, n), std::max(1, len - 1))); return b; }
                    return pct(v);
                case Q_MUT:
                    if (m == M_LOGIC) return OP_NAME[ival(v, n)];
                    if (m == M_CHAOS) { snprintf(b, sizeof b, "%.2f", 3.4f + 0.6f * v); return b; }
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
                case V_GATE: snprintf(b, sizeof b, "%.2f", gateSteps(v)); return b;
            }
            return pct(v);
        case PG_FX:
            switch (i) {
                case F_DTIME: return DTIME_NAME[ival(v, n)];
                case F_DFDBK: return pct(v * 1.1f);
                case F_SWING: return pct(0.5f + 0.25f * v);
                case F_SCALE: return SCALE_NAME[ival(v, n)];
                case F_ROOT: return NOTE_NAME[ival(v, n)];
            }
            return pct(v);
    }
    (void)e;
    return "";
}

// ---------------------------------------------------------------- setup

void Engine::init() {
    dl.init(17); dr.init(17);
    gL.init(17); gR.init(17);
    rev.init();
    for (int i = 0; i < NTRACKS; i++) {
        t[i].rng.s = 0x1234567u * (i + 1) + 99u;
        for (auto& row : t[i].lock)
            for (float& l : row) l = NO_LOCK;
    }
}

static void setv(float* a, std::initializer_list<float> v) { int i = 0; for (float x : v) a[i++] = x; }
static float steps(int value, int n) { return float(value) / float(n - 1); }

void Engine::defaults() {
    bpm = 120.f;
    //       DTIME            FDBK  TONE  SIZE SWING CRUSH SCALE  ROOT
    setv(fx, {steps(2, 6), 0.62f, 0.42f, 0.72f, 0.12f, 0.f, 0.f, steps(5, 12)});

    struct Def { EngineType e; std::initializer_list<float> snd, seq, env; uint32_t reg; };
    // seq: MODE LEN DENS ROT MUT RATCH RANGE RATE
    const Def defs[NTRACKS] = {
        {E_KICK,  {0.5f, 0.45f, 0.72f, 0.1f, 0.25f, 0.35f, 0.f, 0.04f},
                  {steps(M_EUCL, 4), steps(15, 32), steps(4, 33), 0.f, 0.f, 0.f, 0.f, steps(2, 8)},
                  {0.f, 0.48f, 0.f, 0.3f, 0.3f, 0.85f, 0.1f, 0.3f}, 0xACE1u},
        {E_HAT,   {0.5f, 0.6f, 0.8f, 0.3f, 0.1f, 0.08f, 0.08f, 0.1f},
                  {steps(M_TURING, 4), steps(15, 32), steps(18, 33), 0.f, 0.25f, 0.12f, steps(4, 25), steps(2, 8)},
                  {0.f, 0.22f, 0.f, 0.15f, 0.08f, 0.5f, 0.4f, 0.4f}, 0x5A3Cu},
        {E_BASS,  {0.5f, 0.2f, 0.3f, 0.35f, 0.3f, 0.4f, 0.1f, 0.05f},
                  {steps(M_TURING, 4), steps(15, 32), steps(11, 33), 0.1f, 0.2f, 0.05f, steps(7, 25), steps(2, 8)},
                  {0.02f, 0.3f, 0.4f, 0.25f, 0.4f, 0.6f, 0.3f, 0.25f}, 0x9D2Bu},
        {E_CHORD, {0.5f, 0.3f, 0.36f, 0.2f, 0.1f, 0.f, 0.7f, 0.5f},
                  {steps(M_EUCL, 4), steps(15, 32), steps(3, 33), steps(2, 32), 0.f, 0.f, 0.f, steps(2, 8)},
                  {0.f, 0.26f, 0.08f, 0.35f, 0.2f, 0.55f, 0.5f, 0.2f}, 0x1F0Fu},
        {E_BLIP,  {0.5f, 0.4f, 0.6f, 0.2f, 0.15f, steps(3, 8), 0.6f, 0.5f},
                  {steps(M_CHAOS, 4), steps(31, 32), steps(8, 33), 0.3f, 0.8f, 0.1f, steps(12, 25), steps(2, 8)},
                  {0.f, 0.2f, 0.f, 0.2f, 0.1f, 0.4f, 0.5f, 0.5f}, 0x7777u},
    };
    for (int i = 0; i < NTRACKS; i++) {
        Track& tr = t[i];
        tr.engine = defs[i].e;
        setv(tr.snd, defs[i].snd);
        setv(tr.seq, defs[i].seq);
        setv(tr.env, defs[i].env);
        tr.reg = defs[i].reg;
        tr.mute = false;
        for (auto& row : tr.lock)
            for (float& l : row) l = NO_LOCK;
        computeEff(tr);
    }
}

void Engine::setPlaying(bool p) {
    if (p && !playing) {
        now = 0.0;
        for (auto& tr : t) { tr.count = 0; tr.next = 0.0; tr.ratchLeft = 0; }
    }
    if (!p)
        for (auto& tr : t) { tr.v.env.off(); tr.ratchLeft = 0; }
    playing = p;
}

// ---------------------------------------------------------------- editing

void Engine::edit(int ti, int page, int idx, int sign, float accel, bool lock) {
    Track& tr = t[ti];
    float* arr = page == PG_SND ? tr.snd : page == PG_SEQ ? tr.seq : page == PG_ENV ? tr.env : fx;
    int n = paramSteps(tr, page, idx);
    float delta = n ? float(sign) / float(n - 1) : float(sign) * 0.01f * accel;
    if (lock && (page == PG_SND || page == PG_ENV)) {
        int p = page == PG_SND ? idx : 8 + idx;
        float& l = tr.lock[tr.cur][p];
        float base = l >= 0.f ? l : arr[idx];
        float v = clamp01(base + delta);
        if (n) v = float(ival(v, n)) / float(n - 1);
        l = v;
        return;
    }
    float v = clamp01(arr[idx] + delta);
    if (n) v = float(ival(v, n)) / float(n - 1);
    arr[idx] = v;
}

void Engine::clearLocks(int ti) {
    for (auto& row : t[ti].lock)
        for (float& l : row) l = NO_LOCK;
}

// A nudge: new register content, plus small moves on sound and sequence.
// "wild" throws the track much further.
void Engine::impulse(int ti, bool wild) {
    Track& tr = t[ti];
    tr.reg = rng.next() | 1u;
    tr.chaosX = 0.1f + 0.8f * rng.uni();
    float amt = wild ? 0.45f : 0.12f;
    const int sndIdx[4] = {S_TIMBRE, S_CUTOFF, S_RESO, S_DRIVE};
    for (int k : sndIdx) tr.snd[k] = clamp01(tr.snd[k] + rng.bi() * amt);
    if (!charIsDiscrete(tr)) tr.snd[S_CHAR] = clamp01(tr.snd[S_CHAR] + rng.bi() * amt);
    int m = seqMode(tr), len = seqLen(tr);
    if (m == M_EUCL) tr.seq[Q_ROT] = steps(int(rng.next() % len), 32);
    if (m == M_CHAOS) tr.seq[Q_ROT] = rng.uni();
    if (wild) {
        tr.seq[Q_MODE] = steps(int(rng.next() % M_COUNT), M_COUNT);
        tr.seq[Q_DENS] = steps(2 + int(rng.next() % 9), 33);
        tr.seq[Q_MUT] = rng.uni() * 0.5f;
        if (charIsDiscrete(tr)) tr.snd[S_CHAR] = rng.uni();
    }
}

// ---------------------------------------------------------------- sequencing

void Engine::computeEff(Track& tr) {
    const float* row = tr.lock[tr.cur];
    for (int p = 0; p < NLOCK; p++) {
        float base = p < 8 ? tr.snd[p] : tr.env[p - 8];
        tr.eff[p] = row[p] >= 0.f ? row[p] : base;
    }
    float e = tr.env[V_EVO];
    tr.eff[S_TIMBRE] = clamp01(tr.eff[S_TIMBRE] + e * 0.25f * tr.evoCur[0]);
    tr.eff[S_CUTOFF] = clamp01(tr.eff[S_CUTOFF] + e * 0.30f * tr.evoCur[1]);
    if (charIsDiscrete(tr)) tr.eff[8 + V_DEC] = clamp01(tr.eff[8 + V_DEC] + e * 0.2f * tr.evoCur[2]);
    else tr.eff[S_CHAR] = clamp01(tr.eff[S_CHAR] + e * 0.2f * tr.evoCur[2]);
}

// At the end of each cycle an evolving track may change its own pattern a little.
void Engine::evolveSeq(Track& tr) {
    float e = tr.env[V_EVO];
    if (tr.rng.uni() >= e * 0.5f) return;
    int m = seqMode(tr), len = seqLen(tr);
    float s = tr.rng.uni() < 0.5f ? -1.f : 1.f;
    int what = int(tr.rng.next() % 3);
    auto bumpDens = [&] {
        int d = ival(tr.seq[Q_DENS], 33) + int(s);
        d = std::max(1, std::min(d, std::max(1, m == M_EUCL || m == M_LOGIC ? len - 1 : 28)));
        tr.seq[Q_DENS] = steps(d, 33);
    };
    switch (m) {
        case M_EUCL:
            if (what == 0) bumpDens();
            else tr.seq[Q_ROT] = steps((ival(tr.seq[Q_ROT], 32) + (s > 0 ? 1 : len - 1)) % len, 32);
            break;
        case M_TURING:
            if (what == 0) bumpDens();
            else tr.seq[Q_MUT] = clamp01(tr.seq[Q_MUT] + s * 0.04f);
            break;
        case M_LOGIC:
            if (what == 0) bumpDens();
            else if (what == 1) tr.seq[Q_ROT] = clamp01(tr.seq[Q_ROT] + s / 32.f);
            else tr.seq[Q_MUT] = steps(int(tr.rng.next() % 5), 5);
            break;
        case M_CHAOS:
            if (what == 0) bumpDens();
            else tr.seq[Q_ROT] = clamp01(tr.seq[Q_ROT] + s * 0.03f);
            break;
    }
}

void Engine::stepTrack(Track& tr, double when) {
    int len = seqLen(tr), m = seqMode(tr);
    int i = int(tr.count % uint64_t(len));
    if (i == 0 && tr.count > 0) evolveSeq(tr);
    tr.cur = i;

    // shift register: rotate, maybe flip the wrapping bit
    uint32_t mask = len >= 32 ? 0xFFFFFFFFu : ((1u << len) - 1u);
    float mut = (m == M_EUCL || m == M_TURING) ? tr.seq[Q_MUT] : 0.f;
    uint32_t bit = (tr.reg >> (len - 1)) & 1u;
    if (tr.rng.uni() < mut * mut) bit ^= 1u;
    tr.reg = ((tr.reg << 1) | bit) & mask;
    if (tr.reg == 0u) tr.reg = 0x5u & mask ? 0x5u & mask : 1u;

    float pitch = len >= 8 ? float((tr.reg >> (len - 8)) & 0xFFu) / 255.f : float(tr.reg) / float(mask);
    float gateVal = float(hash32(tr.reg * 2u + 1u) >> 8) / 16777216.f;
    float vel = (hash32(tr.reg + 77u) & 1u) ? 1.f : 0.72f;
    int dens = ival(tr.seq[Q_DENS], 33);
    bool gate = false;
    int octave = 0;

    switch (m) {
        case M_EUCL:
            gate = euclid(i, len, std::min(dens, len), ival(tr.seq[Q_ROT], 32) % len);
            break;
        case M_TURING:
            gate = gateVal < float(dens) / 32.f;
            if (tr.rng.uni() < tr.seq[Q_ROT] * 0.5f) octave = 12;
            break;
        case M_LOGIC: {
            int lb = std::max(1, len - 1);
            bool a = euclid(i, len, std::min(dens, len), 0);
            bool b = euclid(int(tr.count % uint64_t(lb)), lb, std::min(ival(tr.seq[Q_ROT], 33), lb), 0);
            switch (ival(tr.seq[Q_MUT], 5)) {
                case 0: gate = a && b; break;
                case 1: gate = a || b; break;
                case 2: gate = a != b; break;
                case 3: gate = !(a && b); break;
                default: gate = a && !b; break;
            }
            break;
        }
        case M_CHAOS: {
            if (i == 0) tr.chaosX = 0.05f + 0.9f * tr.seq[Q_ROT];
            float r = 3.4f + 0.6f * tr.seq[Q_MUT];
            tr.chaosX = std::min(0.999f, std::max(0.001f, r * tr.chaosX * (1.f - tr.chaosX)));
            gate = tr.chaosX > 1.f - float(dens) / 32.f;
            pitch = tr.chaosX;
            break;
        }
    }

    int range = ival(tr.seq[Q_RANGE], 25);
    int scale = ival(fx[F_SCALE], 6);
    float semi = float(snapToScale(int(pitch * float(range) + 0.5f), scale) + octave);
    if (tr.engine != E_KICK && tr.engine != E_HAT) semi += float(ival(fx[F_ROOT], 12));

    tr.histGate[i] = gate;
    tr.histPitch[i] = range > 0 ? pitch : 0.5f;

    computeEff(tr);
    if (gate) {
        trigger(tr, semi, vel);
        if (tr.rng.uni() < tr.seq[Q_RATCH] * 0.6f) {
            int n = 2 + int(tr.rng.next() % 3);
            tr.ratchLeft = n - 1;
            tr.ratchInterval = tr.stepDur / n;
            tr.ratchNext = when + tr.ratchInterval;
            tr.ratchSemi = semi;
            tr.ratchVel = vel * 0.8f;
        }
    }
}

void Engine::trigger(Track& tr, float semi, float vel) {
    Voice& v = tr.v;
    v.noteSemi = semi;
    v.vel = vel;
    v.env.on();
    v.gateLeft = int(gateSteps(tr.eff[8 + V_GATE]) * float(tr.stepDur));
    switch (tr.engine) {
        case E_KICK: v.o[0].ph = 0.f; v.penv = 1.f; v.clickEnv = 1.f; break;
        case E_BLIP: v.o[0].ph = 0.f; v.mph = 0.f; break;
        default: break;
    }
}

// ---------------------------------------------------------------- audio

void Engine::renderTrack(Track& tr, float* dry, float* dsend, float* rsend, int n) {
    // slow evolution walkers
    if (playing) {
        float period = 20.f * std::pow(0.025f, tr.env[V_SPEED]);  // 20 s .. 0.5 s
        tr.evoTimer -= float(n) / SR;
        if (tr.evoTimer <= 0.f) {
            for (float& g : tr.evoTgt) g = tr.rng.bi();
            tr.evoTimer = period * (0.5f + tr.rng.uni());
        }
        float c = std::min(1.f, float(n) / (SR * period * 0.5f));
        for (int k = 0; k < 3; k++) tr.evoCur[k] += (tr.evoTgt[k] - tr.evoCur[k]) * c;
    }
    computeEff(tr);

    Voice& v = tr.v;
    const float* e = tr.eff;
    v.env.set(atkSec(e[8 + V_ATK]), decSec(e[8 + V_DEC]), e[8 + V_SUS], decSec(e[8 + V_REL]));
    if (v.env.st == ADSR::IDLE && v.env.v == 0.f) {  // silent voice: skip the work
        tr.meter *= 0.9f;
        for (int s = 0; s < n; s++) tr.tap(0.f);
        return;
    }

    float note = ENGINE_BASE[tr.engine] + v.noteSemi + tuneSemis(e[S_TUNE]);
    float freq = mtof(note);
    float dt = freq / SR;
    float cut = cutoffHz(e[S_CUTOFF]);
    float k = 2.f - 1.9f * e[S_RESO];
    float drive = 1.f + e[S_DRIVE] * e[S_DRIVE] * 10.f;
    float tim = e[S_TIMBRE], chr = e[S_CHAR];
    float gain = ENGINE_GAIN[tr.engine] * e[8 + V_VOL] * 1.4f * v.vel;
    float muteTarget = tr.mute ? 0.f : 1.f;

    // per-engine block constants
    float penvCoef = std::exp(-1.f / ((0.004f + 0.12f * chr * chr) * SR));
    float clickCoef = std::exp(-1.f / (0.0025f * SR));
    int hold = 1 + int(chr * chr * 32.f);
    int ct = ival(chr, 6);
    float cdt[4];
    for (int j = 0; j < 4; j++) {
        static const float spread[4] = {0.f, -1.f, 1.f, -0.5f};
        cdt[j] = mtof(note + float(CHORDS[ct][j]) + spread[j] * tim * 0.25f) / SR;
    }
    float ratio = BLIP_RATIO[ival(chr, 8)];
    float index = tim * tim * 9.f;
    static const float hatRatio[6] = {1.f, 1.47f, 1.98f, 2.61f, 3.24f, 4.11f};

    float peak = 0.f;
    for (int s = 0; s < n; s++) {
        if (v.gateLeft > 0 && --v.gateLeft == 0) v.env.off();
        float amp = v.env.tick();
        float x = 0.f;
        switch (tr.engine) {
            case E_KICK: {
                v.penv *= penvCoef;
                v.clickEnv *= clickCoef;
                float f = freq * (1.f + tim * 7.f * v.penv);
                x = v.o[0].sine(f / SR) + tr.rng.bi() * v.clickEnv * tim * 0.5f;
                x = softclip(x * drive);
                v.f.process(x, cut, k);
                x = v.f.lp;
                break;
            }
            case E_HAT: {
                float metal = 0.f;
                for (int j = 0; j < 4; j++) metal += v.o[j].pulse(dt * hatRatio[j] * 4.f, 0.5f);
                metal += v.sub.pulse(dt * hatRatio[4] * 4.f, 0.5f);
                x = metal * 0.2f * (1.f - tim) + tr.rng.bi() * tim;
                v.f.process(x, cut, k);
                x = v.f.hp;
                if (--v.holdCount <= 0) { v.hold = x; v.holdCount = hold; }
                x = softclip(v.hold * drive);
                break;
            }
            case E_BASS: {
                float ph = v.o[0].ph;
                float sine = std::sin(TAU * ph);
                float saw = 2.f * ph - 1.f - polyblep(ph, dt);
                float osc;
                if (tim < 0.5f) {
                    float a = tim * 2.f;
                    osc = sine * (1.f - a) + saw * a;
                } else {
                    float a = (tim - 0.5f) * 2.f, pw = 0.5f - a * 0.4f;
                    float pulse = (ph < pw ? 1.f : -1.f) + polyblep(ph, dt) - polyblep(std::fmod(ph + 1.f - pw, 1.f), dt);
                    osc = saw * (1.f - a) + pulse * a;
                }
                v.o[0].adv(dt);
                x = osc + v.sub.sine(dt * 0.5f) * 0.4f;
                v.f.process(x, cut * std::exp2(chr * 5.f * amp), k);
                x = softclip(v.f.lp * drive);
                break;
            }
            case E_CHORD: {
                for (int j = 0; j < 4; j++) x += v.o[j].saw(cdt[j]);
                v.f.process(x * 0.3f, cut * std::exp2(3.f * amp), k);
                x = softclip(v.f.lp * drive);
                break;
            }
            case E_BLIP: {
                v.mph += dt * ratio;
                if (v.mph >= 1.f) v.mph -= 1.f;
                float mod = std::sin(TAU * v.mph) * index * amp;
                x = std::sin(TAU * v.o[0].ph + mod);
                v.o[0].adv(dt);
                v.f.process(x, cut, k);
                x = softclip(v.f.lp * drive);
                break;
            }
            default: break;
        }
        tr.muteGain += (muteTarget - tr.muteGain) * 0.002f;
        x *= amp * gain * tr.muteGain;
        tr.tap(x);
        dry[s] += x;
        dsend[s] += x * e[S_DLY];
        rsend[s] += x * e[S_REV];
        peak = std::max(peak, std::fabs(x));
    }
    tr.meter = std::max(tr.meter * 0.9f, peak);
}

void Engine::master(const float* dry, const float* ds, const float* rs, float* out, int n) {
    double sp16 = samplesPer16();
    float target = std::min(float(DTIME_MUL[ival(fx[F_DTIME], 6)] * sp16), 120000.f);
    float fb = fx[F_DFDBK] * 1.1f;
    float lpC = 1.f - std::exp(-TAU * 400.f * std::pow(20.f, fx[F_DTONE]) / SR);
    float hpC = 1.f - std::exp(-TAU * 120.f / SR);
    float size = fx[F_RSIZE];
    float crush = fx[F_CRUSH];
    float q = std::pow(2.f, 15.f - crush * 11.f);
    int crushHoldN = 1 + int(crush * crush * 16.f);

    // glitch: (re)capture a loop of the last N 16ths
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
        rev.process(rs[s] + (yl + yr) * 0.15f, size, 0.35f, rl, rr);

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

        L = softclip(L * 0.9f);
        R = softclip(R * 0.9f);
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
            float sw = fx[F_SWING] * 0.5f;
            for (auto& tr : t) {
                if (now - tr.next > SR) tr.next = now;  // e.g. after a big tempo jump
                while (now >= tr.next) {
                    int rate = ival(tr.seq[Q_RATE], 8);
                    double d = sp16 * RATE_MUL[rate];
                    if (rate == 2) d *= (tr.count % 2 == 0) ? (1.0 + sw) : (1.0 - sw);
                    tr.stepDur = d;
                    stepTrack(tr, tr.next);
                    tr.count++;
                    tr.next += d;
                }
                if (tr.ratchLeft > 0 && now >= tr.ratchNext) {
                    computeEff(tr);
                    trigger(tr, tr.ratchSemi, tr.ratchVel);
                    tr.ratchLeft--;
                    tr.ratchNext += tr.ratchInterval;
                }
            }
        }
        std::fill(dry, dry + n, 0.f);
        std::fill(ds, ds + n, 0.f);
        std::fill(rs, rs + n, 0.f);
        for (auto& tr : t) renderTrack(tr, dry, ds, rs, n);
        master(dry, ds, rs, out + 2 * done, n);
        if (playing) now += n;
        done += n;
    }
}

// ---------------------------------------------------------------- project files

bool Engine::save(const char* path) const {
    FILE* f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "GROOVEBOX 1\nBPM %.2f\nFX", bpm);
    for (float x : fx) fprintf(f, " %.5f", x);
    fprintf(f, "\n");
    for (int i = 0; i < NTRACKS; i++) {
        const Track& tr = t[i];
        fprintf(f, "TRACK %d %d %d %u\n", i, int(tr.engine), tr.mute ? 1 : 0, tr.reg);
        const float* arrs[3] = {tr.snd, tr.seq, tr.env};
        const char* tags[3] = {"SND", "SEQ", "ENV"};
        for (int a = 0; a < 3; a++) {
            fprintf(f, "%s %d", tags[a], i);
            for (int k = 0; k < 8; k++) fprintf(f, " %.5f", arrs[a][k]);
            fprintf(f, "\n");
        }
        for (int s = 0; s < NSTEPS; s++)
            for (int p = 0; p < NLOCK; p++)
                if (tr.lock[s][p] >= 0.f) fprintf(f, "LOCK %d %d %d %.5f\n", i, s, p, tr.lock[s][p]);
    }
    fclose(f);
    return true;
}

bool Engine::load(const char* path) {
    FILE* f = fopen(path, "r");
    if (!f) return false;
    char line[512];
    if (!fgets(line, sizeof line, f) || strncmp(line, "GROOVEBOX", 9) != 0) { fclose(f); return false; }
    for (auto& tr : t) for (auto& row : tr.lock) for (float& l : row) l = NO_LOCK;
    while (fgets(line, sizeof line, f)) {
        int i, a, b, c;
        unsigned reg;
        float x[8], val;
        char tag[8];
        if (sscanf(line, "BPM %f", &val) == 1) bpm = std::max(40.f, std::min(240.f, val));
        else if (sscanf(line, "FX %f %f %f %f %f %f %f %f", &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6], &x[7]) == 8)
            for (int k = 0; k < 8; k++) fx[k] = clamp01(x[k]);
        else if (sscanf(line, "TRACK %d %d %d %u", &i, &a, &b, &reg) == 4 && i >= 0 && i < NTRACKS) {
            t[i].engine = EngineType(std::max(0, std::min(int(E_COUNT) - 1, a)));
            t[i].mute = b != 0;
            t[i].reg = reg;
        } else if (sscanf(line, "LOCK %d %d %d %f", &i, &a, &c, &val) == 4 && i >= 0 && i < NTRACKS &&
                   a >= 0 && a < NSTEPS && c >= 0 && c < NLOCK)
            t[i].lock[a][c] = clamp01(val);
        else if (sscanf(line, "%7s %d %f %f %f %f %f %f %f %f", tag, &i, &x[0], &x[1], &x[2], &x[3], &x[4], &x[5],
                        &x[6], &x[7]) == 10 && i >= 0 && i < NTRACKS) {
            float* dst = !strcmp(tag, "SND") ? t[i].snd : !strcmp(tag, "SEQ") ? t[i].seq : !strcmp(tag, "ENV") ? t[i].env : nullptr;
            if (dst) for (int k = 0; k < 8; k++) dst[k] = clamp01(x[k]);
        }
    }
    fclose(f);
    for (auto& tr : t) computeEff(tr);
    return true;
}
