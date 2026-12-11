// AKIBA engine: 8-slot rack, FX sequencer, modulation matrix, master section.
#pragma once
#include "Effects.h"
#include <atomic>

namespace ak {

constexpr int kSlots = 8, kSteps = 16, kSrc = 8, kBlock = 16;
enum Src { sLfo1, sLfo2, sGen, sRand, sEnv, sPadX, sPadY, sMacro };

inline const char* srcName (int s)
{
    static const char* n[kSrc] = { "LFO 1", "LFO 2", "GEN", "RANDOM", "ENV", "PAD X", "PAD Y", "MACRO" };
    return n[std::clamp (s, 0, kSrc - 1)];
}

struct LfoP { int shape = 0; bool sync = true; float rate = 0.5f; };         // rate: sync index (0..1) or free 0..1 -> 0.05..20 Hz
struct Params
{
    struct SlotP { int type = fxEmpty; bool on = true; float p[4] { 0.5f, 0.5f, 0.5f, 0.5f }; float mix = 1.0f, gain = 1.0f; int target = 0; } slot[kSlots];
    bool steps[kSlots][kSteps];
    int seqLength = 16; float seqRate = 0.75f, swing = 0.0f; bool seqOn = true;
    float depth[kSrc][kSlots] {};
    LfoP lfo[2];
    float genRate = 0.75f, genFill = 0.7f, genSmooth = 0.2f; int genLength = 8, genSeed = 1;
    float randRate = 0.75f, randSmooth = 0.3f;
    float envGain = 0.5f, envAttack = 0.1f, envRelease = 0.3f;
    float padX = 0.5f, padY = 0.5f, macro = 0.0f;
    int routing = 0;                      // 0 serial, 1 parallel
    float tone = 0.0f, glue = 0.0f, outDb = 0.0f, masterMix = 1.0f; bool limiter = true;
    Params() { for (auto& r : steps) for (bool& b : r) b = true; }
};

class Engine
{
public:
    Params p;
    float srcValue[kSrc] {};              // visuals
    float slotActivity[kSlots] {};
    std::atomic<int> seqStep { -1 };

    void prepare (double sampleRate)
    {
        c.sr = (float) sampleRate;
        for (auto& s : slots) s.prepare (c.sr);
        for (float& g : gate) g = 1;
        toneL.setHz (700.0f, c.sr); toneR.setHz (700.0f, c.sr);
        glueEnv.set (10.0f, 150.0f, 0, c.sr); inEnv.set (5.0f, 100.0f, 0, c.sr);
        limEnv = 0; limRel = 1.0f - std::exp (-1.0f / (0.08f * c.sr));
    }
    void reset() { for (auto& s : slots) s.clear(); }
    void setTransport (bool playing, double ppq, double bpm)
    {
        c.bpm = bpm > 1 ? bpm : 120;
        c.playing = playing;
        if (playing) c.ppq = ppq;
    }
    // call when a slot changes type (from the audio thread, between blocks)
    void syncTypes()
    {
        for (int i = 0; i < kSlots; ++i)
            if (slots[i].type != p.slot[i].type) { slots[i].type = p.slot[i].type; slots[i].clear(); }
    }

    void process (float* L, float* R, int n)
    {
        syncTypes();
        int pos = 0;
        while (pos < n)
        {
            const int k = std::min (kBlock, n - pos);
            block (L + pos, R + pos, k);
            pos += k;
            c.ppq += (double) k / c.sr * c.bpm / 60.0;
        }
    }

private:
    Ctx c;
    Slot slots[kSlots];
    float gate[kSlots] {};
    float wl[kBlock], wr[kBlock], dl[kBlock], dr[kBlock], accL[kBlock], accR[kBlock];
    double freePh[2] {};
    float lfoHold[2] {}; int lfoLastCycle[2] { -1, -1 };
    float genOut = 0, randOut = 0, randTarget = 0; int randLast = -1;
    Follower inEnv, glueEnv;
    OnePole toneL, toneR;
    float limEnv = 0, limRel = 0.001f, envOut = 0;
    float smoothP[kSlots][4] {}; bool smoothInit = false;

