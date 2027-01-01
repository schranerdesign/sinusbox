// Sinusbox engine: scenes, tracks, generative sequencers, arpeggiators, voices, effects.
// All user parameters are stored normalized 0..1; discrete ones snap to a grid.
#pragma once
#include <cstdint>
#include <string>

#include "dsp.h"

constexpr int NTRACKS = 8;
constexpr int NSTEPS = 64;   // longest sequence; also the p-lock memory per track
constexpr int NLOCK = 18;    // lockable: 8 ENGINE (TYPE excluded) + 8 ENVELOPE + 2 sends
constexpr int NSUB = 4;      // voices per track (chords)
constexpr int KS_N = 2048;   // plucked-string delay line
constexpr int SCOPE_N = 2048;
constexpr float NO_LOCK = -1.f;
constexpr int BLOCK = 32;    // control-rate block in samples

enum EngineType {
    E_BASSLINE, E_ACID,                                                                // bass
    E_KICK, E_BASSKICK, E_SNARE, E_CLAP, E_HIHAT, E_METAL, E_RIM, E_TOM, E_PERC,       // drums
    E_COWBELL, E_SHAKER, E_ZAP,
    E_VA, E_FM, E_WAVE, E_PLUCK, E_CHIP,                                               // melodic
    E_HAZE, E_CLOUD, E_GLASS, E_AIR,                                                   // dreamy
    E_COUNT
};
enum SeqMode { M_EUCL, M_TURING, M_LOGIC, M_CHAOS, M_CART, M_COUNT };
enum Page { PG_ENGINE, PG_SEQ, PG_ENV, PG_LFO, PG_ARP, PG_FX, PG_MASTER, PG_COUNT };
// ENGINE page, in encoder order: L1 ^v <>, L2 ^v <>, R2 ^v <>, R1 ^v <>
enum { S_TYPE, S_TUNE, S_CUTOFF, S_RESO, S_TIMBRE, S_CHAR, S_DRIVE, S_AUX };
enum { Q_MODE, Q_LEN, Q_DENS, Q_ROT, Q_MUT, Q_RATCH, Q_RANGE, Q_RATE };
enum { V_ATK, V_DEC, V_SUS, V_REL, V_GATE, V_VOL, V_EVO, V_SPEED };
enum { L_RATE1, L_DEPTH1, L_DEST1, L_SHAPE1, L_RATE2, L_DEPTH2, L_DEST2, L_SHAPE2 };
enum { A_MODE, A_RATE, A_CHORD, A_OCT, A_GATE, A_NOTES, A_SKIP, A_ACCENT };
enum { F_DTIME, F_DFDBK, F_DTONE, F_RSIZE, F_RDAMP, F_CRUSH, F_SWING, F_SCALE, F_ROOT, F_LEVEL, F_COUNT };
// eff[] / lock index of the two sends
enum { LK_DLY = 16, LK_REV = 17 };

inline bool isDrum(int type) { return type >= E_KICK && type <= E_ZAP; }
inline bool hasChord(int type) { return type >= E_VA; }
inline bool followsRoot(int type) { return !isDrum(type) || type == E_BASSKICK; }

