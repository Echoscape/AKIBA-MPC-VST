// Offline: every effect at full mix with modulation, every preset, dice buttons; stability, level, CPU; demo WAVs.
#include "../src/Akiba.cpp"
#include <chrono>
static void wav (const std::string& path, const std::vector<float>& L, const std::vector<float>& R, int sr)
{
    FILE* f = std::fopen (path.c_str(), "wb"); if (! f) return;
    const uint32_t n = (uint32_t) L.size(), data = n * 4, riff = 36 + data, br = sr * 4, fl = 16; const uint16_t ch = 2, bits = 16, fmt = 1, ba = 4;
    std::fwrite ("RIFF", 1, 4, f); std::fwrite (&riff, 4, 1, f); std::fwrite ("WAVEfmt ", 1, 8, f); std::fwrite (&fl, 4, 1, f); std::fwrite (&fmt, 2, 1, f);
    std::fwrite (&ch, 2, 1, f); std::fwrite (&sr, 4, 1, f); std::fwrite (&br, 4, 1, f); std::fwrite (&ba, 2, 1, f); std::fwrite (&bits, 2, 1, f);
    std::fwrite ("data", 1, 4, f); std::fwrite (&data, 4, 1, f);
    for (uint32_t i = 0; i < n; ++i) { int16_t a = (int16_t) std::clamp (L[i] * 32767.0f, -32767.0f, 32767.0f), b = (int16_t) std::clamp (R[i] * 32767.0f, -32767.0f, 32767.0f); std::fwrite (&a, 2, 1, f); std::fwrite (&b, 2, 1, f); }
    std::fclose (f);
}
static std::vector<float> inL, inR;
static void makeInput (int len, int sr)
{
    inL.resize (len); inR.resize (len); uint32_t r = 1;
    for (int i = 0; i < len; ++i)
    {
        const double t = (double) i / sr, beat = t * 2.0, fb = beat - std::floor (beat);
        const double kick = std::sin (2 * M_PI * (50 + 120 * std::exp (-fb * 30)) * fb * 0.5) * std::exp (-fb * 8) * 0.5;
        r = r * 1664525u + 1013904223u; const double nz = ((r >> 9) / 4194304.0 - 1.0);
        const double h8 = beat * 2 - std::floor (beat * 2);
        double chord = 0; for (double f : { 220.0, 277.18, 329.63 }) chord += (2 * std::fmod (t * f, 1.0) - 1) * 0.07;
        inL[i] = (float) (kick + nz * std::exp (-h8 * 40) * 0.12 + chord); inR[i] = (float) (kick + nz * std::exp (-h8 * 40) * 0.1 + chord);
    }
}
static double render (Akiba& a, std::vector<float>& L, std::vector<float>& R, int sr, float& peak, bool& bad)
{
    L = inL; R = inR; const int len = (int) L.size();
    float* outs[2]; const float* ins[2];
    mpc::ProcessContext ctx {}; ctx.numOutputs = 2; ctx.numInputs = 2; ctx.numFrames = 256;
    ctx.transport.valid = true; ctx.transport.playing = true; ctx.transport.ppqValid = true; ctx.transport.tempoValid = true; ctx.transport.bpm = 120;
    auto t0 = std::chrono::steady_clock::now();
    for (int p = 0; p + 256 <= len; p += 256)
    {
        outs[0] = L.data() + p; outs[1] = R.data() + p; ins[0] = outs[0]; ins[1] = outs[1];
        ctx.outputs = outs; ctx.inputs = (float**) ins; ctx.transport.ppqPos = p / (double) sr * 2.0;
        a.process (ctx);
    }
    const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    peak = 0; bad = false;
    for (int i = 0; i < len; ++i) { if (! std::isfinite (L[i]) || ! std::isfinite (R[i])) bad = true; peak = std::max (peak, std::fabs (L[i])); }
    return ms / (len / (double) sr * 1000.0) * 100.0;
}
int main (int argc, char** argv)
{
    const int sr = 44100, len = sr * 4; makeInput (len, sr);
    const std::string demo = argc > 1 ? argv[1] : "";
    int fails = 0; std::vector<float> L, R; float pk; bool bad;
    // each effect alone, full mix, LFO 1 on control A at 50%
    for (int t = 1; t < kNumFx; ++t)
    {
        Akiba a; a.prepare (sr, 256);
        a.set (a.paramIndex ("Preset"), 15); a.parameterChanged (a.paramIndex ("Preset"), 15);   // empty rack
        a.set (a.paramIndex ("S1 FX"), (float) t);
        for (int j = 0; j < 4; ++j) a.set (a.paramIndex (std::string ("S1 ") + (char) ('A' + j)), 70.0f);
        a.set (a.paramIndex ("LFO 1>S1"), 60.0f); a.set (a.paramIndex ("Limiter"), 0.0f);
        const double cpu = render (a, L, R, sr, pk, bad);
        const bool ok = ! bad && pk < 4.0f && pk > 0.005f;
        if (! ok) ++fails;
        std::printf ("%-12s peak %5.2f  cpu %.2f%%  %s\n", fxInfo (t).name, pk, cpu, ok ? "" : "<-- CHECK");
        if (! demo.empty()) wav (demo + "/fx_" + fxInfo (t).name + ".wav", L, R, sr);
    }
    // presets
    for (int i = 0; i < 16; ++i)
    {
        Akiba a; a.prepare (sr, 256);
        a.set (a.paramIndex ("Preset"), (float) i); a.parameterChanged (a.paramIndex ("Preset"), (float) i);
        const double cpu = render (a, L, R, sr, pk, bad);
        const bool ok = ! bad && pk <= 1.0f && pk > 0.005f; if (! ok) ++fails;
        std::string n = a.param (a.paramIndex ("Preset")).choices.empty() ? std::to_string (i) : a.param (a.paramIndex ("Preset")).choices[(size_t) i];
        std::printf ("preset %-20s peak %.2f cpu %.2f%% %s\n", n.c_str(), pk, cpu, ok ? "" : "<-- CHECK");
        if (! demo.empty()) wav (demo + "/preset_" + n + ".wav", L, R, sr);
    }
    // dice: new rack x20, worst-case 8 heavy slots
    double worst = 0;
    for (int k = 0; k < 20; ++k)
    {
        Akiba a; a.prepare (sr, 256);
        a.set (a.paramIndex ("New Rack"), 1); a.parameterChanged (a.paramIndex ("New Rack"), 1);
        const double cpu = render (a, L, R, sr, pk, bad); worst = std::max (worst, cpu);
        if (bad || pk > 1.0f) { ++fails; std::printf ("dice rack %d bad peak %.2f\n", k, pk); }
    }
    {
        Akiba a; a.prepare (sr, 256);
        const int heavy[8] = { fxShimmer, fxHall, fxGrain, fxPitch, fxPhaser, fxResonator, fxFreqShift, fxChorus };
        for (int s = 0; s < 8; ++s) a.set (a.paramIndex ("S" + std::to_string (s + 1) + " FX"), (float) heavy[s]);
        const double cpu = render (a, L, R, sr, pk, bad);
        std::printf ("8 heavy slots: cpu %.2f%% peak %.2f\n", cpu, pk);
    }
    std::printf ("dice racks worst cpu %.2f%%\n%s\n", worst, fails ? "FAILURES" : "ALL OK");
    return fails;
}
