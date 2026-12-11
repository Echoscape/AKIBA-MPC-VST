// AKIBA for the MPC (standalone) by ECHOSCAPE - creative multi-FX rack with a neon Tokyo face.
//
// 8 slots x 26 original effects, an 8 x 16 FX sequencer grid (gates each slot's wet signal in time),
// an 8 x 8 modulation matrix (LFO 1, LFO 2, GEN, RANDOM, ENV, PAD X, PAD Y, MACRO -> each slot's target
// control), ANIMATE / RANDOMIZE / dice, serial or parallel routing and a master glue / tone / limiter.

#include "mpc_plugin.h"
#include "core/Engine.h"
#include "Vis.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

using namespace ak;

namespace {

std::vector<std::string> numbers (int n) { std::vector<std::string> v; for (int i = 0; i < n; ++i) v.push_back (std::to_string (i)); return v; }
std::vector<std::string> fxNames() { std::vector<std::string> v; for (int i = 0; i < kNumFx; ++i) v.push_back (fxInfo (i).name); return v; }
std::vector<std::string> syncNames() { std::vector<std::string> v; for (int i = 0; i < 12; ++i) v.push_back (syncName ((i + 0.5f) / 12.0f)); return v; }
const char* kNotes[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

// which control ANIMATE prefers to move, per effect
int bestTarget (int t)
{
    switch (t)
    {
        case fxEcho: case fxComb: return 1;
        case fxHall: case fxShimmer: return 0;
        case fxTremolo: case fxChopper: return 1;
        case fxUtility: return 1;
        case fxGrain: return 2;
        default: return 0;
    }
}
// controls that feed back: RANDOMIZE keeps them out of the runaway zone
bool isFeedback (int t, int j)
{
    return (t == fxPitch && j == 3) || (t == fxFreqShift && j == 2) || (t == fxReverse && j == 3) || (t == fxEcho && j == 1)
        || (t == fxFlanger && j == 2) || (t == fxPhaser && j == 2) || (t == fxComb && j == 1) || (t == fxResonator && j == 1)
        || (t == fxHall && j == 1) || (t == fxShimmer && (j == 1 || j == 2));
}

struct Preset { const char* name; std::function<void (std::function<void (const std::string&, float)>)> make; };

} // namespace

class Akiba : public mpc::Plugin
{
public:
    Akiba() : mpc::Plugin (makeInfo())
    {
        std::vector<std::string> pn; for (auto& p : presets()) pn.push_back (p.name);
        pPreset = addParam (mpc::choiceParam ("preset", "Preset", pn, 0));
        pAnimate = addParam (mpc::boolParam ("animate", "Animate", false));
        pRandom = addParam (mpc::boolParam ("randomize", "Randomize", false));
        pDiceSeq = addParam (mpc::boolParam ("dice_seq", "Dice Seq", false));
        pDiceRack = addParam (mpc::boolParam ("dice_rack", "New Rack", false));
        pClearMod = addParam (mpc::boolParam ("clear_mod", "Clear Mod", false));
        pRouting = addParam (mpc::choiceParam ("routing", "Routing", { "Serial", "Parallel" }, 0));
        pMaster = addParam (mpc::floatParam ("master_mix", "Master Mix", 0, 100, 100, "%", 0));
        pGlue = addParam (mpc::floatParam ("glue", "Glue", 0, 100, 0, "%", 0));
        pTone = addParam (mpc::floatParam ("tone", "Tone", -100, 100, 0, "%", 0));
        pLimiter = addParam (mpc::boolParam ("limiter", "Limiter", true));
        pOutput = addParam (mpc::floatParam ("output", "Output", -24, 12, 0, "dB", 1));
        pPadX = addParam (mpc::floatParam ("pad_x", "Pad X", 0, 1, 0.5f, "", 3));
        pPadY = addParam (mpc::floatParam ("pad_y", "Pad Y", 0, 1, 0.5f, "", 3));
        pMacro = addParam (mpc::floatParam ("macro", "Macro", 0, 100, 0, "%", 0));
        for (int s = 0; s < kSlots; ++s)
        {
            const std::string n = std::to_string (s + 1), S = "S" + n + " ";
            SlotIdx& x = slot[s];
            x.fx = addParam (mpc::choiceParam (keep ("s" + n + "_fx"), keep (S + "FX"), fxNames(), 0));
            x.on = addParam (mpc::boolParam (keep ("s" + n + "_on"), keep (S + "On"), true));
            for (int j = 0; j < 4; ++j)
                x.p[j] = addParam (mpc::floatParam (keep ("s" + n + "_" + (char) ('a' + j)), keep (S + (char) ('A' + j)), 0, 100, 50, "%", 0));
            x.mix = addParam (mpc::floatParam (keep ("s" + n + "_mix"), keep (S + "Mix"), 0, 100, 100, "%", 0));
            x.gain = addParam (mpc::floatParam (keep ("s" + n + "_gain"), keep (S + "Gain"), -24, 12, 0, "dB", 1));
            x.target = addParam (mpc::choiceParam (keep ("s" + n + "_target"), keep (S + "Target"), { "A", "B", "C", "D" }, 0));
        }
        pSeqOn = addParam (mpc::boolParam ("seq_on", "Seq On", true));
        pSeqLen = addParam (mpc::intParam ("seq_length", "Seq Length", 1, kSteps, 16));
        pSeqRate = addParam (mpc::choiceParam ("seq_rate", "Seq Rate", syncNames(), 9));
        pSwing = addParam (mpc::floatParam ("swing", "Swing", 0, 100, 0, "%", 0));
        for (int s = 0; s < kSlots; ++s)
            for (int k = 0; k < kSteps; ++k)
                pStep[s][k] = addParam (mpc::boolParam (keep ("step_" + std::to_string (s + 1) + "_" + std::to_string (k + 1)),
                                                        keep ("S" + std::to_string (s + 1) + " Step " + std::to_string (k + 1)), true));
        for (int q = 0; q < kSrc; ++q)
            for (int s = 0; s < kSlots; ++s)
                pDepth[q][s] = addParam (mpc::floatParam (keep ("mod_" + std::to_string (q + 1) + "_" + std::to_string (s + 1)),
                                                          keep (std::string (srcName (q)) + ">S" + std::to_string (s + 1)), -100, 100, 0, "%", 0));
        const std::vector<std::string> shapes = { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H" };
        for (int i = 0; i < 2; ++i)
        {
            const std::string n = "LFO " + std::to_string (i + 1);
            pLfoShape[i] = addParam (mpc::choiceParam (keep ("lfo" + std::to_string (i + 1) + "_shape"), keep (n + " Shape"), shapes, i == 0 ? 0 : 1));
            pLfoSync[i] = addParam (mpc::boolParam (keep ("lfo" + std::to_string (i + 1) + "_sync"), keep (n + " Sync"), true));
            pLfoRate[i] = addParam (mpc::floatParam (keep ("lfo" + std::to_string (i + 1) + "_rate"), keep (n + " Rate"), 0, 100, i == 0 ? 25 : 55, "%", 0));
        }
        pGenRate = addParam (mpc::choiceParam ("gen_rate", "GEN Rate", syncNames(), 9));
        pGenLen = addParam (mpc::intParam ("gen_length", "GEN Length", 1, 16, 8));
        pGenFill = addParam (mpc::floatParam ("gen_fill", "GEN Fill", 0, 100, 70, "%", 0));
        pGenSmooth = addParam (mpc::floatParam ("gen_smooth", "GEN Smooth", 0, 100, 20, "%", 0));
        pGenSeed = addParam (mpc::intParam ("gen_seed", "GEN Seed", 0, 999, 1));
        pRandRate = addParam (mpc::choiceParam ("rand_rate", "RANDOM Rate", syncNames(), 7));
        pRandSmooth = addParam (mpc::floatParam ("rand_smooth", "RANDOM Smooth", 0, 100, 30, "%", 0));
        pEnvGain = addParam (mpc::floatParam ("env_gain", "ENV Gain", -18, 18, 0, "dB", 1));
        pEnvAtk = addParam (mpc::floatParam ("env_attack", "ENV Attack", 0, 100, 10, "%", 0));
        pEnvRel = addParam (mpc::floatParam ("env_release", "ENV Release", 0, 100, 30, "%", 0));
        // visuals (display only)
        auto vis = [&] (const std::string& id, const std::string& name, int steps)
        { auto p = mpc::choiceParam (keep (id), keep (name), numbers (steps), 0); p.automatable = false; return addParam (p); };
        pVisSlot = vis ("vis_slot_1", "Vis Slot 1", 12);
        for (int s = 1; s < kSlots; ++s) vis ("vis_slot_" + std::to_string (s + 1), "Vis Slot " + std::to_string (s + 1), 12);
        pVisStep = vis ("vis_step", "Vis Step", kSteps + 1);
        pVisSrc = vis ("vis_src_1", "Vis Src 1", 11);
        for (int q = 1; q < kSrc; ++q) vis ("vis_src_" + std::to_string (q + 1), "Vis Src " + std::to_string (q + 1), 11);
        pVisIn = vis ("vis_in", "Vis In", 16);
        pVisOut = vis ("vis_out", "Vis Out", 16);
        for (int& v : lastVis) v = -1;

        applyPreset (0);
    }

    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        engine.prepare (sr);
        mIn[0].prepare (sr); mIn[1].prepare (sr); mOut[0].prepare (sr); mOut[1].prepare (sr); clock.prepare (sr);
    }
    void reset() override { engine.reset(); clock.holdFor (sr, 2.0); }

