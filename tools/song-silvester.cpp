// Writes the SILVESTER example song: 96 BPM, A dorian, slow and spacey, in the spirit of hypnotic deep techno.
// Build: g++ -std=c++17 -O2 -Isrc tools/song-silvester.cpp src/engine.cpp -o song && ./song out.song
#include "engine.h"
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <vector>

static float st(int i, int n) { return float(i) / float(n - 1); }
static float ty(int e) { return st(e, E_COUNT); }
static void set(float* d, std::initializer_list<float> v) { int k = 0; for (float x : v) d[k++] = x; }

struct Def { std::initializer_list<float> snd, seq, env, lfo, arp; float dly, rev; uint32_t reg; };

int main(int argc, char** argv) {
    static Engine e;
    e.init();
    e.defaults();
    e.bpm = 96.f;
    Scene& A = e.scene[0];
    //        DTIME     FDBK   TONE   SIZE   DAMP   CRUSH SWING  SCALE        ROOT (A)     LEVEL
    set(A.fx, {st(2, 6), 0.60f, 0.28f, 0.94f, 0.62f, 0.f, 0.14f, st(1, 6), st(9, 12), 0.82f});
    const float OFF = 0.f;
    // snd: TYPE TUNE CUT RESO TIMBRE CHAR DRIVE AUX     seq: MODE LEN DENS ROT MUT RATCH RANGE RATE
    // env: ATK DEC SUS REL GATE VOL EVO SPEED           lfo: RATE DEPTH DEST SHAPE (x2)
    const Def defs[NTRACKS] = {
        // 1 kick: deep and round, four to the floor, a little reverb for the rumble
        {{ty(E_KICK), 0.5f, 0.40f, 0.05f, 0.20f, 0.45f, 0.10f, 0.15f},
         {st(M_EUCL, 5), st(15, 64), st(4, 65), 0.f, 0.f, 0.f, 0.f, st(2, 8)},
         {0.f, 0.62f, 0.f, 0.40f, 0.30f, 0.64f, 0.02f, 0.10f},
         {st(3, 10), 0.5f, st(0, 10), st(0, 6), st(3, 10), 0.5f, st(0, 10), st(0, 6)},
         {OFF, st(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.f, 0.16f, 0xACE1u},
        // 2 sub bass: soft sine, sparse offbeat notes, slowly changing
        {{ty(E_BASSLINE), 0.5f, 0.24f, 0.08f, 0.05f, 0.30f, 0.12f, 0.45f},
         {st(M_TURING, 5), st(15, 64), st(10, 65), 0.f, 0.06f, 0.f, st(5, 25), st(2, 8)},
         {0.08f, 0.55f, 0.55f, 0.50f, 0.60f, 0.74f, 0.15f, 0.08f},
         {st(1, 10), 0.58f, st(0, 10), st(5, 6), st(3, 10), 0.5f, st(0, 10), st(0, 6)},
         {OFF, st(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.08f, 0.14f, 0x9D2Bu},
        // 3 shaker: quiet sixteenths, breathing
        {{ty(E_SHAKER), 0.5f, 0.70f, 0.15f, 0.45f, 0.40f, 0.05f, 0.f},
         {st(M_EUCL, 5), st(15, 64), st(11, 65), st(2, 64), 0.f, 0.08f, 0.f, st(2, 8)},
         {0.f, 0.25f, 0.f, 0.20f, 0.10f, 0.36f, 0.45f, 0.25f},
         {st(2, 10), 0.62f, st(6, 10), st(0, 6), st(3, 10), 0.5f, st(0, 10), st(0, 6)},
         {OFF, st(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.10f, 0.32f, 0x5A3Cu},
        // 4 rim: 5 in 12 against the 16-step tracks, thrown into the delay
        {{ty(E_RIM), 0.5f, 0.62f, 0.30f, 0.35f, 0.40f, 0.05f, 0.f},
         {st(M_EUCL, 5), st(11, 64), st(5, 65), st(1, 64), 0.f, 0.f, 0.f, st(2, 8)},
         {0.f, 0.30f, 0.f, 0.25f, 0.10f, 0.34f, 0.30f, 0.20f},
         {st(1, 10), 0.60f, st(7, 10), st(5, 6), st(3, 10), 0.5f, st(0, 10), st(0, 6)},
         {OFF, st(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.52f, 0.45f, 0x7777u},
        // 5 haze pad: one long min9 chord every two bars, drifting
        {{ty(E_HAZE), 0.5f, 0.34f, 0.12f, 0.40f, 0.45f, 0.05f, st(2, 7)},
         {st(M_EUCL, 5), st(31, 64), st(1, 65), 0.f, 0.f, 0.f, st(4, 25), st(4, 8)},
         {0.85f, 0.90f, 0.75f, 0.90f, 1.00f, 0.66f, 0.35f, 0.06f},
         {st(0, 10), 0.68f, st(0, 10), st(5, 6), st(1, 10), 0.58f, st(9, 10), st(0, 6)},
         {OFF, st(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.22f, 0.85f, 0x1F0Fu},
        // 6 glass bells: few notes, long ringing, much delay
        {{ty(E_GLASS), 0.5f, 0.58f, 0.10f, 0.20f, 0.62f, 0.05f, st(0, 7)},
         {st(M_TURING, 5), st(15, 64), st(6, 65), 0.f, 0.06f, 0.f, st(12, 25), st(2, 8)},
         {0.02f, 0.60f, 0.20f, 0.60f, 0.40f, 0.33f, 0.35f, 0.12f},
         {st(2, 10), 0.58f, st(5, 10), st(5, 6), st(3, 10), 0.5f, st(0, 10), st(0, 6)},
         {OFF, st(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.60f, 0.70f, 0x3C3Cu},
        // 7 cloud: grains around a sus chord, every bar
        {{ty(E_CLOUD), 0.5f, 0.50f, 0.10f, 0.35f, 0.50f, 0.45f, st(4, 7)},
         {st(M_EUCL, 5), st(31, 64), st(2, 65), st(8, 64), 0.f, 0.f, st(7, 25), st(4, 8)},
         {0.70f, 0.85f, 0.60f, 0.85f, 0.90f, 0.54f, 0.40f, 0.08f},
         {st(1, 10), 0.62f, st(0, 10), st(5, 6), st(0, 10), 0.60f, st(9, 10), st(0, 6)},
         {OFF, st(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.35f, 0.80f, 0x2468u},
        // 8 air: wind through the root and fifth, very quiet
        {{ty(E_AIR), 0.5f, 0.45f, 0.70f, 0.40f, 0.55f, 0.05f, st(6, 7)},
         {st(M_EUCL, 5), st(31, 64), st(1, 65), st(16, 64), 0.f, 0.f, 0.f, st(4, 8)},
         {0.90f, 0.90f, 0.80f, 0.95f, 1.00f, 0.30f, 0.20f, 0.05f},
         {st(0, 10), 0.62f, st(0, 10), st(0, 6), st(0, 10), 0.5f, st(0, 10), st(0, 6)},
         {OFF, st(2, 8), 0.f, 0.f, 0.5f, 1.f, 0.f, 0.f}, 0.15f, 0.60f, 0xB00Bu},
    };
    for (int i = 0; i < NTRACKS; i++) {
        TrackParams& p = A.tp[i];
        const Def& d = defs[i];
        set(p.snd, d.snd); set(p.seq, d.seq); set(p.env, d.env); set(p.lfo, d.lfo); set(p.arp, d.arp);
        p.send[0] = d.dly; p.send[1] = d.rev; p.mute = false; p.clearLocks();
        e.t[i].reg = d.reg; e.t[i].cartSeed = d.reg * 2654435761u;
    }
    // scene B: the same space, a little more movement
    Scene& B = e.scene[1];
    B = A;
    B.tp[1].seq[Q_DENS] = st(14, 65);   // bass a bit busier
    B.tp[1].seq[Q_RANGE] = st(7, 25);
    set(B.tp[2].snd, {ty(E_HIHAT), 0.5f, 0.78f, 0.15f, 0.45f, 0.30f, 0.05f, 0.10f});  // soft open-ish hats instead of the shaker
    set(B.tp[2].seq, {st(M_EUCL, 5), st(15, 64), st(4, 65), st(2, 64), 0.f, 0.f, 0.f, st(2, 8)});
    B.tp[2].env[V_VOL] = 0.24f;
    B.tp[3].seq[Q_DENS] = st(7, 65);    // rim 7 in 12
    B.tp[5].seq[Q_DENS] = st(10, 65);   // more bells
    B.tp[5].snd[S_AUX] = st(2, 7);
    B.tp[6].snd[S_TIMBRE] = 0.65f;     // denser cloud
    B.fx[F_DFDBK] = 0.66f;
    const char* out = argc > 1 ? argv[1] : "SILVESTER.song";
    if (!e.save(out) || !e.load(out)) return 1;  // loading back also sets up the derived values

    // level check: two minutes, scene A then B
    e.setPlaying(true);
    std::vector<float> b(1024);
    for (int sc = 0; sc < 2; sc++) {
        e.launch(sc);
        double sum = 0, peak = 0; long n = 0, bad = 0;
        for (int k = 0; k < 60 * 48000 / 512; k++) {
            e.process(b.data(), 512);
            for (float x : b) { if (!std::isfinite(x)) bad++; sum += x * x; peak = std::fmax(peak, std::fabs(x)); n++; }
        }
        printf("scene %c rms %.3f peak %.3f bad %ld\n", 'A' + sc, std::sqrt(sum / n), peak, bad);
    }
}