// Everything a scene stores for one track.
struct TrackParams {
    float snd[8] = {}, seq[8] = {}, env[8] = {}, lfo[8] = {}, arp[8] = {}, send[2] = {};
    float lock[NSTEPS][NLOCK];
    bool mute = false;
    TrackParams() { clearLocks(); }
    void clearLocks() {
        for (auto& row : lock)
            for (float& l : row) l = NO_LOCK;
    }
    bool stepLocked(int s) const {
        for (float l : lock[s]) if (l >= 0.f) return true;
        return false;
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

struct Grain {
    float ph = 0.f, dt = 0.f, pos = 0.f, len = 1.f, amp = 0.f;
    bool on = false;
};

struct Voice {
    Sub sub[NSUB];
    SVF band[NSUB];              // AIR: one resonant band per chord note
    float mode[NSUB][3] = {};    // GLASS: ringing level of each mode
    Grain grain[8];              // CLOUD
    float drift = 0.f, driftTgt = 0.f, gust = 1.f, gustTgt = 1.f, sweepPh = 0.f;
    Osc subOsc, metal[6];
    SVF f;
    ADSR env;
    float curSemi = 0.f, tgtSemi = 0.f, glide = 0.f;  // pitch, with portamento
    float vel = 1.f;
    bool accent = false;
    float penv = 0.f, clickEnv = 0.f, fenv = 0.f, lp1 = 0.f;
    float hold = 0.f;
    int holdCount = 0;
    int gateLeft = 0;
    int age = 0;  // samples since the note started
    int arpIdx = 0, arpCount = 0;  // CHIP's built-in fast arpeggio
};

// Runtime state of one track (not saved per scene).
struct Track {
    uint64_t count = 0;    // steps since start or scene launch
    int cur = 0;           // current step index within the sequence
    double next = 0.0;     // sample time of the next step
    double stepDur = 6000.0;
    uint64_t reg = 0xACE1u;      // shift register (Turing machine / pitch source), up to 64 bits
    uint32_t cartSeed = 0x1234u; // cell contents of the cartesian grid
    float chaosX = 0.5f;
    int cartX = 0, cartY = 0;
    bool histGate[NSTEPS] = {};
    float histPitch[NSTEPS] = {};
    int ratchLeft = 0;
    double ratchNext = 0.0, ratchInterval = 0.0;
    float ratchSemi = 0.f, ratchVel = 0.f;
    // arpeggiator
    int arpLeft = 0, arpStep = 0;
    double arpNext = 0.0, arpInterval = 0.0;
    float arpRel = 0.f, arpVel = 1.f;

    float evoCur[3] = {}, evoTgt[3] = {};
    float evoTimer = 0.f;
    float eff[NLOCK] = {};  // effective values right now: base or lock, + LFOs + evolution
    float lfoOut[2] = {};

    Voice v;
    float muteGain = 1.f;
    float meter = 0.f;
    Rng rng;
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
    bool scatter = false;   // slices of the last bar, replayed in a pattern
    int scatterType = 0;    // 0 stutter, 1 reverse, 2 slow, 3 shuffle
    float masterMeter = 0.f;
    float scope[SCOPE_N] = {};  // the mix, mono, for the background view
    int scopeW = 0;

    void init();
    void defaults();
    void setPlaying(bool p);
    void process(float* out, int frames);  // interleaved stereo

    // lockStep >= 0 writes a p-lock on that step instead of the base value
    void edit(int sc, int track, int page, int idx, int sign, float accel, int lockStep);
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
    bool scatterWas = false;
    int sW0 = 0, sPos = 0, sTypeWas = -1;
    uint32_t sSeed = 1;
    float crushHold[2] = {};
    int crushCount = 0;
    int64_t lastBar = -1;
    Rng rng;

    void stepTrack(int i, double when);
    void playNote(int i, float rel, float vel, int gateSamples);
    void arpNote(int i);
    void trigger(int i, float semi, float vel, int gateSamples);
    void computeEff(int i);
    void evolveSeq(int i);
    void renderTrack(int i, float* dry, float* dsend, float* rsend, int n);
    void master(const float* dry, const float* dsend, const float* rsend, float* out, int n);
};

// Parameter metadata for the UI.
int seqMode(const TrackParams& p);
int seqLen(const TrackParams& p);
int seqDens(const TrackParams& p);  // 0..NSTEPS: hits, or a density in 64ths
bool hitMode(int mode);             // DENS counts hits (euclid, logic)
int engineType(const TrackParams& p);
int paramSteps(const TrackParams& p, int page, int idx);
const char* paramLabel(const TrackParams& p, int page, int idx);
std::string paramText(const Engine& e, int sc, const TrackParams& p, int page, int idx, float v);
float paramValue(const Engine& e, int sc, int track, int page, int idx);
int lockIndex(int page, int idx);  // -1: not lockable
// The amplitude envelope in seconds: attack, decay, sustain level, release, gate (how long a note is held)
void envSeconds(const Engine& e, const TrackParams& p, const float* env, float out[5]);
const char* engineName(int type);
const char* modeName(int mode);
const char* scatterName(int type);
const char* scaleName(const Engine& e, int sc);
const char* rootName(const Engine& e, int sc);
int ival(float v, int steps);
bool euclid(int i, int len, int hits, int rot);
