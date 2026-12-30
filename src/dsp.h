// Small DSP building blocks. Everything is mono, float, 48 kHz.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

constexpr float SR = 48000.f;
constexpr float PI = 3.14159265358979f;
constexpr float TAU = 6.28318530717959f;

inline float clamp01(float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); }

// Cheap tanh-like saturation (exact at 0, flat beyond +-3).
inline float softclip(float x) {
    if (x > 3.f) return 1.f;
    if (x < -3.f) return -1.f;
    float x2 = x * x;
    return x * (27.f + x2) / (27.f + 9.f * x2);
}

inline float mtof(float midi) { return 440.f * std::exp2((midi - 69.f) / 12.f); }

inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

struct Rng {
    uint32_t s = 0x9E3779B9u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (next() >> 8) * (1.f / 16777216.f); }
    float bi() { return uni() * 2.f - 1.f; }
};

inline float polyblep(float t, float dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1.f; }
    if (t > 1.f - dt) { t = (t - 1.f) / dt; return t * t + t + t + 1.f; }
    return 0.f;
}

struct Osc {
    float ph = 0.f;
    void adv(float dt) { ph += dt; if (ph >= 1.f) ph -= 1.f; }
    float sine(float dt) { float v = std::sin(TAU * ph); adv(dt); return v; }
    float saw(float dt) { float v = 2.f * ph - 1.f - polyblep(ph, dt); adv(dt); return v; }
    float pulse(float dt, float pw) {
        float v = ph < pw ? 1.f : -1.f;
        v += polyblep(ph, dt);
        v -= polyblep(std::fmod(ph + 1.f - pw, 1.f), dt);
        adv(dt);
        return v;
    }
};

// Zavalishin TPT state-variable filter.
struct SVF {
    float ic1 = 0.f, ic2 = 0.f;
    float lp = 0.f, bp = 0.f, hp = 0.f;
    void process(float x, float hz, float k) {
        hz = std::min(hz, SR * 0.45f);
        float g = std::tan(PI * hz / SR);
        float a1 = 1.f / (1.f + g * (g + k));
        float a2 = g * a1, a3 = g * a2;
        float v3 = x - ic2;
        float v1 = a1 * ic1 + a2 * v3;
        float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.f * v1 - ic1;
        ic2 = 2.f * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
};

struct ADSR {
    enum { IDLE, ATT, DEC, REL };
    int st = IDLE;
    float v = 0.f, ca = 1.f, cd = 1.f, cr = 1.f, s = 0.f;
    static float coef(float sec) { return 1.f - std::exp(-1.f / (std::max(sec, 0.0005f) * SR)); }
    void set(float a, float d, float sus, float r) { ca = coef(a); cd = coef(d); cr = coef(r); s = sus; }
    void on() { st = ATT; }
    void off() { if (st != IDLE) st = REL; }
    float tick() {
        switch (st) {
            case ATT: v += (1.25f - v) * ca; if (v >= 1.f) { v = 1.f; st = DEC; } break;
            case DEC: v += (s - v) * cd; break;
            case REL: v -= v * cr; if (v < 1e-4f) { v = 0.f; st = IDLE; } break;
        }
        return v;
    }
};

struct DelayLine {
    std::vector<float> b;
    int w = 0, mask = 0;
    void init(int pow2) { b.assign(size_t(1) << pow2, 0.f); mask = (1 << pow2) - 1; w = 0; }
    void write(float x) { b[w] = x; w = (w + 1) & mask; }
    float tap(int d) const { return b[(w - d) & mask]; }
    float read(float d) const {  // d samples ago, >= 1, linear interpolation
        float rp = float(w) - d;
        int i = int(std::floor(rp));
        float fr = rp - float(i);
        float a = b[i & mask], c = b[(i + 1) & mask];
        return a + (c - a) * fr;
    }
};

// 4-line feedback delay network with input diffusion. Dark, long, cheap.
struct Reverb {
    DelayLine d[4], ap[2];
    float lpf[4] = {};
    const int len[4] = {1931, 2213, 2591, 2903};
    const int apLen[2] = {142, 379};
    void init() { for (auto& x : d) x.init(12); ap[0].init(9); ap[1].init(10); }
    void process(float in, float size, float damp, float& L, float& R) {
        float x = in;
        for (int k = 0; k < 2; k++) {
            float z = ap[k].tap(apLen[k]);
            float v = x - 0.6f * z;
            ap[k].write(v);
            x = z + 0.6f * v;
        }
        float o[4];
        for (int i = 0; i < 4; i++) o[i] = d[i].tap(len[i]);
        float s = (o[0] + o[1] + o[2] + o[3]) * 0.5f;
        float fb = 0.72f + size * 0.265f;
        for (int i = 0; i < 4; i++) {
            float y = o[i] - s;
            lpf[i] += (y - lpf[i]) * damp;
            d[i].write((i & 1 ? -x : x) + lpf[i] * fb);
        }
        L = (o[0] + o[2]) * 0.5f;
        R = (o[1] + o[3]) * 0.5f;
    }
};