    void process (mpc::ProcessContext& ctx) override
    {
        if (ctx.numOutputs < 2) return;
        const int n = ctx.numFrames;
        float* L = ctx.outputs[0]; float* R = ctx.outputs[1];
        const float* inL = (ctx.inputs && ctx.numInputs > 0 && ctx.inputs[0]) ? ctx.inputs[0] : L;
        const float* inR = (ctx.inputs && ctx.numInputs > 1 && ctx.inputs[1]) ? ctx.inputs[1] : inL;
        for (int i = 0; i < n; ++i) { const float l = inL[i], r = inR[i]; mIn[0].push (l); mIn[1].push (r); L[i] = l; R[i] = r; }
        for (int t : { pAnimate, pRandom, pDiceSeq, pDiceRack, pClearMod }) if (getBool (t)) set (t, 0.0f);
        if (const int r = requested.exchange (0)) runDice (r);     // a few hundred param writes, done between blocks
        fill();
        const auto& t = ctx.transport;
        engine.setTransport (t.valid && t.playing && t.ppqValid, t.ppqValid ? t.ppqPos : 0.0, (t.valid && t.tempoValid) ? t.bpm : 120.0);
        engine.process (L, R, n);
        for (int i = 0; i < n; ++i) { mOut[0].push (L[i]); mOut[1].push (R[i]); }
        if (clock.tick (n)) updateVisuals();
    }