    static float hash01 (uint32_t x) { x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16; return (x >> 8) / 16777216.0f; }

    float lfo (int i, int k)
    {
        const LfoP& l = p.lfo[i];
        double ph;
        if (l.sync) { ph = c.ppq / syncBeats (l.rate); }
        else { freePh[i] += 0.05 * std::pow (400.0, (double) l.rate) * k / c.sr; ph = freePh[i]; }
        const double cyc = std::floor (ph); const float x = (float) (ph - cyc);
        switch (l.shape)
        {
            case 1: return x < 0.5f ? 4.0f * x - 1.0f : 3.0f - 4.0f * x;      // triangle
            case 2: return 2.0f * x - 1.0f;                                   // saw up
            case 3: return 1.0f - 2.0f * x;                                   // saw down
            case 4: return x < 0.5f ? 1.0f : -1.0f;                           // square
            case 5:                                                            // sample & hold
                if ((int) cyc != lfoLastCycle[i]) { lfoLastCycle[i] = (int) cyc; lfoHold[i] = hash01 ((uint32_t) cyc * 2654435761u + (uint32_t) i) * 2.0f - 1.0f; }
                return lfoHold[i];
            default: return std::sin (6.2831853f * x);
        }
    }

    void sources (int k, const float* L, const float* R)
    {
        srcValue[sLfo1] = lfo (0, k);
        srcValue[sLfo2] = lfo (1, k);
        // GEN: a seeded step pattern (same seed = same pattern)
        {
            const double st = c.ppq / syncBeats (p.genRate);
            const int len = std::clamp (p.genLength, 1, 16);
            const int step = ((int) std::floor (st) % len + len) % len;
            const uint32_t h = (uint32_t) p.genSeed * 7919u + (uint32_t) step * 104729u;
            const float tgt = hash01 (h) < p.genFill ? hash01 (h ^ 0x9e3779b9u) : 0.0f;
            const float a = 1.0f - std::exp (-(float) k / ((0.0005f + 0.15f * p.genSmooth * p.genSmooth) * c.sr));
            genOut += (tgt - genOut) * a;
            srcValue[sGen] = genOut;
        }
        // RANDOM: sample and hold on the beat grid
        {
            const int st = (int) std::floor (c.ppq / syncBeats (p.randRate));
            if (st != randLast) { randLast = st; randTarget = hash01 ((uint32_t) st * 2246822519u + 77u); }
            const float a = 1.0f - std::exp (-(float) k / ((0.0005f + 0.2f * p.randSmooth * p.randSmooth) * c.sr));
            randOut += (randTarget - randOut) * a;
            srcValue[sRand] = randOut;
        }
        // ENV: input level follower
        {
            inEnv.set (0.5f + 100.0f * p.envAttack * p.envAttack, 10.0f + 1000.0f * p.envRelease * p.envRelease, 0, c.sr);
            float pk = 0;
            for (int i = 0; i < k; ++i) pk = std::max (pk, inEnv.tick (0.5f * (L[i] + R[i])));
            envOut = std::clamp (pk * dbToGain ((p.envGain - 0.5f) * 36.0f) * 2.0f, 0.0f, 1.0f);
            srcValue[sEnv] = envOut;
        }
        srcValue[sPadX] = p.padX; srcValue[sPadY] = p.padY; srcValue[sMacro] = p.macro;
    }

