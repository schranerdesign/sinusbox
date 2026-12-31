// Sinusbox engine: scenes, tracks, generative sequencers, voices, effects.
// All user parameters are stored normalized 0..1; discrete ones snap to a grid.
#pragma once
#include <cstdint>
#include <string>

#include "dsp.h"

constexpr int NTRACKS = 6;
constexpr int NSTEPS = 32;   // longest sequence; also the p-lock memory per track
constexpr int NLOCK = 18;    // lockable: 8 ENGINE (TYPE excluded) + 8 ENVELOPE + 2 sends
constexpr int NSUB = 4;      // voices per track (chords)
constexpr int KS_N = 2048;   // plucked-string delay line
constexpr float NO_LOCK = -1.f;
constexpr int BLOCK = 32;    // control-rate block in samples

enum EngineType { E_KICK, E_METAL, E_PERC, E_VA, E_FM, E_WAVE, E_PLUCK, E_CHIP, E_COUNT };
enum SeqMode { M_EUCL, M_TURING, M_LOGIC, M_CHAOS, M_CART, M_COUNT };
enum Page { PG_ENGINE, PG_SEQ, PG_ENV, PG_LFO, PG_FX, PG_MASTER, PG_COUNT };
// ENGINE page, in encoder order: L1 ^v <>, L2 ^v <>, R1 ^v <>, R2 ^v <>
enum { S_TYPE, S_TUNE, S_CUTOFF, S_RESO, S_TIMBRE, S_CHAR, S_DRIVE, S_AUX };
enum { Q_MODE, Q_LEN, Q_DENS, Q_ROT, Q_MUT, Q_RATCH, Q_RANGE, Q_RATE };
enum { V_ATK, V_DEC, V_SUS, V_REL, V_GATE, V_VOL, V_EVO, V_SPEED };
enum { L_RATE1, L_DEPTH1, L_DEST1, L_SHAPE1, L_RATE2, L_DEPTH2, L_DEST2, L_SHAPE2 };
enum { F_DTIME, F_DFDBK, F_DTONE, F_RSIZE, F_RDAMP, F_CRUSH, F_SWING, F_SCALE, F_ROOT, F_LEVEL, F_COUNT };
// eff[] / lock index of the two sends
enum { LK_DLY = 16, LK_REV = 17 };

inline bool isDrum(int type) { return type == E_KICK || type == E_METAL || type == E_PERC; }

// Everything a scene stores for one track.
struct TrackParams {
    float snd[8] = {}, seq[8] = {}, env[8] = {}, lfo[8] = {}, send[2] = {};
    float lock[NSTEPS][NLOCK];
    bool mute = false;
    TrackParams() { clearLocks(); }
    void clearLocks() {
        for (auto& row : lock)
            for (float& l : row) l = NO_LOCK;
    }
};

struct Scene {
    TrackParams tp[NTRACKS];
    float fx[F_COUNT] = {};
};

struct Sub {
    Osc o, m;
    float ks[KS_N];
    int ksLen = 2, ksPos = 0;
};

struct Voice {
    Sub sub[NSUB];
    Osc subOsc, metal[6];
    SVF f;
    ADSR env;
    float noteSemi = 0.f, vel = 1.f;
    float penv = 0.f, clickEnv = 0.f;
    float hold = 0.f;
    int holdCount = 0;
    int gateLeft = 0;
    int arpIdx = 0, arpCount = 0;
};

// Runtime state of one track (not saved per scene).
struct Track {
    uint64_t count = 0;    // steps since start or scene launch
    int cur = 0;           // current step index within the sequence
    double next = 0.0;     // sample time of the next step
    double stepDur = 6000.0;
    uint32_t reg = 0xACE1u;      // shift register (Turing machine / pitch source)
    uint32_t cartSeed = 0x1234u; // cell contents of the cartesian grid
    float chaosX = 0.5f;
    int cartX = 0, cartY = 0;
    bool histGate[NSTEPS] = {};
    float histPitch[NSTEPS] = {};
    int ratchLeft = 0;
    double ratchNext = 0.0, ratchInterval = 0.0;
    float ratchSemi = 0.f, ratchVel = 0.f;

    float evoCur[3] = {}, evoTgt[3] = {};
    float evoTimer = 0.f;
    float eff[NLOCK] = {};  // effective values right now: base or lock, + LFOs + evolution
    float lfoOut[2] = {};

    Voice v;
    float muteGain = 1.f;
    float meter = 0.f;
    Rng rng;

    static constexpr int SCOPE_N = 1024, HIST_N = 256, HIST_EVERY = 600;
    float scope[SCOPE_N] = {};
    int scopeW = 0;
    float hist[HIST_N] = {};
    int histW = 0, histCount = 0;
    float histAcc = 0.f;
    void tap(float x) {
        scope[scopeW] = x;
        scopeW = (scopeW + 1) & (SCOPE_N - 1);
        histAcc = std::max(histAcc, std::fabs(x));
        if (++histCount >= HIST_EVERY) {
            hist[histW] = histAcc;
            histW = (histW + 1) % HIST_N;
            histAcc = 0.f;
            histCount = 0;
        }
    }
};

struct Engine {
    Scene scene[2];
    int live = 0;      // scene that plays
    int queued = -1;   // scene that starts at the next bar
    Track t[NTRACKS];
    float bpm = 96.f;
    bool playing = false;
    double now = 0.0;

    bool glitch = false;
    float glitchDiv = 1.f;  // in 16th notes
    float masterMeter = 0.f;

    void init();
    void defaults();
    void setPlaying(bool p);
    void process(float* out, int frames);  // interleaved stereo

    void edit(int sc, int track, int page, int idx, int sign, float accel, bool lock);
    void impulse(int sc, int track, bool wild);
    void launch(int sc);
    void copyScene(int from, int to) { scene[to] = scene[from]; }
    bool save(const char* path) const;
    bool load(const char* path);

    double samplesPer16() const { return SR * 60.0 / bpm / 4.0; }
    const TrackParams& live_(int i) const { return scene[live].tp[i]; }

private:
    DelayLine dl, dr;
    float dTime = 12000.f;
    float dlLp = 0.f, drLp = 0.f, dlHp = 0.f, drHp = 0.f;
    Reverb rev;
    DelayLine gL, gR;
    bool glitchWas = false;
    float glitchDivWas = 0.f;
    int gStart = 0, gLen = 1, gPos = 0;
    float crushHold[2] = {};
    int crushCount = 0;
    int64_t lastBar = -1;
    Rng rng;

    void stepTrack(int i, double when);
    void trigger(int i, float semi, float vel);
    void computeEff(int i);
    void evolveSeq(int i);
    void renderTrack(int i, float* dry, float* dsend, float* rsend, int n);
    void master(const float* dry, const float* dsend, const float* rsend, float* out, int n);
};

// Parameter metadata for the UI. `sc` is the scene the value belongs to.
int seqMode(const TrackParams& p);
int seqLen(const TrackParams& p);
int engineType(const TrackParams& p);
int paramSteps(const TrackParams& p, int page, int idx);
const char* paramLabel(const TrackParams& p, int page, int idx);
std::string paramText(const Engine& e, int sc, const TrackParams& p, int page, int idx, float v);
float paramValue(const Engine& e, int sc, int track, int page, int idx);
int lockIndex(int page, int idx);  // -1: not lockable
const char* trackName(int track);
const char* engineName(int type);
const char* modeName(int mode);
const char* scaleName(const Engine& e, int sc);
const char* rootName(const Engine& e, int sc);
int ival(float v, int steps);
bool euclid(int i, int len, int hits, int rot);