    void parameterChanged (int index, float plain) override
    {
        if (applying) return;
        if (index == pPreset) { applyPreset ((int) std::lround (plain)); return; }
        if (plain < 0.5f) return;
        int req = 0;
        if (index == pAnimate) req = 1; else if (index == pRandom) req = 2; else if (index == pDiceSeq) req = 4;
        else if (index == pDiceRack) req = 8; else if (index == pClearMod) req = 16;
        if (req) requested.fetch_or (req);           // run by process() between blocks, so a project restore never rolls dice
    }

    bool formatValue (int index, float plain, std::string& out) override
    {
        for (int s = 0; s < kSlots; ++s)
            for (int j = 0; j < 4; ++j)
                if (index == slot[s].p[j]) { out = ctlText (getInt (slot[s].fx), j, plain / 100.0f); return true; }
        for (int i = 0; i < 2; ++i)
            if (index == pLfoRate[i])
            {
                if (getBool (pLfoSync[i])) out = syncName (plain / 100.0f);
                else { char b[32]; std::snprintf (b, sizeof b, "%.2f Hz", 0.05 * std::pow (400.0, plain / 100.0)); out = b; }
                return true;
            }
        return false;
    }

    // a project restores the params themselves; the dice requests must not fire on restore

    // test hooks
    int paramIndex (const std::string& n) { for (int i = 0; i < numParams(); ++i) if (param (i).name == n) return i; return -1; }
    Engine& eng() { return engine; }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name = "Akiba";
        info.vendor = "ECHOSCAPE";
        info.uniqueId = MPC_FOURCC ('E', 'C', 'a', 'k');
        info.version = 1000;
        info.isInstrument = false;
        info.numInputs = 2; info.numOutputs = 2;
        info.tailSamples = 44100 * 6;
        return info;
    }
    std::vector<std::unique_ptr<std::string>> strings;
    const char* keep (const std::string& s) { strings.push_back (std::make_unique<std::string> (s)); return strings.back()->c_str(); }