    void block (float* L, float* R, int k)
    {
        sources (k, L, R);
        // sequencer step
        int step = -1;
        if (c.playing && p.seqOn)
        {
            const double sb = syncBeats (p.seqRate);
            double pos = c.ppq / sb;
            const int raw = (int) std::floor (pos);
            if (raw & 1) pos -= p.swing * 0.5;                    // swing delays the odd steps
            const int len = std::clamp (p.seqLength, 1, kSteps);
            step = (((int) std::floor (pos)) % len + len) % len;
        }
        seqStep.store (step, std::memory_order_relaxed);
        const float ga = 1.0f - std::exp (-(float) k / (0.004f * c.sr));

        for (int i = 0; i < k; ++i) { dl[i] = L[i]; dr[i] = R[i]; accL[i] = accR[i] = 0; }
        int active = 0;
        for (int s = 0; s < kSlots; ++s)
        {
            const auto& sp = p.slot[s];
            const float tg = (step < 0 || p.steps[s][step]) ? 1.0f : 0.0f;
            gate[s] += (tg - gate[s]) * ga;
            if (sp.type == fxEmpty || ! sp.on) { slotActivity[s] *= 0.9f; continue; }
            // modulated controls
            float ctl[4];
            for (int j = 0; j < 4; ++j)
            {
                float v = sp.p[j];
                if (j == sp.target)
                    for (int q = 0; q < kSrc; ++q)
                    {
                        const float d = p.depth[q][s];
                        if (d != 0.0f) v += d * (q == sLfo1 || q == sLfo2 ? 0.5f * srcValue[q] : srcValue[q]);
                    }
                v = std::clamp (v, 0.0f, 1.0f);
                if (! smoothInit) smoothP[s][j] = v;
                smoothP[s][j] += (v - smoothP[s][j]) * 0.35f;
                ctl[j] = smoothP[s][j];
            }
            const float* src = p.routing == 1 ? dl : L;
            const float* srcR = p.routing == 1 ? dr : R;
            for (int i = 0; i < k; ++i) { wl[i] = src[i]; wr[i] = srcR[i]; }
            slots[s].process (wl, wr, k, ctl, c);
            const float g = sp.mix * gate[s];
            float e = 0;
            for (int i = 0; i < k; ++i)
            {
                const float ol = src[i] + (wl[i] * sp.gain - src[i]) * g, orr = srcR[i] + (wr[i] * sp.gain - srcR[i]) * g;
                e = std::max (e, std::fabs (wl[i] - src[i]) * g);
                if (p.routing == 1) { accL[i] += ol - src[i]; accR[i] += orr - srcR[i]; }
                else { L[i] = ol; R[i] = orr; }
            }
            slotActivity[s] = std::max (e, slotActivity[s] * 0.92f);
            ++active;
        }
        smoothInit = true;
        if (p.routing == 1)
        {
            const float norm = 1.0f / std::sqrt ((float) std::max (1, active));
            for (int i = 0; i < k; ++i) { L[i] = dl[i] + accL[i] * norm; R[i] = dr[i] + accR[i] * norm; }
        }
        master (L, R, k);
    }

    void master (float* L, float* R, int k)
    {
        const float thr = -6.0f - 30.0f * p.glue, ratio = 1.0f + 5.0f * p.glue;
        const float t = p.tone, outG = dbToGain (p.outDb);
        for (int i = 0; i < k; ++i)
        {
            float l = L[i], r = R[i];
            if (p.glue > 0.001f)
            {
                const float lv = gainToDb (glueEnv.tick (std::max (std::fabs (l), std::fabs (r))));
                const float over = lv - thr;
                const float g = (over > 0 ? dbToGain (-over * (1.0f - 1.0f / ratio)) : 1.0f) * dbToGain (p.glue * 6.0f);
                l *= g; r *= g;
            }
            if (std::fabs (t) > 0.01f)
            {   // tilt: darker below 0, brighter above
                const float lo = toneL.lp (l), lo2 = toneR.lp (r);
                l = l + (t > 0 ? (l - lo) * t * 1.5f - lo * t * 0.3f : (lo - l) * -t);
                r = r + (t > 0 ? (r - lo2) * t * 1.5f - lo2 * t * 0.3f : (lo2 - r) * -t);
            }
            l = dl[i] + (l - dl[i]) * p.masterMix; r = dr[i] + (r - dr[i]) * p.masterMix;
            l *= outG; r *= outG;
            if (p.limiter)
            {
                const float pk = std::max (std::fabs (l), std::fabs (r));
                limEnv = pk > limEnv ? pk : limEnv + (pk - limEnv) * limRel;
                if (limEnv > 0.966f) { const float g = 0.966f / limEnv; l *= g; r *= g; }
            }
            if (! std::isfinite (l) || ! std::isfinite (r)) { l = r = 0; reset(); }
            L[i] = l; R[i] = r;
        }
    }
};

} // namespace ak
