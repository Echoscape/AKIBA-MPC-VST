// AKIBA effects: 26 original ECHOSCAPE processors, each with four 0..1 controls (A-D).
#pragma once
#include "Dsp.h"
#include <array>
#include <string>

namespace ak {

enum FxType { fxEmpty, fxDrive, fxCrush, fxFold, fxTape, fxPitch, fxFreqShift, fxRing, fxStutter, fxReverse, fxVarispeed, fxChopper,
              fxFilter, fxComb, fxFormant, fxResonator, fxChorus, fxFlanger, fxPhaser, fxTremolo, fxEcho, fxGrain, fxHall, fxShimmer,
              fxComp, fxTransient, fxUtility, kNumFx };

struct FxInfo { const char* name; const char* cat; const char* p[4]; };
inline const FxInfo& fxInfo (int t)
{
    static const FxInfo I[kNumFx] = {
        { "EMPTY", "-", { "-", "-", "-", "-" } },
        { "DRIVE", "DIST", { "Drive", "Tone", "Bias", "Output" } },
        { "CRUSH", "DIST", { "Bits", "Rate", "Jitter", "Tone" } },
        { "FOLD", "DIST", { "Fold", "Symmetry", "Tone", "Output" } },
        { "TAPE", "DIST", { "Saturate", "Wow", "Flutter", "Age" } },
        { "PITCH", "PITCH", { "Pitch", "Grain", "Detune", "Feedback" } },
        { "FREQ SHIFT", "PITCH", { "Shift", "Spread", "Feedback", "Fine" } },
        { "RING MOD", "PITCH", { "Freq", "Shape", "Tone", "Spread" } },
        { "STUTTER", "TIME", { "Repeat", "Chance", "Gate", "Decay" } },
        { "REVERSE", "TIME", { "Length", "Chance", "Fade", "Feedback" } },
        { "VARISPEED", "TIME", { "Speed", "Wobble", "Recover", "Tone" } },
        { "CHOPPER", "TIME", { "Rate", "Density", "Duty", "Smooth" } },
        { "FILTER", "FILTER", { "Cutoff", "Resonance", "Morph", "Drive" } },
        { "COMB", "FILTER", { "Freq", "Feedback", "Damp", "Spread" } },
        { "FORMANT", "FILTER", { "Vowel", "Resonance", "Shift", "Drive" } },
        { "RESONATOR", "FILTER", { "Note", "Decay", "Chord", "Bright" } },
        { "CHORUS", "MOD", { "Rate", "Depth", "Spread", "Tone" } },
        { "FLANGER", "MOD", { "Rate", "Depth", "Feedback", "Manual" } },
        { "PHASER", "MOD", { "Rate", "Depth", "Feedback", "Stages" } },
        { "TREMOLO", "MOD", { "Rate", "Depth", "Shape", "Stereo" } },
        { "ECHO", "DELAY", { "Time", "Feedback", "Tone", "Ping-Pong" } },
        { "GRAIN DELAY", "DELAY", { "Time", "Density", "Pitch", "Spray" } },
        { "HALL", "VERB", { "Size", "Decay", "Damp", "Predelay" } },
        { "SHIMMER", "VERB", { "Size", "Decay", "Shimmer", "Tone" } },
        { "COMPRESS", "DYN", { "Threshold", "Ratio", "Attack", "Release" } },
        { "TRANSIENT", "DYN", { "Attack", "Sustain", "Speed", "Output" } },
        { "UTILITY", "DYN", { "Width", "Pan", "Gain", "Low Cut" } } };
    return I[std::clamp (t, 0, kNumFx - 1)];
}

struct Ctx { float sr = 44100; double bpm = 120, ppq = 0; bool playing = false; };

// tempo divisions used by synced controls (beats)
inline float syncBeats (float v01)
{
    static const float d[12] = { 4.0f, 3.0f, 2.0f, 1.5f, 1.0f, 0.75f, 2.0f / 3.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f };
    return d[std::clamp ((int) (v01 * 11.99f), 0, 11)];
}
inline const char* syncName (float v01)
{
    static const char* d[12] = { "1 bar", "1/2.", "1/2", "1/4.", "1/4", "1/8.", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
    return d[std::clamp ((int) (v01 * 11.99f), 0, 11)];
}

// Hilbert pair (two allpass chains, ~90 degrees apart over the audio band)
struct Hilbert
{
    float xa[4] {}, ya[4] {}, xb[4] {}, yb[4] {}; float d1 = 0;
    static float ap (float x, float c, float& x1, float& y1) { const float y = c * (x + y1) - x1; x1 = x; y1 = flush (y); return y; }
    void tick (float x, float& re, float& im)
    {
        static const float ca[4] = { 0.6923878f, 0.9360654f, 0.9882295f, 0.9987488f };
        static const float cb[4] = { 0.4021921f, 0.8561711f, 0.9722910f, 0.9952885f };
        float a = x, b = x;
        for (int i = 0; i < 4; ++i) { a = ap (a, ca[i] * ca[i], xa[i], ya[i]); b = ap (b, cb[i] * cb[i], xb[i], yb[i]); }
        re = d1; d1 = a; im = b;
    }
};

class Slot
{
public:
    int type = fxEmpty;

    void prepare (float sampleRate)
    {
        sr = sampleRate;
        bl.alloc (1 << 18); br.alloc (1 << 18);      // ~6 s shared delay/capture buffers
        fdn.prepare (sr);
        clear();
    }
    void clear()
    {
        bl.clear(); br.clear(); fdn.clear();
        for (auto& s : svf) s.reset();
        for (auto& s : svf2) s.reset();
        fbL = fbR = 0; holdL = holdR = 0; ph = ph2 = 0; env.env = 0; repLeft = 0; revLeft = 0; vsLag = 0; gain = 1;
        for (auto& s : shPitch) s = 0;
    }

    // L/R are processed in place (wet signal). p = the four modulated controls.
    void process (float* L, float* R, int n, const float* p, const Ctx& c)
    {
        switch (type)
        {
            case fxDrive: drive (L, R, n, p); break;
            case fxCrush: crush (L, R, n, p); break;
            case fxFold: fold (L, R, n, p); break;
            case fxTape: tape (L, R, n, p); break;
            case fxPitch: pitch (L, R, n, p); break;
            case fxFreqShift: freqShift (L, R, n, p); break;
            case fxRing: ring (L, R, n, p); break;
            case fxStutter: stutter (L, R, n, p, c); break;
            case fxReverse: reverse (L, R, n, p, c); break;
            case fxVarispeed: varispeed (L, R, n, p); break;
            case fxChopper: chopper (L, R, n, p, c); break;
            case fxFilter: filter (L, R, n, p); break;
            case fxComb: comb (L, R, n, p); break;
            case fxFormant: formant (L, R, n, p); break;
            case fxResonator: resonator (L, R, n, p); break;
            case fxChorus: chorus (L, R, n, p); break;
            case fxFlanger: flanger (L, R, n, p); break;
            case fxPhaser: phaser (L, R, n, p); break;
            case fxTremolo: tremolo (L, R, n, p, c); break;
            case fxEcho: echo (L, R, n, p, c); break;
            case fxGrain: grain (L, R, n, p, c); break;
            case fxHall: hall (L, R, n, p, false); break;
            case fxShimmer: hall (L, R, n, p, true); break;
            case fxComp: comp (L, R, n, p); break;
            case fxTransient: transient (L, R, n, p); break;
            case fxUtility: utility (L, R, n, p); break;
            default: break;
        }
    }

    float activity = 0;   // for the visuals

private:
    float sr = 44100;
    Ring bl, br; Fdn fdn;
    Svf svf[6], svf2[6];
    OnePole op[4];
    Follower env, env2;
    Hilbert hl, hr;
    Rng rng { 9137 };
    float fbL = 0, fbR = 0, holdL = 0, holdR = 0, gain = 1;
    double ph = 0, ph2 = 0;
    int repLeft = 0, repLen = 1, repStart = 0, revLeft = 0, revLen = 1;
    float repAmp = 1, vsLag = 0, vsRate = 1;
    float shPitch[4] {};
    int lastStep = -1;

    static float lin (float a, float b, float t) { return a + (b - a) * t; }

    // ---------------- distortion
    void drive (float* L, float* R, int n, const float* p)
    {
        const float g = dbToGain (p[0] * 40.0f), bias = (p[2] - 0.5f) * 0.8f, out = dbToGain ((p[3] - 0.5f) * 24.0f) / std::sqrt (g) * 1.4f;
        op[0].setHz (600.0f * std::pow (30.0f, p[1]), sr); op[1].setHz (600.0f * std::pow (30.0f, p[1]), sr);
        for (int i = 0; i < n; ++i)
        {
            L[i] = op[0].lp ((softClip (L[i] * g + bias) - softClip (bias)) * out);
            R[i] = op[1].lp ((softClip (R[i] * g + bias) - softClip (bias)) * out);
        }
    }
    void crush (float* L, float* R, int n, const float* p)
    {
        const float bits = 1.0f + 15.0f * (1.0f - p[0]) * (1.0f - p[0]) + 0.0f, q = std::exp2 (bits - 1.0f);
        const float rate = 200.0f * std::pow (sr / 200.0f, 1.0f - p[1]);
        op[0].setHz (800.0f * std::pow (25.0f, p[3]), sr); op[1].setHz (800.0f * std::pow (25.0f, p[3]), sr);
        for (int i = 0; i < n; ++i)
        {
            ph += rate / sr * (1.0f + p[2] * 0.9f * rng.next());
            if (ph >= 1.0) { ph -= std::floor (ph); holdL = std::round (L[i] * q) / q; holdR = std::round (R[i] * q) / q; }
            L[i] = op[0].lp (holdL); R[i] = op[1].lp (holdR);
        }
    }
    void fold (float* L, float* R, int n, const float* p)
    {
        const float g = 1.0f + p[0] * 9.0f, sym = (p[1] - 0.5f) * 1.2f, out = dbToGain ((p[3] - 0.5f) * 24.0f);
        op[0].setHz (900.0f * std::pow (22.0f, p[2]), sr); op[1].setHz (900.0f * std::pow (22.0f, p[2]), sr);
        auto f = [] (float x) { const float t = (x + 1.0f) * 0.25f; return 4.0f * std::fabs (t - std::floor (t) - 0.5f) - 1.0f; };
        for (int i = 0; i < n; ++i) { L[i] = op[0].lp (f (L[i] * g + sym) * out * 0.8f); R[i] = op[1].lp (f (R[i] * g + sym) * out * 0.8f); }
    }
    void tape (float* L, float* R, int n, const float* p)
    {
        const float g = 1.0f + p[0] * 6.0f;
        op[0].setHz (18000.0f * std::pow (0.12f, p[3]), sr); op[1].setHz (18000.0f * std::pow (0.12f, p[3]), sr);
        for (int i = 0; i < n; ++i)
        {
            bl.push (softClip (L[i] * g) / std::sqrt (g)); br.push (softClip (R[i] * g) / std::sqrt (g));
            ph += 0.6 / sr; ph2 += 7.5 / sr;
            if (ph > 1) ph -= 1; if (ph2 > 1) ph2 -= 1;
            const float d = 0.004f * sr + p[1] * 0.004f * sr * std::sin (6.2831853f * (float) ph) + p[2] * 0.0006f * sr * std::sin (6.2831853f * (float) ph2);
            L[i] = op[0].lp (bl.read (d)); R[i] = op[1].lp (br.read (d * 1.01f));
        }
    }
    // ---------------- pitch
    void pitch (float* L, float* R, int n, const float* p)
    {
        const float semis = std::round ((p[0] - 0.5f) * 48.0f) * 0.5f;          // -12..+12 in half steps... snapped to semitones below
        const float st = std::round (semis), det = p[2] * 0.3f;
        const float win = (0.02f + 0.1f * p[1]) * sr, fb = p[3] * 0.85f;
        const float rL = std::exp2 ((st - det) / 12.0f), rR = std::exp2 ((st + det) / 12.0f);
        for (int i = 0; i < n; ++i)
        {
            bl.push (L[i] + fbL * fb); br.push (R[i] + fbR * fb);
            ph += (1.0 - rL) / win; ph -= std::floor (ph);
            ph2 += (1.0 - rR) / win; ph2 -= std::floor (ph2);
            const float a = (float) ph, a2 = a + 0.5f - std::floor (a + 0.5f), b = (float) ph2, b2 = b + 0.5f - std::floor (b + 0.5f);
            L[i] = bl.read (2 + a * win) * std::sin (kPi * a) + bl.read (2 + a2 * win) * std::sin (kPi * a2);
            R[i] = br.read (2 + b * win) * std::sin (kPi * b) + br.read (2 + b2 * win) * std::sin (kPi * b2);
            fbL = flush (L[i]); fbR = flush (R[i]);
        }
    }
    void freqShift (float* L, float* R, int n, const float* p)
    {
        const float x = (p[0] - 0.5f) * 2.0f;
        const float hz = (x < 0 ? -1.0f : 1.0f) * (std::pow (1000.0f, std::fabs (x)) - 1.0f) + (p[3] - 0.5f) * 20.0f;
        const float spread = p[1] * 30.0f, fb = p[2] * 0.8f;
        for (int i = 0; i < n; ++i)
        {
            ph += (hz - spread) / sr; ph2 += (hz + spread) / sr; ph -= std::floor (ph); ph2 -= std::floor (ph2);
            float re, im;
            hl.tick (L[i] + fbL * fb, re, im);
            const float oL = re * std::cos (6.2831853f * (float) ph) - im * std::sin (6.2831853f * (float) ph);
            hr.tick (R[i] + fbR * fb, re, im);
            const float oR = re * std::cos (6.2831853f * (float) ph2) - im * std::sin (6.2831853f * (float) ph2);
            fbL = flush (oL); fbR = flush (oR);
            L[i] = oL; R[i] = oR;
        }
    }
    void ring (float* L, float* R, int n, const float* p)
    {
        const float hz = 20.0f * std::pow (200.0f, p[0]), sh = p[1], sp = p[3] * 0.5f;
        op[0].setHz (1000.0f * std::pow (18.0f, p[2]), sr); op[1].setHz (1000.0f * std::pow (18.0f, p[2]), sr);
        for (int i = 0; i < n; ++i)
        {
            ph += hz * (1.0f - sp * 0.1f) / sr; ph2 += hz * (1.0f + sp * 0.1f) / sr; ph -= std::floor (ph); ph2 -= std::floor (ph2);
            auto car = [&] (double x) { const float s = std::sin (6.2831853f * (float) x); return lin (s, s > 0 ? 1.0f : -1.0f, sh); };
            L[i] = op[0].lp (L[i] * car (ph)); R[i] = op[1].lp (R[i] * car (ph2));
        }
    }
    // ---------------- time
    int stepIndex (const Ctx& c, float beats) const { return (int) std::floor (c.ppq / beats); }
    void stutter (float* L, float* R, int n, const float* p, const Ctx& c)
    {
        static const float rep[6] = { 0.5f, 0.25f, 0.125f, 1.0f / 16.0f, 1.0f / 32.0f, 1.0f / 64.0f };
        const float beats = rep[std::clamp ((int) (p[0] * 5.99f), 0, 5)];
        const float spb = sr * 60.0f / (float) c.bpm;
        for (int i = 0; i < n; ++i)
        {
            bl.push (L[i]); br.push (R[i]);
            const double ppq = c.ppq + (double) i / spb;
            const int step = (int) std::floor (ppq / 0.5);                     // a decision every 1/8
            if (step != lastStep)
            {
                lastStep = step;
                if (rng.uni() < p[1]) { repLen = std::max (32, (int) (beats * spb)); repStart = 0; repLeft = (int) (0.5f * spb); repAmp = 1; }
                else repLeft = 0;
            }
            if (repLeft > 0)
            {
                const int k = repStart, pos = k % repLen;                         // samples since the trigger / inside the slice
                const float d = (float) (k + repLen - pos);                       // replays the slice that ended at the trigger
                const float edge = std::min (1.0f, std::min ((float) pos, (float) (repLen - pos)) / 48.0f);
                const float gate = (float) pos < (0.15f + 0.85f * p[2]) * repLen ? edge : 0.0f;
                L[i] = bl.read (d) * gate * repAmp; R[i] = br.read (d) * gate * repAmp;
                ++repStart;
                if (repStart % repLen == 0) repAmp *= 1.0f - p[3] * 0.35f;
                --repLeft;
            }
        }
    }
    void reverse (float* L, float* R, int n, const float* p, const Ctx& c)
    {
        static const float lens[5] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
        const float spb = sr * 60.0f / (float) c.bpm;
        const int len = std::max (64, (int) (lens[std::clamp ((int) (p[0] * 4.99f), 0, 4)] * spb));
        const int fade = std::max (16, (int) (len * (0.02f + 0.2f * p[2])));
        for (int i = 0; i < n; ++i)
        {
            bl.push (L[i] + fbL * p[3] * 0.7f); br.push (R[i] + fbR * p[3] * 0.7f);
            const double ppq = c.ppq + (double) i / spb;
            const int step = (int) std::floor (ppq * spb / len);
            if (step != lastStep) { lastStep = step; revLeft = rng.uni() < p[1] ? len : 0; revLen = len; }
            if (revLeft > 0)
            {
                const int k = revLen - revLeft;                 // samples into the reversed segment
                const float d = (float) (2 * k + 1);            // read backwards through the last segment
                float g = 1.0f;
                if (k < fade) g = (float) k / fade; else if (revLeft < fade) g = (float) revLeft / fade;
                const float ol = bl.read (d), orr = br.read (d);
                L[i] = lin (L[i], ol, g); R[i] = lin (R[i], orr, g);
                fbL = flush (ol); fbR = flush (orr);
                --revLeft;
            }
            else { fbL = fbR = 0; }
        }
    }
    void varispeed (float* L, float* R, int n, const float* p)
    {
        // Speed 1 = normal; lower slows the tape (pitch drops, lag builds); Recover = how fast it snaps back
        const float target = p[0] < 0.98f ? p[0] : 1.0f;
        op[0].setHz (20000.0f * std::pow (0.1f, p[3]), sr); op[1].setHz (20000.0f * std::pow (0.1f, p[3]), sr);
        const float maxLag = (float) (bl.mask - 1024);
        for (int i = 0; i < n; ++i)
        {
            bl.push (L[i]); br.push (R[i]);
            ph += 0.8 / sr; if (ph > 1) ph -= 1;
            const float rate = std::clamp (target + p[1] * 0.03f * std::sin (6.2831853f * (float) ph), 0.0f, 1.0f);
            vsRate += (rate - vsRate) * 0.0005f;
            if (target >= 1.0f && vsLag > 0) vsLag = std::max (0.0f, vsLag - (0.2f + 4.0f * p[2]));   // catch up (pitches up briefly)
            else vsLag = std::min (maxLag, vsLag + (1.0f - vsRate));
            L[i] = op[0].lp (bl.read (vsLag + 2)); R[i] = op[1].lp (br.read (vsLag + 2));
        }
    }
    void chopper (float* L, float* R, int n, const float* p, const Ctx& c)
    {
        const float beats = syncBeats (0.45f + p[0] * 0.55f);
        const float spb = sr * 60.0f / (float) c.bpm;
        const float sm = 1.0f - std::exp (-1.0f / ((0.0005f + 0.02f * p[3]) * sr));
        for (int i = 0; i < n; ++i)
        {
            const double pos = (c.ppq + (double) i / spb) / beats;
            const int step = (int) std::floor (pos);
            if (step != lastStep) { lastStep = step; holdL = rng.uni() < 0.25f + 0.75f * p[1] ? 1.0f : 0.0f; }
            const float frac = (float) (pos - step);
            const float tgt = frac < 0.1f + 0.85f * p[2] ? holdL : 0.0f;
            gain += (tgt - gain) * sm;
            L[i] *= gain; R[i] *= gain;
        }
    }
    // ---------------- filters
    void filter (float* L, float* R, int n, const float* p)
    {
        const float hz = 30.0f * std::pow (600.0f, p[0]), q = 0.5f + 14.0f * p[1] * p[1], dr = 1.0f + p[3] * 6.0f;
        svf[0].set (hz, q, sr); svf[1].set (hz, q, sr);
        const float m = p[2];
        for (int i = 0; i < n; ++i)
        {
            float bp, hp; const float lp = svf[0].tick (softClip (L[i] * dr) / std::sqrt (dr), bp, hp);
            L[i] = m < 0.5f ? lin (lp, bp * svf[0].k, m * 2.0f) : lin (bp * svf[0].k, hp, (m - 0.5f) * 2.0f);
            float bp2, hp2; const float lp2 = svf[1].tick (softClip (R[i] * dr) / std::sqrt (dr), bp2, hp2);
            R[i] = m < 0.5f ? lin (lp2, bp2 * svf[1].k, m * 2.0f) : lin (bp2 * svf[1].k, hp2, (m - 0.5f) * 2.0f);
            const float safe = 1.0f / (1.0f + 0.06f * q); L[i] *= safe * 1.4f; R[i] *= safe * 1.4f;
        }
    }
    void comb (float* L, float* R, int n, const float* p)
    {
        const float hz = 40.0f * std::pow (60.0f, p[0]), fb = (p[1] - 0.5f) * 1.9f;
        op[0].setHz (20000.0f * std::pow (0.05f, p[2]), sr); op[1].setHz (20000.0f * std::pow (0.05f, p[2]), sr);
        const float dL = sr / hz, dR = sr / (hz * (1.0f + p[3] * 0.08f));
        for (int i = 0; i < n; ++i)
        {
            const float a = bl.read (dL), b = br.read (dR);
            bl.push (flush (L[i] + op[0].lp (a) * fb)); br.push (flush (R[i] + op[1].lp (b) * fb));
            L[i] = 0.6f * (L[i] + a); R[i] = 0.6f * (R[i] + b);
        }
    }
    void formant (float* L, float* R, int n, const float* p)
    {
        static const float F[5][2] = { { 800, 1150 }, { 400, 1600 }, { 350, 2300 }, { 450, 800 }, { 325, 700 } };   // a e i o u
        const float v = p[0] * 3.999f; const int vi = (int) v; const float t = v - vi;
        const float sh = std::exp2 ((p[2] - 0.5f) * 2.0f), q = 3.0f + 17.0f * p[1], dr = 1.0f + 5.0f * p[3];
        const float f1 = lin (F[vi][0], F[vi + 1][0], t) * sh, f2 = lin (F[vi][1], F[vi + 1][1], t) * sh;
        svf[0].set (f1, q, sr); svf[1].set (f2, q, sr); svf2[0].set (f1, q, sr); svf2[1].set (f2, q, sr);
        for (int i = 0; i < n; ++i)
        {
            float b1, h1, b2, h2; const float xl = softClip (L[i] * dr) / std::sqrt (dr), xr = softClip (R[i] * dr) / std::sqrt (dr);
            svf[0].tick (xl, b1, h1); svf[1].tick (xl, b2, h2); L[i] = (b1 * svf[0].k + 0.7f * b2 * svf[1].k) * 4.0f;
            svf2[0].tick (xr, b1, h1); svf2[1].tick (xr, b2, h2); R[i] = (b1 * svf2[0].k + 0.7f * b2 * svf2[1].k) * 4.0f;
        }
    }
    void resonator (float* L, float* R, int n, const float* p)
    {
        static const int chords[5][3] = { { 0, 12, 24 }, { 0, 7, 12 }, { 0, 4, 7 }, { 0, 3, 7 }, { 0, 5, 10 } };
        const int root = 36 + (int) std::round (p[0] * 36.0f);
        const int* ch = chords[std::clamp ((int) (p[2] * 4.99f), 0, 4)];
        const float q = 5.0f + 300.0f * p[1] * p[1];
        for (int k = 0; k < 3; ++k)
        {
            const float hz = 440.0f * std::exp2 ((root + ch[k] - 69) / 12.0f);
            svf[k].set (hz, q, sr); svf2[k].set (hz * 1.002f, q, sr);
        }
        op[0].setHz (800.0f * std::pow (20.0f, p[3]), sr); op[1].setHz (800.0f * std::pow (20.0f, p[3]), sr);
        const float g = 1.2f / std::sqrt (q);
        for (int i = 0; i < n; ++i)
        {
            float sl = 0, sr2 = 0;
            for (int k = 0; k < 3; ++k) { float b, h; svf[k].tick (L[i], b, h); sl += b; svf2[k].tick (R[i], b, h); sr2 += b; }
            L[i] = op[0].lp (softClip (sl * g)); R[i] = op[1].lp (softClip (sr2 * g));
        }
    }
    // ---------------- modulation
    void chorus (float* L, float* R, int n, const float* p)
    {
        const float rate = 0.05f + 4.0f * p[0] * p[0], depth = p[1] * 0.006f * sr, base = 0.012f * sr;
        op[0].setHz (2000.0f * std::pow (9.0f, p[3]), sr); op[1].setHz (2000.0f * std::pow (9.0f, p[3]), sr);
        for (int i = 0; i < n; ++i)
        {
            bl.push (L[i]); br.push (R[i]);
            ph += rate / sr; if (ph > 1) ph -= 1;
            const float a = 6.2831853f * (float) ph, off = p[2] * 2.1f;
            const float wl = bl.read (base + depth * (1 + std::sin (a))) + bl.read (base * 1.3f + depth * (1 + std::sin (a + 2.1f)));
            const float wr = br.read (base + depth * (1 + std::sin (a + off))) + br.read (base * 1.3f + depth * (1 + std::sin (a + off + 2.1f)));
            L[i] = op[0].lp (wl * 0.5f); R[i] = op[1].lp (wr * 0.5f);
        }
    }
    void flanger (float* L, float* R, int n, const float* p)
    {
        const float rate = 0.03f + 3.0f * p[0] * p[0], fb = (p[2] - 0.5f) * 1.85f;
        for (int i = 0; i < n; ++i)
        {
            ph += rate / sr; if (ph > 1) ph -= 1;
            const float a = std::sin (6.2831853f * (float) ph);
            const float d = (0.0003f + 0.008f * p[3] + p[1] * 0.004f * (1 + a)) * sr;
            const float d2 = (0.0003f + 0.008f * p[3] + p[1] * 0.004f * (1 - a)) * sr;
            const float wl = bl.read (d), wr = br.read (d2);
            bl.push (flush (L[i] + wl * fb)); br.push (flush (R[i] + wr * fb));
            L[i] = 0.5f * (L[i] + wl); R[i] = 0.5f * (R[i] + wr);
        }
    }
    void phaser (float* L, float* R, int n, const float* p)
    {
        const int ns = 2 + 2 * std::clamp ((int) (p[3] * 4.99f), 0, 4);
        const float rate = 0.02f + 3.0f * p[0] * p[0], fb = (p[2] - 0.5f) * 1.7f;
        for (int i = 0; i < n; i += 8)
        {
            ph += rate * 8 / sr; if (ph > 1) ph -= 1;
            const float a = 0.5f + 0.5f * std::sin (6.2831853f * (float) ph);
            const float hz = 200.0f * std::pow (25.0f, a * p[1] + (1 - p[1]) * 0.4f);
            for (int s = 0; s < ns && s < 6; ++s) { svf[s].set (hz * (1 + 0.1f * s), 0.6f, sr); svf2[s].set (hz * 1.15f * (1 + 0.1f * s), 0.6f, sr); }
            const int e = std::min (n, i + 8);
            for (int j = i; j < e; ++j)
            {
                float l = L[j] + fbL * fb, r = R[j] + fbR * fb;
                for (int s = 0; s < std::min (ns, 6); ++s)
                {
                    float b, h; const float lp = svf[s].tick (l, b, h); l = lp - svf[s].k * b + h;
                    float b2, h2; const float lp2 = svf2[s].tick (r, b2, h2); r = lp2 - svf2[s].k * b2 + h2;
                }
                fbL = flush (l); fbR = flush (r);
                L[j] = 0.5f * (L[j] + l); R[j] = 0.5f * (R[j] + r);
            }
        }
    }
    void tremolo (float* L, float* R, int n, const float* p, const Ctx& c)
    {
        const float beats = syncBeats (0.3f + p[0] * 0.7f);
        const float spb = sr * 60.0f / (float) c.bpm;
        for (int i = 0; i < n; ++i)
        {
            const float ph0 = (float) std::fmod ((c.ppq + (double) i / spb) / beats, 1.0);
            auto wave = [&] (float x) { x -= std::floor (x); const float s = 0.5f + 0.5f * std::sin (6.2831853f * x); const float q = x < 0.5f ? 1.0f : 0.0f; return lin (s, q, p[2]); };
            const float gl = 1.0f - p[1] * (1.0f - wave (ph0)), gr = 1.0f - p[1] * (1.0f - wave (ph0 + p[3] * 0.5f));
            L[i] *= gl; R[i] *= gr;
        }
    }
    // ---------------- delay / reverb
    void echo (float* L, float* R, int n, const float* p, const Ctx& c)
    {
        const float spb = sr * 60.0f / (float) c.bpm;
        const float t = std::min ((float) (bl.mask - 8), syncBeats (p[0]) * spb), fb = p[1] * 0.95f;
        op[0].setHz (600.0f * std::pow (25.0f, p[2]), sr); op[1].setHz (600.0f * std::pow (25.0f, p[2]), sr);
        const bool pp = p[3] > 0.5f; const float spread = pp ? 0 : p[3] * 2.0f;
        for (int i = 0; i < n; ++i)
        {
            const float a = bl.read (t), b = br.read (t * (1.0f + spread * 0.05f));
            if (pp) { bl.push (flush (0.5f * (L[i] + R[i]) + op[1].lp (b) * fb)); br.push (flush (op[0].lp (a) * fb)); }
            else { bl.push (flush (L[i] + op[0].lp (a) * fb)); br.push (flush (R[i] + op[1].lp (b) * fb)); }
            L[i] = a; R[i] = b;
        }
    }
    void grain (float* L, float* R, int n, const float* p, const Ctx& c)
    {
        const float spb = sr * 60.0f / (float) c.bpm;
        const float t = std::min ((float) (bl.mask - 9000), syncBeats (p[0]) * spb);
        const float ratio = std::exp2 (std::round ((p[2] - 0.5f) * 24.0f) / 12.0f), win = 0.06f * sr;
        for (int i = 0; i < n; ++i)
        {
            bl.push (L[i]); br.push (R[i]);
            ph += (1.0 - ratio) / win; ph -= std::floor (ph);
            const float a = (float) ph, a2 = a + 0.5f - std::floor (a + 0.5f);
            if (a < 0.01f && rng.uni() < 0.05f) shPitch[0] = rng.uni() * p[3] * 0.25f * sr;
            const float gate = rng.uni() < 0.2f + 0.8f * p[1] ? 1.0f : 0.0f;
            holdL += (gate - holdL) * 0.002f;
            const float dd = t + shPitch[0];
            L[i] = (bl.read (dd + a * win) * std::sin (kPi * a) + bl.read (dd + a2 * win) * std::sin (kPi * a2)) * holdL;
            R[i] = (br.read (dd * 1.03f + a2 * win) * std::sin (kPi * a2) + br.read (dd * 1.03f + a * win) * std::sin (kPi * a)) * holdL;
        }
    }
    void hall (float* L, float* R, int n, const float* p, bool shimmer)
    {
        fdn.set (shimmer ? 2 : 1, 0.4f + 11.0f * p[1] * p[1], p[0], shimmer ? 0.3f + 0.7f * p[3] : 1.0f - p[2], 1.2f, shimmer ? 20.0f : p[3] * 200.0f);
        const float shim = shimmer ? p[2] : 0.0f, win = 0.05f * sr;
        for (int i = 0; i < n; ++i)
        {
            float inL = L[i], inR = R[i];
            if (shim > 0.001f)
            {   // an octave-up copy of the tail fed back into the tank
                bl.push (fbL); br.push (fbR);
                ph += -1.0 / win; ph -= std::floor (ph);
                const float a = (float) ph, a2 = a + 0.5f - std::floor (a + 0.5f);
                inL += (bl.read (2 + a * win) * std::sin (kPi * a) + bl.read (2 + a2 * win) * std::sin (kPi * a2)) * shim * 0.5f;
                inR += (br.read (2 + a * win) * std::sin (kPi * a) + br.read (2 + a2 * win) * std::sin (kPi * a2)) * shim * 0.5f;
            }
            float ol, orr; fdn.tick (inL, inR, ol, orr);
            fbL = flush (ol); fbR = flush (orr);
            L[i] = ol * 1.5f; R[i] = orr * 1.5f;
        }
    }
    // ---------------- dynamics
    void comp (float* L, float* R, int n, const float* p)
    {
        const float thr = -50.0f + 50.0f * p[0], ratio = 1.0f + 19.0f * p[1] * p[1];
        env.set (0.1f + 60.0f * p[2] * p[2], 20.0f + 800.0f * p[3] * p[3], 0, sr);
        const float makeup = dbToGain (-thr * (1.0f - 1.0f / ratio) * 0.5f);
        for (int i = 0; i < n; ++i)
        {
            const float lv = gainToDb (env.tick (std::max (std::fabs (L[i]), std::fabs (R[i]))));
            const float over = lv - thr;
            const float g = over > 0 ? dbToGain (-over * (1.0f - 1.0f / ratio)) : 1.0f;
            L[i] *= g * makeup; R[i] *= g * makeup;
        }
    }
    void transient (float* L, float* R, int n, const float* p)
    {
        const float sp = 0.3f + p[2] * 2.0f;
        env.set (0.5f * sp, 40.0f * sp, 0, sr); env2.set (15.0f * sp, 200.0f * sp, 0, sr);
        const float at = (p[0] - 0.5f) * 2.0f, su = (p[1] - 0.5f) * 2.0f, out = dbToGain ((p[3] - 0.5f) * 24.0f);
        for (int i = 0; i < n; ++i)
        {
            const float x = std::max (std::fabs (L[i]), std::fabs (R[i]));
            const float f = env.tick (x), s = env2.tick (x);
            const float diff = gainToDb (f + 1e-6f) - gainToDb (s + 1e-6f);
            const float gDb = std::clamp (diff * at * 1.5f, -18.0f, 18.0f) + std::clamp (-diff * su * 1.0f, -18.0f, 18.0f);
            const float g = dbToGain (gDb) * out;
            L[i] *= g; R[i] *= g;
        }
    }
    void utility (float* L, float* R, int n, const float* p)
    {
        const float w = p[0] * 2.0f, pan = (p[1] - 0.5f) * 2.0f, g = dbToGain ((p[2] - 0.5f) * 48.0f);
        op[0].setHz (20.0f * std::pow (40.0f, p[3]), sr); op[1].setHz (20.0f * std::pow (40.0f, p[3]), sr);
        const float a = (pan + 1.0f) * 0.25f * kPi, gl = std::cos (a) * 1.414f, gr = std::sin (a) * 1.414f;
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            if (p[3] > 0.01f) { l = op[0].hp (l); r = op[1].hp (r); }
            const float m = 0.5f * (l + r), s = 0.5f * (l - r) * w;
            L[i] = (m + s) * gl * g; R[i] = (m - s) * gr * g;
        }
    }
};

} // namespace ak