    struct SlotIdx { int fx, on, p[4], mix, gain, target; };

    static std::string pct (float v) { return std::to_string ((int) std::lround (v * 100)) + "%"; }
    std::string ctlText (int t, int j, float v)
    {
        const FxInfo& f = fxInfo (t);
        std::string val = pct (v);
        char b[48];
        if (t == fxPitch && j == 0) { const int st = (int) std::round ((v - 0.5f) * 24.0f); std::snprintf (b, sizeof b, "%+d st", st); val = b; }
        else if (t == fxGrain && j == 2) { const int st = (int) std::round ((v - 0.5f) * 24.0f); std::snprintf (b, sizeof b, "%+d st", st); val = b; }
        else if (t == fxFreqShift && j == 0) { const float x = (v - 0.5f) * 2.0f; std::snprintf (b, sizeof b, "%+.0f Hz", (x < 0 ? -1.0f : 1.0f) * (std::pow (1000.0f, std::fabs (x)) - 1.0f)); val = b; }
        else if ((t == fxEcho || t == fxGrain) && j == 0) val = syncName (v);
        else if ((t == fxTremolo && j == 0)) val = syncName (0.3f + v * 0.7f);
        else if ((t == fxChopper && j == 0)) val = syncName (0.45f + v * 0.55f);
        else if (t == fxStutter && j == 0) { static const char* r[6] = { "1/8", "1/16", "1/32", "1/64", "1/128", "1/256" }; val = r[std::clamp ((int) (v * 5.99f), 0, 5)]; }
        else if (t == fxReverse && j == 0) { static const char* r[5] = { "1/16", "1/8", "1/4", "1/2", "1 bar" }; val = r[std::clamp ((int) (v * 4.99f), 0, 4)]; }
        else if (t == fxResonator && j == 0) { const int m = 36 + (int) std::round (v * 36.0f); val = std::string (kNotes[m % 12]) + std::to_string (m / 12 - 2); }
        else if (t == fxResonator && j == 2) { static const char* c[5] = { "Octaves", "Fifth", "Major", "Minor", "Sus4" }; val = c[std::clamp ((int) (v * 4.99f), 0, 4)]; }
        else if (t == fxPhaser && j == 3) { val = std::to_string (2 + 2 * std::clamp ((int) (v * 4.99f), 0, 4)) + " st."; }
        else if (t == fxEcho && j == 3) val = v > 0.5f ? "Ping-Pong" : "Spread " + pct (v * 2.0f);
        else if (t == fxFilter && j == 2) val = v < 0.25f ? "Low Pass" : v < 0.75f ? (std::fabs (v - 0.5f) < 0.1f ? "Band Pass" : pct (v)) : "High Pass";
        else if (t == fxFormant && j == 0) { static const char* vw[5] = { "A", "E", "I", "O", "U" }; val = vw[std::clamp ((int) std::lround (v * 4.0f), 0, 4)]; }
        return std::string (f.p[j]) + " " + val;
    }

