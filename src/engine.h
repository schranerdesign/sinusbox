// Groovebox engine: tracks, generative sequencers, voices, effects.
// All user parameters are stored normalized 0..1; discrete ones snap to a grid.
#pragma once
#include <cstdint>
#include <string>
#include "dsp.h"

constexpr int NTRACKS = 5;
constexpr int NSTEPS = 32;   // longest sequence; also the p-lock memory per track
constexpr int NLOCK = 16;    // lockable params per step: 8 SND + 8 ENV
constexpr float NO_LOCK = -1.f;
constexpr int BLOCK = 32;    // control-rate block in samples

enum EngineType { E_KICK, E_HAT, E_BASS, E_CHORD, E_BLIP, E_COUNT };
enum SeqMode { M_EUCL, M_TURING, M_LOGIC, M_CHAOS, M_COUNT };
enum Page { PG_SND, PG_SEQ, PG_ENV, PG_FX, PG_COUNT };
enum { S_TUNE, S_TIMBRE, S_CUTOFF, S_RESO, S_DRIVE, S_CHAR, S_DLY, S_REV };
enum { Q_MODE, Q_LEN, Q_DENS, Q_ROT, Q_MUT, Q_RATCH, Q_RANGE, Q_RATE };
enum { V_ATK, V_DEC, V_SUS, V_REL, V_GATE, V_VOL, V_EVO, V_SPEED };
enum { F_DTIME, F_DFDBK, F_DTONE, F_RSIZE, F_SWING, F_CRUSH, F_SCALE, F_ROOT };

struct Voice {
    Osc o[4], sub;
    SVF f;
    ADSR env;
    float noteSemi = 0.f, vel = 1.f;
    float penv = 0.f, clickEnv = 0.f, mph = 0.f;
    float hold = 0.f;
    int holdCount = 0;
    int gateLeft = 0;
};

struct Track {
    EngineType engine = E_KICK;
    float snd[8] = {}, seq[8] = {}, env[8] = {};
    float lock[NSTEPS][NLOCK];
    bool mute = false;

    // sequencer state
    uint64_t count = 0;    // steps played since start
    int cur = 0;           // current step index within the sequence
    double next = 0.0;     // sample time of the next step
    double stepDur = 6000.0;
    uint32_t reg = 0xACE1u;  // shift register (Turing machine / pitch source)
    float chaosX = 0.5f;
    bool histGate[NSTEPS] = {};
    float histPitch[NSTEPS] = {};
    int ratchLeft = 0;
    double ratchNext = 0.0, ratchInterval = 0.0;
    float ratchSemi = 0.f, ratchVel = 0.f;

    // self-evolution: slow random walkers that bend the sound
    float evoCur[3] = {}, evoTgt[3] = {};
    float evoTimer = 0.f;
    float eff[NLOCK] = {};  // effective SND+ENV values right now (base, lock, evolution)

    Voice v;
    float muteGain = 1.f;
    float meter = 0.f;
    Rng rng;

    // visualisation: raw output ring and a slow peak history (read by the UI)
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
    Track t[NTRACKS];
    float fx[8] = {};
    float bpm = 120.f;
    bool playing = false;
    double now = 0.0;

    // glitch / beat repeat (set from the UI)
    bool glitch = false;
    float glitchDiv = 1.f;  // in 16th notes

    float masterMeter = 0.f;

    void init();
    void defaults();
    void setPlaying(bool p);
    void process(float* out, int frames);  // interleaved stereo

    void edit(int track, int page, int idx, int sign, float accel, bool lock);
    void impulse(int track, bool wild);
    void clearLocks(int track);
    bool save(const char* path) const;
    bool load(const char* path);

    double samplesPer16() const { return SR * 60.0 / bpm / 4.0; }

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
    Rng rng;

    void stepTrack(Track& t, double when);
    void trigger(Track& t, float semi, float vel);
    void computeEff(Track& t);
    void evolveSeq(Track& t);
    void renderTrack(Track& t, float* dry, float* dsend, float* rsend, int n);
    void master(const float* dry, const float* dsend, const float* rsend, float* out, int n);
};

// Parameter metadata for the UI.
int seqMode(const Track& t);
int seqLen(const Track& t);
int paramSteps(const Track& t, int page, int idx);
const char* paramLabel(const Track& t, int page, int idx);
std::string paramText(const Engine& e, const Track& t, int page, int idx, float v);
const char* engineName(EngineType e);
const char* scaleName(const Engine& e);
const char* rootName(const Engine& e);
int ival(float v, int steps);
bool euclid(int i, int len, int hits, int rot);