    // -------------------------------------------------------- params -> engine
    void fill()
    {
        Params& p = engine.p;
        for (int s = 0; s < kSlots; ++s)
        {
            auto& o = p.slot[s]; const SlotIdx& x = slot[s];
            o.type = getInt (x.fx); o.on = getBool (x.on);
            for (int j = 0; j < 4; ++j) o.p[j] = get (x.p[j]) / 100.0f;
            o.mix = get (x.mix) / 100.0f; o.gain = dbToGain (get (x.gain)); o.target = getInt (x.target);
            for (int k = 0; k < kSteps; ++k) p.steps[s][k] = getBool (pStep[s][k]);
        }
        p.seqOn = getBool (pSeqOn); p.seqLength = getInt (pSeqLen); p.seqRate = (getInt (pSeqRate) + 0.5f) / 12.0f; p.swing = get (pSwing) / 100.0f;
        for (int q = 0; q < kSrc; ++q) for (int s = 0; s < kSlots; ++s) p.depth[q][s] = get (pDepth[q][s]) / 100.0f;
        for (int i = 0; i < 2; ++i) { p.lfo[i].shape = getInt (pLfoShape[i]); p.lfo[i].sync = getBool (pLfoSync[i]); p.lfo[i].rate = get (pLfoRate[i]) / 100.0f; }
        p.genRate = (getInt (pGenRate) + 0.5f) / 12.0f; p.genLength = getInt (pGenLen); p.genFill = get (pGenFill) / 100.0f;
        p.genSmooth = get (pGenSmooth) / 100.0f; p.genSeed = getInt (pGenSeed);
        p.randRate = (getInt (pRandRate) + 0.5f) / 12.0f; p.randSmooth = get (pRandSmooth) / 100.0f;
        p.envGain = get (pEnvGain) / 36.0f + 0.5f; p.envAttack = get (pEnvAtk) / 100.0f; p.envRelease = get (pEnvRel) / 100.0f;
        p.padX = get (pPadX); p.padY = get (pPadY); p.macro = get (pMacro) / 100.0f;
        p.routing = getInt (pRouting); p.masterMix = get (pMaster) / 100.0f; p.glue = get (pGlue) / 100.0f;
        p.tone = get (pTone) / 100.0f; p.limiter = getBool (pLimiter); p.outDb = get (pOutput);
    }

    // -------------------------------------------------------- dice
    uint32_t rs = 0x5EED;
    float rnd() { rs ^= (uint32_t) std::chrono::steady_clock::now().time_since_epoch().count(); rs = rs * 1664525u + 1013904223u; return (rs >> 8) / 16777216.0f; }
    void put (int k, float v) { set (k, v); }

    void animate()
    {
        // coordinated motion: each active slot gets one or two sources on its most musical control
        const float lfoRates[4] = { 0.0f, 25.0f, 45.0f, 60.0f };       // 1 bar, 1/2-ish, 1/4, 1/8 (sync positions)
        put (pLfoSync[0], 1); put (pLfoSync[1], 1);
        put (pLfoRate[0], lfoRates[(int) (rnd() * 2.99f)]); put (pLfoRate[1], lfoRates[1 + (int) (rnd() * 2.99f)]);
        put (pLfoShape[0], (float) (int) (rnd() * 4)); put (pLfoShape[1], (float) (int) (rnd() * 6));
        put (pGenSeed, (float) (int) (rnd() * 999)); put (pGenFill, 40.0f + rnd() * 50.0f); put (pGenLen, (float) (4 << (int) (rnd() * 2.99f)) > 16 ? 16.0f : (float) (4 << (int) (rnd() * 2.0f)));
        put (pRandRate, (float) (7 + (int) (rnd() * 3)));
        for (int s = 0; s < kSlots; ++s)
        {
            for (int q = 0; q < kSrc; ++q) put (pDepth[q][s], 0.0f);
            const int t = getInt (slot[s].fx);
            if (t == fxEmpty) continue;
            put (slot[s].target, (float) bestTarget (t));
            const int srcs[5] = { sLfo1, sLfo2, sGen, sRand, sEnv };
            const int a = srcs[(int) (rnd() * 4.99f)];
            put (pDepth[a][s], (rnd() < 0.8f ? 1.0f : -1.0f) * (20.0f + rnd() * 40.0f));
            if (rnd() < 0.4f) { int b = srcs[(int) (rnd() * 4.99f)]; if (b != a) put (pDepth[b][s], (rnd() - 0.5f) * 50.0f); }
            put (pDepth[sPadX][s], s % 2 == 0 ? 30.0f : 0.0f); put (pDepth[sPadY][s], s % 2 == 1 ? 30.0f : 0.0f);
        }
    }
    void randomize()
    {
        for (int s = 0; s < kSlots; ++s)
        {
            const int t = getInt (slot[s].fx);
            if (t == fxEmpty) continue;
            for (int j = 0; j < 4; ++j)
            {
                float v = 10.0f + rnd() * 80.0f;
                if (isFeedback (t, j)) v = std::min (v, 75.0f);
                put (slot[s].p[j], v);
            }
            put (slot[s].mix, 40.0f + rnd() * 60.0f);
        }
    }
    void diceSeq()
    {
        for (int s = 0; s < kSlots; ++s)
        {
            if (getInt (slot[s].fx) == fxEmpty) continue;
            const float dens = 0.3f + rnd() * 0.6f;
            const int hits = std::max (1, (int) (dens * kSteps)), rot = (int) (rnd() * kSteps);
            for (int k = 0; k < kSteps; ++k)
            {   // a euclidean spread with a random rotation, plus a little noise
                const bool e = ((k + rot) * hits) % kSteps < hits;
                put (pStep[s][k], (rnd() < 0.12f ? ! e : e) ? 1.0f : 0.0f);
            }
        }
    }
    void newRack()
    {
        const int cats[8][4] = { { fxDrive, fxCrush, fxFold, fxTape }, { fxPitch, fxFreqShift, fxRing, fxPitch }, { fxStutter, fxReverse, fxVarispeed, fxChopper },
                                 { fxFilter, fxComb, fxFormant, fxResonator }, { fxChorus, fxFlanger, fxPhaser, fxTremolo }, { fxEcho, fxGrain, fxEcho, fxGrain },
                                 { fxHall, fxShimmer, fxHall, fxShimmer }, { fxComp, fxTransient, fxUtility, fxComp } };
        const int order[6] = { 2, 0, 3, 4, 5, 6 };      // time, colour, filter, motion, delay, space
        int s = 0;
        for (int c : order)
        {
            if (s >= kSlots) break;
            if (rnd() < (c == 6 || c == 3 ? 0.85f : 0.55f)) { put (slot[s].fx, (float) cats[c][(int) (rnd() * 3.99f)]); put (slot[s].on, 1); ++s; }
        }
        if (s == 0) { put (slot[0].fx, fxFilter); s = 1; }
        for (; s < kSlots; ++s) put (slot[s].fx, fxEmpty);
        randomize(); animate(); diceSeq();
    }
    void clearMod() { for (int q = 0; q < kSrc; ++q) for (int s = 0; s < kSlots; ++s) put (pDepth[q][s], 0.0f); }

    void runDice (int r)
    {
        applying = true;
        if (r & 8) newRack();
        if (r & 2) randomize();
        if (r & 1) animate();
        if (r & 4) diceSeq();
        if (r & 16) clearMod();
        applying = false;
        requestDisplayUpdate();
    }

    // -------------------------------------------------------- presets (original ECHOSCAPE)
    static const std::vector<Preset>& presets()
    {
        using Set = std::function<void (const std::string&, float)>;
        auto fx = [] (Set& s, int n, int type, float a, float b, float c, float d, float mix = 100, int target = 0)
        {
            const std::string S = "S" + std::to_string (n) + " ";
            s (S + "FX", (float) type); s (S + "A", a); s (S + "B", b); s (S + "C", c); s (S + "D", d); s (S + "Mix", mix); s (S + "Target", (float) target);
        };
        auto pat = [] (Set& s, int n, const char* bits) { for (int k = 0; k < kSteps; ++k) s ("S" + std::to_string (n) + " Step " + std::to_string (k + 1), bits[k] == 'x' ? 1.0f : 0.0f); };
        auto mod = [] (Set& s, const char* src, int n, float d) { s (std::string (src) + ">S" + std::to_string (n), d); };
        static const std::vector<Preset> P = {
            { "Neon Init", [=] (Set s) { fx (s, 1, fxFilter, 75, 20, 0, 0); fx (s, 2, fxEcho, 70, 35, 55, 70, 25); fx (s, 3, fxHall, 50, 40, 40, 20, 20); } },
            { "Shibuya Crossing", [=] (Set s) {
                fx (s, 1, fxStutter, 40, 35, 70, 30); fx (s, 2, fxFilter, 55, 45, 10, 20); fx (s, 3, fxEcho, 70, 45, 50, 80, 30, 1); fx (s, 4, fxHall, 60, 50, 40, 30, 25);
                pat (s, 3, "x...x...x...x.x."); mod (s, "LFO 1", 2, 45); mod (s, "GEN", 3, 30); s ("LFO 1 Rate", 25); } },
            { "Akiba Arcade", [=] (Set s) {
                fx (s, 1, fxCrush, 55, 60, 10, 60); fx (s, 2, fxChopper, 70, 80, 55, 20); fx (s, 3, fxPitch, 75, 30, 0, 0, 35); fx (s, 4, fxEcho, 75, 40, 70, 80, 25);
                pat (s, 3, "....x.......x..x"); mod (s, "GEN", 1, 35); s ("GEN Length", 8); } },
            { "Midnight Train", [=] (Set s) {
                fx (s, 1, fxTape, 45, 40, 30, 45); fx (s, 2, fxChorus, 30, 50, 60, 50, 60); fx (s, 3, fxFilter, 60, 25, 0, 10); fx (s, 4, fxHall, 70, 60, 50, 30, 35);
                mod (s, "LFO 1", 3, 30); s ("LFO 1 Rate", 0); } },
            { "Glitch Kanji", [=] (Set s) {
                fx (s, 1, fxStutter, 60, 50, 60, 40); fx (s, 2, fxReverse, 40, 35, 30, 20); fx (s, 3, fxFreqShift, 55, 30, 20, 50, 40); fx (s, 4, fxGrain, 55, 70, 75, 40, 30, 2);
                pat (s, 3, "x.x.....x.x....."); pat (s, 4, "....xxxx....xxxx"); mod (s, "RANDOM", 3, 40); } },
            { "Vapor Mall", [=] (Set s) {
                fx (s, 1, fxVarispeed, 100, 40, 30, 40); fx (s, 2, fxChorus, 20, 60, 70, 40); fx (s, 3, fxFilter, 55, 15, 0, 0); fx (s, 4, fxShimmer, 70, 60, 30, 50, 35);
                mod (s, "LFO 2", 3, 25); s ("LFO 2 Rate", 25); } },
            { "Hyperpop Sparkle", [=] (Set s) {
                fx (s, 1, fxPitch, 100, 30, 15, 0, 35); fx (s, 2, fxFlanger, 35, 50, 70, 20, 50); fx (s, 3, fxEcho, 80, 40, 75, 90, 30); fx (s, 4, fxComp, 50, 40, 20, 40);
                pat (s, 1, "x.x.x.x.x.x.xxxx"); mod (s, "LFO 1", 2, 30); } },
            { "Rain on Neon", [=] (Set s) {
                fx (s, 1, fxFilter, 50, 55, 25, 10); fx (s, 2, fxPhaser, 25, 70, 60, 50, 60); fx (s, 3, fxEcho, 55, 50, 40, 30, 25); fx (s, 4, fxHall, 80, 65, 60, 40, 30);
                mod (s, "LFO 1", 1, 40); mod (s, "ENV", 1, 25); s ("LFO 1 Shape", 1); } },
            { "Kawaii Crush", [=] (Set s) {
                fx (s, 1, fxCrush, 45, 45, 0, 70); fx (s, 2, fxFormant, 20, 60, 60, 20, 65); fx (s, 3, fxEcho, 70, 35, 65, 80, 30);
                mod (s, "LFO 2", 2, 60); s ("LFO 2 Shape", 2); s ("LFO 2 Rate", 25); } },
            { "Drift Drive", [=] (Set s) {
                fx (s, 1, fxDrive, 55, 45, 55, 50); fx (s, 2, fxFilter, 60, 40, 0, 30); fx (s, 3, fxUtility, 70, 50, 50, 10); fx (s, 4, fxTremolo, 40, 40, 30, 100, 100, 1);
                mod (s, "PAD X", 2, 50); mod (s, "PAD Y", 1, 40); } },
            { "Shimmer Shrine", [=] (Set s) {
                fx (s, 1, fxResonator, 42, 45, 40, 50, 45); fx (s, 2, fxShimmer, 75, 70, 50, 60, 50);
                mod (s, "LFO 1", 1, 15); s ("LFO 1 Rate", 0); } },
            { "Bullet Train", [=] (Set s) {
                fx (s, 1, fxPitch, 50, 40, 20, 0, 100); fx (s, 2, fxFlanger, 15, 40, 60, 30, 40); fx (s, 3, fxUtility, 60, 50, 50, 5, 100, 1);
                mod (s, "LFO 1", 1, 25); mod (s, "LFO 2", 3, 70); s ("LFO 1 Shape", 3); s ("LFO 1 Rate", 0); } },
            { "Lofi Ramen", [=] (Set s) {
                fx (s, 1, fxTape, 55, 50, 40, 60); fx (s, 2, fxCrush, 25, 30, 20, 40, 50); fx (s, 3, fxComp, 55, 40, 30, 50); fx (s, 4, fxHall, 40, 35, 60, 10, 15);
                s ("Glue", 30); s ("Tone", -25); } },
            { "Pachinko Gates", [=] (Set s) {
                fx (s, 1, fxChopper, 80, 70, 40, 15); fx (s, 2, fxComb, 50, 75, 30, 50, 50); fx (s, 3, fxEcho, 65, 45, 50, 80, 30);
                pat (s, 2, "x..x..x..x..x.x."); mod (s, "GEN", 2, 45); s ("GEN Length", 16); } },
            { "Tokyo Tower", [=] (Set s) {
                fx (s, 1, fxFilter, 78, 30, 0, 10); fx (s, 2, fxChorus, 40, 40, 80, 60, 50); fx (s, 3, fxGrain, 70, 60, 74, 30, 35); fx (s, 4, fxShimmer, 80, 70, 40, 60, 30);
                mod (s, "MACRO", 1, 60); mod (s, "MACRO", 4, 30); } },
            { "Empty Rack", [=] (Set) {} } };
        return P;
    }

    void applyPreset (int i)
    {
        const auto& ps = presets();
        i = std::clamp (i, 0, (int) ps.size() - 1);
        applying = true;
        for (int k = 0; k < numParams(); ++k)
        {
            if (k == pPreset || param (k).name.rfind ("Vis ", 0) == 0 || k == pPadX || k == pPadY) continue;
            set (k, param (k).def);
        }
        std::function<void (const std::string&, float)> setter = [this] (const std::string& n, float v) { const int k = paramIndex (n); if (k >= 0) set (k, v); };
        ps[(size_t) i].make (setter);
        applying = false;
        requestDisplayUpdate();
    }

    // -------------------------------------------------------- visuals
    void show (int index, int value, int k) { if (lastVis[k] != value) { lastVis[k] = value; set (index, (float) value); } }
    void updateVisuals()
    {
        for (int s = 0; s < kSlots; ++s) show (pVisSlot + s, vis::level (engine.slotActivity[s], -42.0f, 12), s);
        show (pVisStep, engine.seqStep.load() + 1, 8);
        for (int q = 0; q < kSrc; ++q)
        {
            float v = engine.srcValue[q];
            if (q == sLfo1 || q == sLfo2) v = 0.5f + 0.5f * v;
            show (pVisSrc + q, std::clamp ((int) std::lround (v * 10.0f), 0, 10), 9 + q);
        }
        show (pVisIn, vis::level (std::max (mIn[0].env, mIn[1].env), -48.0f, 16), 20);
        show (pVisOut, vis::level (std::max (mOut[0].env, mOut[1].env), -48.0f, 16), 21);
        mIn[0].flush(); mIn[1].flush(); mOut[0].flush(); mOut[1].flush();
    }

    int pPreset, pAnimate, pRandom, pDiceSeq, pDiceRack, pClearMod, pRouting, pMaster, pGlue, pTone, pLimiter, pOutput, pPadX, pPadY, pMacro;
    SlotIdx slot[kSlots];
    int pSeqOn, pSeqLen, pSeqRate, pSwing, pStep[kSlots][kSteps], pDepth[kSrc][kSlots];
    int pLfoShape[2], pLfoSync[2], pLfoRate[2], pGenRate, pGenLen, pGenFill, pGenSmooth, pGenSeed, pRandRate, pRandSmooth, pEnvGain, pEnvAtk, pEnvRel;
    int pVisSlot, pVisStep, pVisSrc, pVisIn, pVisOut;

    Engine engine;
    double sr = 44100;
    std::atomic<bool> applying { false };
    std::atomic<int> requested { 0 };
    vis::Meter mIn[2], mOut[2];
    vis::Clock clock;
    int lastVis[32];
};

MPC_PLUGIN_ENTRY (Akiba)
