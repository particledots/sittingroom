// Sitting Room engine self-test. Plain C++, no Logic, no JUCE. Exits with an error if any check fails.
// "--match" prints the Out level that would level-match each preset.

#include <sittingroom/Engine.h>
#include <sittingroom/Presets.h>

#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
#include <string>

using namespace sitr;

static int checks = 0, failures = 0;
#define CHECK(cond, ...)                                          \
    do {                                                          \
        ++checks;                                                 \
        if (! (cond)) {                                           \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond); \
            std::printf (__VA_ARGS__);                            \
            std::printf ("\n");                                   \
            ++failures;                                           \
        }                                                         \
    } while (0)

using V = std::vector<float>;
struct Out { V l, r; };

// ------------------------------------------------------------------------------------------ helpers

// Only the stages asked for, not moving, centred, nothing going round, only the stages heard, chips that work.
static Params plain (int only = 0)
{
    Params p;
    p.source = MoveOff; p.move = 0.0f; p.uneven = 0.0f; p.feedback = 0.0f; p.breakdown = 0.0f; p.lag = 0.0f; p.mix = 1.0f; p.damp = 1.0f;
    p.first = timeKnobFor (kFirst, 0.2); p.size = timeKnobFor (kSize, 0.1);
    for (int k = 0; k < kNumStages; ++k) { p.stage[k].heard = k == only || only < 0; p.stage[k].pan = 0.0f; }
    return p;
}
static float setFirst (double s) { return timeKnobFor (kFirst, s); }
static float setSize (double s) { return timeKnobFor (kSize, s); }
// How loud stage k alone is in the mix, against a sound at 0 dB (the module's own levels, the nine together as loud as one).
static double wantLevel (int k) { double s = 0.0; for (int i = 0; i < kNumStages; ++i) s += (double) moduleLevel (i) * moduleLevel (i); return moduleLevel (k) / std::sqrt (s); }

static Out run (Engine& e, const V& l, const V& r, int block = 512, const std::function<void (long)>& before = {})
{
    Out o; o.l.assign (l.size(), 0.0f); o.r.assign (l.size(), 0.0f);
    for (std::size_t i = 0; i < l.size(); i += (std::size_t) block)
    {
        if (before) before ((long) i);
        const int n = (int) std::min<std::size_t> ((std::size_t) block, l.size() - i);
        e.process (l.data() + i, r.data() + i, o.l.data() + i, o.r.data() + i, n);
    }
    return o;
}
static Out once (const Params& p, double sr, const V& in, int block = 512)
{
    Engine e; e.setParams (p); e.prepare (sr);
    return run (e, in, in, block);
}
static V sine (double sr, double seconds, double hz, float amp)
{
    V v ((std::size_t) (sr * seconds));
    for (std::size_t i = 0; i < v.size(); ++i) v[i] = amp * (float) std::sin (2.0 * kPi * hz * (double) i / sr);
    return v;
}
static V noise (double sr, double seconds, float amp, unsigned seed)
{
    V v ((std::size_t) (sr * seconds));
    std::mt19937 g (seed); std::uniform_real_distribution<float> u (-amp, amp);
    for (auto& x : v) x = u (g);
    return v;
}
static double rms (const V& v, std::size_t a = 0, std::size_t b = (std::size_t) -1)
{
    b = std::min (b, v.size());
    double s = 0.0;
    for (std::size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
    return b > a ? std::sqrt (s / (double) (b - a)) : 0.0;
}
static double dB (double x) { return 20.0 * std::log10 (std::max (1.0e-12, x)); }
static double amplitudeAt (const V& v, std::size_t a, std::size_t b, double hz, double sr)
{
    b = std::min (b, v.size());
    double re = 0.0, im = 0.0, ws = 0.0;
    for (std::size_t i = a; i < b; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) (i - a) / (double) (b - a - 1));
        re += w * v[i] * std::cos (2.0 * kPi * hz * (double) i / sr);
        im += w * v[i] * std::sin (2.0 * kPi * hz * (double) i / sr);
        ws += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / ws;
}
static double peakOf (const Out& o)
{
    double m = 0.0;
    for (std::size_t i = 0; i < o.l.size(); ++i)
    {
        if (! std::isfinite (o.l[i]) || ! std::isfinite (o.r[i])) return 1.0e9;
        m = std::max (m, (double) std::max (std::fabs (o.l[i]), std::fabs (o.r[i])));
    }
    return m;
}
// Energy above "hz" (a click on a low tone shows up here).
static double highest (const V& v, double sr, double hz, std::size_t from)
{
    double worst = 0.0, x1[4] = {}, y1[4] = {};
    const double c = std::exp (-2.0 * kPi * hz / sr);
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        double x = v[i];
        for (int k = 0; k < 4; ++k) { const double y = c * (y1[k] + x - x1[k]); x1[k] = x; y1[k] = y; x = y; }
        if (i >= from) worst = std::max (worst, std::fabs (x));
    }
    return worst;
}

// Test material for level matching, each at -18 dB RMS: pink noise, a drum loop and a bass line (120 bpm).
static V material (int which, double sr, double seconds)
{
    const long n = (long) (seconds * sr);
    V v ((std::size_t) n);
    std::mt19937 g (1234u + (unsigned) which);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    double b[7] = {}, hx = 0.0, hy = 0.0, kick = 0.0, phase = 0.0;
    for (long i = 0; i < n; ++i)
    {
        const double t = (double) i / sr;
        double x = 0.0;
        if (which == 0)
        {
            const double w = u (g);
            b[0] = 0.99886 * b[0] + w * 0.0555179; b[1] = 0.99332 * b[1] + w * 0.0750759; b[2] = 0.96900 * b[2] + w * 0.1538520;
            b[3] = 0.86650 * b[3] + w * 0.3104856; b[4] = 0.55000 * b[4] + w * 0.5329522; b[5] = -0.7616 * b[5] - w * 0.0168980;
            const double p = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362;
            b[6] = w * 0.115926;
            hy = 0.9974 * (hy + p - hx); hx = p; x = hy;
        }
        else if (which == 1)
        {
            const double beat = std::fmod (t, 0.5), eighth = std::fmod (t, 0.25);
            const int no = (int) (t / 0.5) % 4;
            if (no == 0 || no == 2) { kick += (45.0 + 80.0 * std::exp (-beat / 0.03)) / sr; x += 0.9 * std::sin (2.0 * kPi * kick) * std::exp (-beat / 0.18); }
            else x += (0.45 * u (g) + 0.3 * std::sin (2.0 * kPi * 185.0 * beat)) * std::exp (-beat / 0.09);
            const double hat = u (g);
            hy = 0.95 * (hy + hat - hx); hx = hat;
            x += 0.25 * hy * std::exp (-eighth / 0.025);
        }
        else
        {
            static const int notes[8] = { 33, 33, 45, 40, 36, 36, 48, 43 };
            const double in = std::fmod (t, 0.25);
            phase += 440.0 * std::exp2 ((notes[(int) (t / 0.25) % 8] - 69) / 12.0) / sr; phase -= std::floor (phase);
            x = (2.0 * phase - 1.0) * std::exp (-in / 0.12) * std::min (1.0, in / 0.003);
        }
        v[(std::size_t) i] = (float) x;
    }
    const float k = (float) (std::pow (10.0, -18.0 / 20.0) / rms (v));
    for (auto& x : v) x *= k;
    return v;
}

// ------------------------------------------------------------------------------------------ 1. curves

static void testCurves()
{
    for (double s : { 0.03, 0.21, 0.64, 3.0 }) CHECK (std::fabs (timeSeconds (kFirst, setFirst (s)) - s) < 1.0e-5, "stage 1's knob and time agree at %.3f s", s);
    for (double s : { 0.015, 0.084, 0.3, 0.6 }) CHECK (std::fabs (timeSeconds (kSize, setSize (s)) - s) < 1.0e-5, "Size's knob and time agree at %.3f s", s);
    for (int i = 0; i < kNumNotes; ++i)
    {
        CHECK (noteIndex (noteKnob (i)) == i, "note %d", i);
        const double t = timeSecondsUsed (kFirst, noteKnob (i), true, 120.0);
        CHECK (std::fabs (t - kNoteBeats[i] * 0.5) < 1.0e-9, "%s at 120 bpm is %.4f s", kNoteNames[i], t);
    }
    CHECK (std::string (kNoteNames[noteIndexUsed (kFirst, noteKnob (13), 60.0)]) == "1/2 D", "1 bar at 60 bpm (4 s) falls back to 1/2 D");
    CHECK (std::string (kNoteNames[noteIndexUsed (kSize, noteKnob (13), 120.0)]) == "1/4", "Size: 1 bar at 120 bpm falls back to the longest that fits, 1/4 (%s)", kNoteNames[noteIndexUsed (kSize, noteKnob (13), 120.0)]);
    const Params d;
    CHECK (std::fabs (timeSeconds (kFirst, d.first) - 0.240) < 0.001 && std::fabs (timeSeconds (kSize, d.size) - 0.084) < 0.0005 && d.from == 5 && d.feedback == 0.6f && ! d.keepGoing && d.resonance == 0.0f,
           "first load is the approved draft's: 240 ms, 84 ms, 60%% from stage 6, Keep going off, Resonance 0 (%.4f, %.4f)", timeSeconds (kFirst, d.first), timeSeconds (kSize, d.size));
    CHECK (std::fabs (dampHz (d.damp) - 4000.0f) < 1.0f && std::fabs (tuneHz (d.tune) - 140.0f) < 0.5f && std::fabs (lagMs (d.lag) - 122.0f) < 0.6f && std::fabs (lfoHz (d.lfoRate) - 0.15f) < 0.001f,
           "and Damp 4 kHz, Tune 140 Hz, Lag 122 ms, LFO 0.15 Hz (%.1f, %.2f, %.2f, %.4f)", dampHz (d.damp), tuneHz (d.tune), lagMs (d.lag), lfoHz (d.lfoRate));
    CHECK (dryGain (0.0f) == 1.0f && wetGain (0.0f) == 0.0f && dryGain (1.0f) == 0.0f && wetGain (1.0f) == 1.0f && dryGain (0.5f) == 1.0f && wetGain (0.5f) == 1.0f, "Mix");
    CHECK (std::fabs (levelDb (kLevelUnity)) < 1.0e-4f && std::fabs (levelDb (1.0f) - 12.0f) < 1.0e-3f && levelGain (0.0f) == 0.0f, "Level");
    // the schematic's resistors: 1k into the next stage's 10k beside the output amplifier's own; 100k (68k for ALL) round it
    const double own[kNumStages] = { 47, 33, 33, 27, 22, 15, 15, 10, 10 };
    double worst = 0.0;
    for (int k = 0; k < kNumStages; ++k)
    {
        const double load = k == 8 ? own[k] : 10.0 * own[k] / (10.0 + own[k]), passed = load / (1.0 + load), amp = k == 8 ? 68.0 / own[k] : 100.0 / own[k] * 0.68;
        worst = std::max (worst, std::max (std::fabs (passed / kPassedOn[k] - 1.0), std::fabs (amp / (0.68 * kOutputGain[k]) - 1.0)));
    }
    CHECK (worst < 0.001, "what each stage hands on and how loud it is heard follow from the schematic's resistors (%.4f off)", worst);
    CHECK (std::fabs (1.0 / (2.0 * kPi * 10.0e3 * 1.0e-9) - Chip::kToneHz) < 1.0, "the tone filters are the schematic's: 10k with 1 nF, 1k with 10 nF");
}

// ------------------------------------------------------------------------------------------ 2. the nine stages: times, levels, which way up

// Where the sound comes back: the best match of what came out with what went in, and whether it is upside down.
static double measureDelay (const V& in, const V& out, double sr, double expected, long late, int& sign)
{
    const long d0 = (long) std::lround (expected * sr) + late, span = std::max<long> (24, (long) (0.004 * sr));
    double best = -1.0e9; long at = d0;
    auto score = [&] (long d) { double s = 0.0; for (std::size_t i = 0; i + (std::size_t) d < out.size(); ++i) if (in[i] != 0.0f) s += (double) in[i] * out[i + (std::size_t) d]; return s; };
    for (long d = d0 - span; d <= d0 + span; ++d) { const double s = score (d); if (std::fabs (s) > best) { best = std::fabs (s); sign = s > 0.0 ? 1 : -1; at = d; } }
    return (double) (at - late) / sr;
}
static V tap (double sr, double total, unsigned seed)                          // a short, soft burst of noise
{
    V in ((std::size_t) (sr * total), 0.0f);
    std::mt19937 g (seed); std::uniform_real_distribution<float> u (-0.3f, 0.3f);
    const float c = lowpass (3500.0, sr); float a = 0.0f, b = 0.0f;
    for (std::size_t i = 0; i < (std::size_t) (0.03 * sr); ++i) { a += c * (u (g) - a); b += c * (a - b); in[i] = b; }
    return in;
}

static void testStages()
{
    double worst = 0.0, off = 0.0; bool rightWayUp = true;
    struct Try { double sr, first, size; float uneven; };
    for (const Try& t : { Try { 48000.0, 0.030, 0.015, 0.0f }, Try { 44100.0, 0.240, 0.084, 0.25f }, Try { 48000.0, 1.3, 0.568, 0.0f }, Try { 48000.0, 3.0, 0.6, 1.0f }, Try { 96000.0, 0.1, 0.05, 0.7f }, Try { 192000.0, 0.1, 0.02, 0.0f } })
    {
        double at = 0.0;
        for (int k = 0; k < kNumStages; ++k)
        {
            at += k == 0 ? t.first : t.size * unevenFactor (k, t.uneven);
            auto p = plain (k); p.first = setFirst (t.first); p.size = setSize (t.size); p.uneven = t.uneven;
            const V in = tap (t.sr, at + 0.1, 3);
            Engine e; e.setParams (p); e.prepare (t.sr);
            const auto o = run (e, in, in);
            int sign = 0;
            worst = std::max (worst, std::fabs (measureDelay (in, o.l, t.sr, at, e.latencySamples(), sign) - at));
            rightWayUp = rightWayUp && sign == ((k % 2 == 0) != (k == 8) ? 1 : -1);                          // 9 comes into ALL without its own amplifier
        }
    }
    CHECK (worst < 0.0006, "all nine stages come at the right time, 30 ms to 9 s after the track (worst %.3f ms off)", worst * 1000.0);
    CHECK (rightWayUp, "every stage turns the sound upside down once more, and stage 9 stands like stage 8, as in the schematic");
    for (int k = 0; k < kNumStages; ++k)
    {
        const V in = sine (48000.0, 2.5, 400.0, 0.2f);
        const auto o = once (plain (k), 48000.0, in);
        off = std::max (off, std::fabs (dB (amplitudeAt (o.l, 72000, 120000, 400.0, 48000.0) / 0.2 / wantLevel (k))));
    }
    CHECK (off < 0.3, "each stage is as loud in the mix as the schematic makes it (worst %.2f dB off)", off);
    std::printf ("stages: times right to %.2f ms over the whole row, levels to %.2f dB, each the right way up\n", worst * 1000.0, off);
    // Heard: only the ear is closed, the sound walks on
    {
        auto p = plain (8); const V in = sine (48000.0, 2.5, 400.0, 0.2f);
        CHECK (rms (once (p, 48000.0, in).l, 72000) > 0.02, "stage 9 sounds while the other eight are not heard");
        p.stage[8].heard = false; CHECK (rms (once (p, 48000.0, in).l, 72000) < 1.0e-6, "nothing heard, nothing there");
    }
    // Synced
    double wrong = 0.0;
    for (double bpm : { 71.3, 97.0, 120.0, 174.0 })
        for (int k : { 0, 3 })
        {
            auto p = plain (k); p.firstSync = p.sizeSync = true; p.first = noteKnob (5); p.size = noteKnob (2);
            const double t = (0.5 + 0.25 * k) * 60.0 / bpm;
            Engine e; e.setParams (p); e.prepare (48000.0); e.setTransport (bpm, true, 0.0); e.reset();
            const V in = tap (48000.0, t + 0.1, 5);
            int sign = 0; const auto o = run (e, in, in);
            wrong = std::max (wrong, std::fabs (measureDelay (in, o.l, 48000.0, t, e.latencySamples(), sign) - t));
        }
    CHECK (wrong < 0.0004, "synced stages follow the tempo at 71.3 to 174 bpm (worst %.3f ms off)", wrong * 1000.0);
    // A changing time bends the pitch: up when it gets shorter, down when it gets longer (stage 1 through Lag, Size by itself)
    for (int which = 0; which < 2; ++which)
    {
        auto p = plain (which == 0 ? 0 : 4); p.lag = 0.6f; auto set = [&] (double x) { if (which == 0) p.first = setFirst (0.4 * x); else p.size = setSize (0.15 * x); };
        set (1.0);
        Engine e; e.setParams (p); e.prepare (48000.0);
        const V in = sine (48000.0, 6.0, 200.0, 0.2f);
        const auto o = run (e, in, in, 64, [&] (long i) { set (i < 96000 ? 1.0 : (i < 192000 ? 0.75 : 1.25)); e.setParams (p); });
        V low = o.l; for (int k = 0; k < 3; ++k) { float z = 0.0f; for (auto& x : low) { z += 0.06f * (x - z); x = z; } }
        auto crossings = [&] (std::size_t a, std::size_t b) { int n = 0; for (std::size_t i = a + 1; i < b; ++i) if (low[i - 1] < 0.0f && low[i] >= 0.0f) ++n; return (double) n / ((double) (b - a) / 48000.0); };
        const double still = crossings (62400, 96000), shorter = crossings (96000, 105600), longer = crossings (192000, 211200);
        CHECK (std::fabs (still - 200.0) < 3.0 && shorter > 210.0 && longer < 192.0, "%s: pitch while the time stands still, shortens, lengthens: %.0f, %.0f, %.0f Hz", which == 0 ? "stage 1" : "Size", still, shorter, longer);
    }
    // The chips: as loud as what goes in, clean when short, and grainier the bigger the room (the maker's own remark)
    double grain[4]; int n = 0;
    for (double t : { 0.026, 0.084, 0.3, 0.568 })
    {
        auto p = plain (8); p.first = setFirst (std::max (0.03, t)); p.size = setSize (t);
        double noiseToo = 0.0, toneOnly = 0.0;                                                             // over seven tones: the grain of one alone is a matter of luck
        for (double f : { 170.0, 260.0, 390.0, 500.0, 730.0, 1100.0, 1700.0 })
        {
            const V in = sine (48000.0, 9.0 * t + 1.7, f, 0.2f);
            const auto o = once (p, 48000.0, in);
            const auto from = (std::size_t) ((9.0 * t + 0.5) * 48000.0);
            const double tone = amplitudeAt (o.l, from, o.l.size(), f, 48000.0), whole = rms (o.l, from);
            noiseToo += whole * whole; toneOnly += 0.5 * tone * tone;
        }
        grain[n++] = 10.0 * std::log10 (std::max (1.0e-9, noiseToo / toneOnly - 1.0));
    }
    CHECK (grain[0] < -28.0 && grain[1] < -28.0 && grain[2] > grain[1] && grain[3] > grain[2] + 3.0 && grain[3] < -10.0, "the ninth stage at 26, 84, 300, 568 ms a stage: grain %.1f, %.1f, %.1f, %.1f dB", grain[0], grain[1], grain[2], grain[3]);
    std::printf ("chip: grain after nine stages at 26, 84, 300, 568 ms each: %.1f, %.1f, %.1f, %.1f dB below the sound\n", grain[0], grain[1], grain[2], grain[3]);
}

// ------------------------------------------------------------------------------------------ 3. feedback, the reverse illusion, the room

// What the feedback's two low cuts and Damp do to a tone, once round (Damp all the way up).
static double loopGain (double hz)
{
    const double a = hz / Engine::kLowCutHz, b = hz / 16000.0;
    return a * a / (1.0 + a * a) / std::sqrt (1.0 + b * b);
}

static void testFeedback()
{
    // Every source: what comes back comes after the whole way round, as loud as Feedback says, upright from even stages and
    // upside down from odd ones; and nothing comes back from anywhere else.
    const double sr = 48000.0, hz = 1000.0, first = 0.13, size = 0.061;
    double worst = 0.0, late = 0.0; bool upright = true; int stray = 0;
    for (int from = 0; from < kNumStages; ++from)
        for (float amount : { 0.5f, 1.0f })
        {
            auto p = plain (0); p.first = setFirst (first); p.size = setSize (size); p.from = from; p.feedback = amount;
            const double round = first + size * from;
            const V in = tap (sr, first + round + 0.11, 7);
            Engine e; e.setParams (p); e.prepare (sr);
            const auto o = run (e, in, in);
            auto piece = [&] (double when) { V v ((std::size_t) (0.05 * sr)); const auto a = (std::size_t) (when * sr) + (std::size_t) e.latencySamples(); for (std::size_t i = 0; i < v.size() && a + i < o.l.size(); ++i) v[i] = o.l[a + i]; return v; };
            const V one = piece (first), two = piece (first + round);
            // compared in a narrow band, where the loop's filters turn nothing round
            double re1 = 0, im1 = 0, re2 = 0, im2 = 0;
            for (std::size_t i = 0; i < one.size(); ++i) { const double w = 2.0 * kPi * hz * (double) i / sr; re1 += one[i] * std::cos (w); im1 += one[i] * std::sin (w); re2 += two[i] * std::cos (w); im2 += two[i] * std::sin (w); }
            const double m1 = std::sqrt (re1 * re1 + im1 * im1), m2 = std::sqrt (re2 * re2 + im2 * im2), same = (re1 * re2 + im1 * im2) / (m1 * m2);
            worst = std::max (worst, std::fabs (dB (m2 / m1 / (amount * loopGain (hz)))));
            upright = upright && ((from + 1) % 2 == 0 ? same > 0.5 : same < -0.5);
            if (from > 0) { const V gap = piece (first + 0.5 * round); (void) gap; for (int j = 0; j < from; ++j) { const double t = first + first + size * j; if (std::fabs (t - first - round) > 0.05 && dB (rms (piece (t)) / rms (one)) > -30.0) ++stray; } }
            int s = 0; late = std::max (late, std::fabs (measureDelay (in, V (o.l.begin() + (long) (first * sr), o.l.end()), sr, round, e.latencySamples(), s) - round));
        }
    CHECK (worst < 1.5, "Feedback carries as much as its knob says from every stage (worst %.2f dB off)", worst);
    CHECK (upright, "even stages come back upright, odd stages upside down");
    CHECK (stray == 0 && late < 0.0008, "only the chosen stage comes back, after exactly the way round (%d strays, %.2f ms off)", stray, late * 1000.0);
    // All: every stage comes back, each a ninth
    {
        auto p = plain (0); p.first = setFirst (0.13); p.size = setSize (0.061); p.from = kFromAll; p.feedback = 1.0f;
        const V in = tap (sr, 1.0, 7); Engine e; e.setParams (p); e.prepare (sr); const auto o = run (e, in, in);
        auto loud = [&] (double when) { const auto a = (std::size_t) (when * sr) + (std::size_t) e.latencySamples(); return rms (o.l, a, a + 1600); };
        int there = 0; for (int k = 0; k < 7; ++k) { const double d = dB (loud (0.26 + 0.061 * k) / loud (0.13)); if (d > -24.0 && d < -15.0) ++there; }
        CHECK (there >= 6, "All: the stages come back one after the other, each a ninth (%d of 7)", there);
    }
    std::printf ("feedback: all 9 sources come back at the right time, %.2f dB off at worst, even ones upright, odd ones upside down\n", worst);

    // The reverse illusion: one hit through the module's own mix gets louder echo by echo, then stops. Swell makes more of it.
    double rise[3]; int n = 0;
    for (float swell : { 0.0f, 0.3f, -0.5f })
    {
        auto p = plain (-1); p.first = setFirst (0.058); p.size = setSize (0.047); p.swell = swell;
        const V in = tap (sr, 0.8, 9); Engine e; e.setParams (p); e.prepare (sr); const auto o = run (e, in, in);
        auto echo = [&] (int k) { const auto a = (std::size_t) ((0.058 + 0.047 * k) * sr) + (std::size_t) e.latencySamples(); return rms (o.l, a, a + 2200); };
        rise[n++] = dB ((echo (7) + echo (8)) / (echo (0) + echo (1)));
        if (n == 1) CHECK (dB (echo (10) / echo (8)) < -24.0, "after the ninth echo it stops (%.0f dB)", dB (echo (10) / echo (8)));
    }
    CHECK (rise[0] > 1.5 && rise[1] > rise[0] + 4.0 && rise[2] < rise[0] - 7.0, "the echoes swell by %.1f dB as on the module, %.1f dB with Swell +30%%, %.1f dB with Swell -50%%", rise[0], rise[1], rise[2]);
    std::printf ("reverse illusion: first to last echo %+.1f dB as on the module, %+.1f dB with Swell +30%%\n", rise[0], rise[1]);
}

static void testRoom()
{
    const double sr = 48000.0;
    // The four tones never hand on more than they are given
    double most = 0.0;
    for (float share : { 0.05f, 0.2f, 0.45f })
        for (double f = 0.2; f < 60.0; f *= 1.003) { double a, b; RoomTones::answer (f, a, b); const double t = share / RoomTones::largest(); most = std::max (most, std::hypot (1.0 - share + t * a, t * b)); }
    CHECK (most <= 1.0, "the room never makes any tone louder (%.5f)", most);
    // Every stage is one more pass: the tones stay, the rest goes
    double apart[2]; int n = 0;
    for (int k : { 0, 8 })
    {
        auto p = plain (k); p.first = setFirst (0.05); p.size = setSize (0.03); p.resonance = 1.0f; p.tune = tuneKnobFor (140.0f);
        const double on = amplitudeAt (once (p, sr, sine (sr, 2.0, 140.0, 0.1f)).l, 48000, 96000, 140.0, sr), between = amplitudeAt (once (p, sr, sine (sr, 2.0, 1500.0, 0.1f)).l, 48000, 96000, 1500.0, sr);
        apart[n++] = dB (on / between);
    }
    CHECK (apart[0] > 3.0 && apart[0] < 8.0 && apart[1] > 6.0 * apart[0], "a room tone stands %.1f dB above the rest after one stage, %.1f dB after nine", apart[0], apart[1]);
    std::printf ("room: its tones stand %.1f dB above the rest after one stage, %.1f dB after nine\n", apart[0], apart[1]);
    // Not in use: exactly as if it were not there, wherever Tune points
    {
        Params p, q; q.tune = 0.9f; const V in = noise (sr, 2.0, 0.3f, 3);
        CHECK (once (p, sr, in).l == once (q, sr, in).l, "Resonance at 0 changes nothing");
    }
    // It stays about as loud on a mix of everything
    {
        const V in = material (0, sr, 8.0); auto p = plain (-1); const double without = rms (once (p, sr, in).l, 96000); p.resonance = 0.6f; const double with = rms (once (p, sr, in).l, 96000);
        CHECK (std::fabs (dB (with / without)) < 5.0, "pink noise with Resonance at 60%%: %.1f dB", dB (with / without));
    }
}

static void testMix()
{
    const double sr = 48000.0;
    // Mix 0: the dry sound, untouched and lined up, at every rate. In, Pan, Level, Width.
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        Params p; p.mix = 0.0f;
        Engine e; e.setParams (p); e.prepare (rate);
        const V l = sine (rate, 0.3, 440.0, 0.5f), r = sine (rate, 0.3, 300.0, 0.4f);
        const auto o = run (e, l, r);
        const auto late = (std::size_t) e.latencySamples();
        double off = 0.0;
        for (std::size_t i = 4000; i < l.size(); ++i) off = std::max (off, (double) std::max (std::fabs (o.l[i] - l[i - late]), std::fabs (o.r[i] - r[i - late])));
        CHECK (off < 0.0005, "Mix 0 is the dry sound at %.0f Hz, %d samples late (off by %.6f)", rate, (int) late, off);
    }
    auto p = plain (0); const V a = sine (sr, 1.0, 600.0, 0.1f), z (a.size(), 0.0f);
    const double mid = rms (once (p, sr, a).l, 24000);
    p.stage[0].pan = -1.0f; auto o = once (p, sr, a);
    CHECK (rms (o.r, 24000) < 1.0e-4 && rms (o.l, 24000) > 1.3 * mid, "Pan left is left only");
    p.width = 0.0f; o = once (p, sr, a); CHECK (std::fabs (dB (rms (o.l, 24000) / mid)) < 0.1 && std::fabs (dB (rms (o.r, 24000) / mid)) < 0.1, "Width 0 puts everything in the middle");
    p = plain (0); p.stage[0].level = levelKnobFor (-6.0f); CHECK (std::fabs (dB (rms (once (p, sr, a).l, 24000) / mid) + 6.0) < 0.1, "Level -6 dB");
    p = plain (0); p.in = levelKnobFor (-6.0f); CHECK (std::fabs (dB (rms (once (p, sr, a).l, 24000) / mid) + 6.0) < 0.3, "In -6 dB");
    p = plain (0); Engine e; e.setParams (p); e.prepare (sr); const double left = rms (run (e, a, z).l, 24000); Engine f; f.setParams (p); f.prepare (sr); const double right = rms (run (f, z, a).l, 24000);
    CHECK (std::fabs (dB (left / mid) + 6.0) < 0.2 && std::fabs (dB (right / mid) + 6.0) < 0.2, "both sides of the track go in");
}

// ------------------------------------------------------------------------------------------ 4. tails, keep going, loudness

static Params anything (std::mt19937& g, bool keep)
{
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    Params p; p.mix = 1.0f; p.keepGoing = keep; p.in = 0.5f + 0.5f * u (g); p.first = u (g); p.size = u (g); p.uneven = u (g); p.feedback = u (g) > 0.4f ? kFeedbackMax : kFeedbackMax * u (g);
    p.from = std::min (kNumSources - 1, (int) (u (g) * kNumSources)); p.damp = u (g); p.breakdown = u (g); p.source = std::min (kNumMoveSources - 1, (int) (u (g) * kNumMoveSources)); p.move = 4.0f * u (g) - 2.0f;
    p.lag = u (g); p.lfoRate = u (g); p.lfoShape = std::min (kNumShapes - 1, (int) (u (g) * kNumShapes)); p.swell = 2.0f * u (g) - 1.0f; p.width = u (g);
    p.resonance = u (g) > 0.5f ? u (g) : 0.0f; p.tune = u (g);
    for (auto& x : p.stage) x.pan = 2.0f * u (g) - 1.0f;
    return p;
}

static void testTails()
{
    const double sr = 48000.0;
    // Keep going off: every source, Feedback turned up from little to full. The tail gets longer, and always ends.
    const V hit = [&] { V v = material (1, sr, 48.0); std::fill (v.begin() + 48000 * 2, v.end(), 0.0f); return v; }();
    int silent = 0, tried = 0, longer = 0; double shown[4] = {};
    for (int from = 0; from < kNumSources; ++from)
    {
        double lasts[4]; int n = 0;
        const bool whole = from == 1 || from == 5 || from == kFromAll;                                      // (the others: only two of the four)
        for (float v : { 0.2f, 0.7f, 1.0f, 1.5f })
        {
            if (! whole && n % 2 == 0) { lasts[n] = n == 0 ? 1.0 : lasts[1]; ++n; continue; }
            Params p; p.mix = 1.0f; p.from = from; p.feedback = v;
            const auto o = once (p, sr, hit);
            lasts[n] = 0.0;
            for (std::size_t i = 48000 * 2; i + 4800 <= o.l.size(); i += 4800) if (dB (rms (o.l, i, i + 4800)) > -55.0) lasts[n] = (double) (i + 4800) / sr - 2.0;
            ++tried; if (rms (o.l, 48000 * 46) == 0.0 && rms (o.r, 48000 * 46) == 0.0) ++silent; else std::printf ("  from %d at %.0f%%: %.0f dB left\n", from + 1, v * 100.0f, dB (rms (o.l, 48000 * 46)));
            if (from == 5) shown[n] = lasts[n];
            ++n;
        }
        if (lasts[1] >= lasts[0] && lasts[2] >= lasts[1] && lasts[3] >= lasts[2] - 1.0 && lasts[0] > 0.6 && lasts[0] < 5.0) ++longer; else std::printf ("  from %d: tails %.1f, %.1f, %.1f, %.1f s\n", from + 1, lasts[0], lasts[1], lasts[2], lasts[3]);
    }
    CHECK (silent == tried, "Keep going off: from every source, at every Feedback, completely silent 44 s after the track stops (%d of %d)", silent, tried);
    CHECK (longer == kNumSources, "and more Feedback means a longer tail (%d of %d sources)", longer, kNumSources);
    std::printf ("tails, Keep going off, from stage 6 at 20, 70, 100, 150%%: %.1f, %.1f, %.1f, %.1f s; every source ends in complete silence\n", shown[0], shown[1], shown[2], shown[3]);
    // Any settings at all
    {
        std::mt19937 g (99); int alive = 0; double loudest = 0.0; const int N = 16;
        for (int n = 0; n < N; ++n)
        {
            const auto p = anything (g, false);
            Engine e; e.setParams (p); e.prepare (sr);
            const V in = noise (sr, 2.0, 0.8f, (unsigned) n), z (48000, 0.0f);
            loudest = std::max (loudest, peakOf (run (e, in, in)));
            Out o; for (int s = 0; s < (int) Engine::tailSeconds(); ++s) { o = run (e, z, z); loudest = std::max (loudest, peakOf (o)); }
            if (rms (o.l) + rms (o.r) > 0.0 || ! e.isAsleep()) ++alive;
        }
        CHECK (alive == 0 && loudest < 1.0, "%d random settings, Keep going off: %d still sound %.0f s after the track stops (highest peak %.3f)", N, alive, Engine::tailSeconds(), loudest);
        std::printf ("tails: %d random settings, Keep going off, all completely silent within %.0f s\n", N, Engine::tailSeconds());
    }
    // Keep going: starts by itself from silence from every source, stays at a safe loudness, and dies away when switched off.
    {
        double least = 0.0, most = -200.0, slowest = 0.0; int started = 0, ended = 0, n = 0;
        struct Way { int from; float fb, b, res; double first, size; };
        std::vector<Way> ways;
        for (int from = 0; from < kNumSources; ++from) ways.push_back ({ from, 1.1f, 0.12f, 0.0f, 0.2, 0.084 });
        ways.push_back ({ 5, 0.6f, 0.12f, 0.0f, 0.24, 0.084 }); ways.push_back ({ 5, 1.5f, 1.0f, 0.0f, 0.24, 0.084 }); ways.push_back ({ 5, 1.2f, 0.4f, 0.0f, 0.4, 0.4 });
        ways.push_back ({ 8, 1.2f, 0.1f, 1.0f, 0.2, 0.084 }); ways.push_back ({ 2, 1.0f, 0.0f, 0.5f, 0.1, 0.03 }); ways.push_back ({ 9, 1.5f, 0.0f, 0.0f, 0.1, 0.02 });
        for (const auto& w : ways)
        {
            auto p = plain (-1); p.keepGoing = true; p.from = w.from; p.feedback = w.fb; p.breakdown = w.b; p.resonance = w.res; p.first = setFirst (w.first); p.size = setSize (w.size); p.damp = 0.6f;
            Engine e; e.setParams (p); e.prepare (sr);
            const V z (48000, 0.0f);
            double when = 99.0; Out o;
            for (int s = 0; s < 40; ++s) { o = run (e, z, z); const double l = dB (rms (o.l)); most = std::max (most, l); if (l > -40.0 && when > 90.0) when = s + 1.0; }
            const double l = dB (rms (o.l));
            if (when < 35.0) { ++started; slowest = std::max (slowest, when); } else std::printf ("  from %d at %.0f%%, size %.0f: %.0f dB after 40 s\n", w.from + 1, w.fb * 100, w.size * 1000, l);
            least = std::min (least, l); ++n;
            p.keepGoing = false; e.setParams (p);
            for (int k = 0; k < (int) Engine::tailSeconds(); ++k) o = run (e, z, z);
            if (rms (o.l) == 0.0) ++ended;
        }
        CHECK (started == n && most < -12.0, "Keep going on, nothing in: starts by itself in %d of %d settings (within %.0f s), %.1f to %.1f dB RMS", started, n, slowest, least, most);
        CHECK (ended == n, "Keep going switched off: completely silent within %.0f s in %d of %d", Engine::tailSeconds(), ended, n);
        std::printf ("keep going: from silence it is there within %.0f s, %.1f to %.1f dB RMS, never louder; silent again after switching off\n", slowest, least, most);
    }
    // First load, nothing in: nothing out, and the chips rest.
    {
        Engine e; e.prepare (sr); const V z (48000 * 4, 0.0f); const auto o = run (e, z, z);
        CHECK (rms (o.l) == 0.0 && rms (o.r) == 0.0 && e.isAsleep(), "first load with silence in is completely silent, and the chips rest (%.0f dB)", dB (rms (o.l)));
    }
    // Two minutes of loud noise with everything at full: always below full scale, never stuck, never broken numbers.
    for (bool keep : { false, true })
    {
        Params p; p.mix = 0.7f; p.in = p.out = 1.0f; p.breakdown = 1.0f; p.keepGoing = keep; p.feedback = kFeedbackMax; p.damp = 1.0f; p.move = kMoveMax; p.lfoRate = 0.8f; p.resonance = keep ? 1.0f : 0.0f;
        for (auto& x : p.stage) x.level = 1.0f;
        Engine e; e.setParams (p); e.prepare (sr);
        double mx = 0.0; std::mt19937 g (5); std::uniform_real_distribution<float> u (-1.0f, 1.0f);
        for (int s = 0; s < 120; ++s) { V in (48000); for (auto& x : in) x = u (g); mx = std::max (mx, peakOf (run (e, in, in))); }
        CHECK (mx < 1.0, "two minutes of full-scale noise, everything at full, Keep going %s: peak %.3f of full scale", keep ? "on" : "off", mx);
        std::printf ("safety: 2 min of full-scale noise, all at full, Keep going %s: peak %.3f\n", keep ? "on" : "off", mx);
    }
    // One bad number from a plugin earlier in the chain must not stay in the loop.
    {
        Params p; p.keepGoing = true; Engine e; e.setParams (p); e.prepare (sr);
        V in = noise (sr, 1.0, 0.3f, 4); in[1000] = std::nanf (""); in[2000] = INFINITY; in[3000] = 1.0e30f;
        CHECK (peakOf (run (e, in, in)) < 1.0, "bad numbers in the input do no harm");
    }
}

// ------------------------------------------------------------------------------------------ 5. breakdowns, repeatability

static void testBreakdown()
{
    const double sr = 48000.0;
    double wrong[5]; std::uint64_t events[5]; double longest = 0.0; int k = 0; bool seen[5] = {};
    V clean;
    for (float b : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        auto p = plain (0); p.first = setFirst (0.6); p.breakdown = b;
        const V in = sine (sr, 60.0, 500.0, 0.2f);
        Engine e; e.setParams (p); e.prepare (sr);
        const auto o = run (e, in, in, 512, [&] (long) { seen[e.eventNow (0)] = true; });
        if (k == 0) clean = o.l;
        events[k] = e.troubles (0);
        int odd = 0, every = 0; double quietFor = 0.0;
        for (std::size_t i = 48000; i + 960 < o.l.size(); i += 960)
        {
            const double a = amplitudeAt (o.l, i, i + 960, 500.0, sr), whole = rms (o.l, i, i + 960) * 1.41421356, ref = amplitudeAt (clean, i, i + 960, 500.0, sr);
            ++every; if (std::fabs (dB (a / ref)) > 1.5 || whole > 1.25 * a) ++odd;
            if (whole < 0.1 * ref) { quietFor += 0.02; longest = std::max (longest, quietFor); } else quietFor = 0.0;
        }
        wrong[k++] = 100.0 * odd / every;
    }
    CHECK (events[0] == 0 && wrong[0] < 2.0, "Breakdown 0: nothing goes wrong (%.1f%%)", wrong[0]);
    CHECK (wrong[1] > wrong[0] + 1.0 && wrong[2] > wrong[1] && wrong[3] > wrong[2] && wrong[4] > wrong[3] && wrong[4] > 28.0,
           "Breakdown 0, 25, 50, 75, 100%%: %.0f, %.0f, %.0f, %.0f, %.0f%% of the time disturbed", wrong[0], wrong[1], wrong[2], wrong[3], wrong[4]);
    CHECK (longest < 1.6, "it always recovers: the longest silence at any Breakdown is %.2f s", longest);
    CHECK (seen[Chip::Slip] && seen[Chip::Stall] && seen[Chip::Zipper] && seen[Chip::Stutter], "slips, stalls, zippers and stutters all happen");
    // the other eight break down too, less often than stage 1, and more in a bigger room
    std::uint64_t at[2]; int j = 0;
    for (double t : { 0.05, 0.6 }) { auto p = plain (0); p.first = setFirst (0.6); p.size = setSize (t); p.breakdown = 1.0f; Engine e; e.setParams (p); e.prepare (sr); const V in = sine (sr, 40.0, 300.0, 0.2f); run (e, in, in); at[j] = 0; for (int s = 1; s < kNumStages; ++s) at[j] += e.troubles (s); ++j; }
    CHECK (at[1] > at[0] && at[0] > 0, "stages 2 to 9: %d breakdowns in 40 s in a small room, %d in a big one", (int) at[0], (int) at[1]);
    std::printf ("breakdown 0, 25, 50, 75, 100%%: %.0f, %.0f, %.0f, %.0f, %.0f%% of the time disturbed; %d, %d, %d, %d breakdowns a minute; longest silence %.2f s\n",
                 wrong[0], wrong[1], wrong[2], wrong[3], wrong[4], (int) events[1], (int) events[2], (int) events[3], (int) events[4], longest);
}

static void testRepeatable()
{
    // The same settings on the same audio give the same result: with everything random going on, bounced twice.
    const double sr = 48000.0;
    const V in = material (1, sr, 6.0), z (48000 * 12, 0.0f);
    std::mt19937 g (12);
    int same = 0, tries = 0;
    for (int n = 0; n < 6; ++n)
    {
        auto p = anything (g, n % 2 == 1); p.breakdown = 1.0f; p.lfoSync = n > 2; p.source = MoveLfo;
        Engine a, b; Out x, y;
        for (Engine* e : { &a, &b })
        {
            e->setParams (p); e->prepare (sr);
            if (e == &b) { run (*e, z, z); run (*e, in, in); }                                              // (this one was in use before)
            e->reset();                                                                                     // what a host does before a bounce
            e->setTransport (110.0, true, 0.0);
            (e == &a ? x : y) = run (*e, in, in);
        }
        ++tries; if (x.l == y.l && x.r == y.r) ++same;
    }
    CHECK (same == tries, "bounced twice, sample for sample the same (%d of %d)", same, tries);
    // And without a reset: Stop, wait until the tail is gone, Play again from the same place.
    same = 0;
    for (int n = 0; n < 4; ++n)
    {
        auto p = anything (g, false); p.breakdown = 1.0f; p.source = MoveLfo; p.size = std::min (p.size, 0.6f);
        Engine e; e.setParams (p); e.prepare (sr);
        Out x[2];
        for (auto& o : x) { e.setTransport (110.0, false, 0.0); for (int k = 0; k < 5; ++k) run (e, z, z); e.setTransport (110.0, true, 0.0); o = run (e, in, in); }
        double off = 0.0; for (std::size_t i = 0; i < in.size(); ++i) off = std::max (off, (double) std::fabs (x[0].l[i] - x[1].l[i]));
        if (off < 1.0e-4) ++same; else std::printf ("  pass %d differs by %.5f\n", n, off);
    }
    CHECK (same == 4, "played twice from the same place, the same again (%d of 4)", same);
    if (same == 4) std::printf ("repeatable: bounces identical sample for sample; Stop and Play again the same too\n");
}

// ------------------------------------------------------------------------------------------ 6. movement

static void testMovement()
{
    const double sr = 48000.0;
    for (int s = 0; s < kNumShapes; ++s)
    {
        double lo = 9.0, hi = -9.0;
        for (int i = 0; i < 40000; ++i) { const double v = Engine::lfoValue (s, i * 0.005); lo = std::min (lo, v); hi = std::max (hi, v); }
        CHECK (lo >= -1.0 && hi <= 1.0 && lo < -0.9 && hi > 0.9, "LFO shape %d covers -1 to 1 (%.2f to %.2f)", s, lo, hi);
    }
    {
        // stage 1's time follows the LFO; the others stand still
        Params p = plain(); p.source = MoveLfo; p.move = 1.0f; p.first = setFirst (0.3); p.lfoRate = lfoKnobFor (1.0f); p.lfoShape = ShapeSine;
        Engine e; e.setParams (p); e.prepare (sr);
        V z (64, 0.0f), a (64), b (64); double lo = 99.0, hi = -99.0, other = 0.0;
        for (int i = 0; i < 1500; ++i) { e.process (z.data(), z.data(), a.data(), b.data(), 64); const double f = std::log2 (e.delayNow (0)); lo = std::min (lo, f); hi = std::max (hi, f); other = std::max (other, std::fabs (e.delayNow (4) - 0.1)); }
        CHECK (std::fabs ((hi - lo) - 2.0) < 0.2 && other < 0.0001, "Move +1 octave swings stage 1 by 1 octave each way (%.2f in all), the others stand still", hi - lo);
    }
    {
        // a synced LFO follows the song: the same bar always gives the same value, also from a different start
        auto valueAt = [&] (double startPpq, double wantPpq)
        {
            Params p = plain(); p.lfoShape = ShapeRandomSmooth; p.lfoSync = true; p.lfoRate = divisionKnob (3);
            Engine e; e.setParams (p); e.prepare (sr);
            V z (256, 0.0f), a (256), b (256); double ppq = startPpq;
            while (ppq < wantPpq) { e.setTransport (120.0, true, ppq); e.process (z.data(), z.data(), a.data(), b.data(), 256); ppq += 256.0 / sr * 2.0; }
            return (double) e.lfoNow();
        };
        const double a = valueAt (0.0, 33.0), b = valueAt (28.0, 33.0);
        CHECK (std::fabs (a - b) < 0.03, "a synced random LFO gives the same at the same place in the song (%.3f, %.3f)", a, b);
    }
    {
        // Follower: to the plus side a loud track makes stage 1 longer, as positive CV on the module; to the minus side shorter.
        // Lag: shorter quickly, longer slowly.
        double went[2]; int n = 0, up = 0, down = 0;
        for (float m : { 1.5f, -1.5f })
        {
            Params p = plain(); p.source = MoveFollow; p.move = m; p.first = setFirst (0.6); p.followSpeed = 0.0f; p.lag = 0.5f;
            Engine e; e.setParams (p); e.prepare (sr);
            V in (96000, 0.0f); for (int i = 24000; i < 60000; ++i) in[(std::size_t) i] = 0.9f * (float) std::sin (2.0 * kPi * 300.0 * i / sr);
            std::vector<double> f; V a (48), b (48);
            for (std::size_t i = 0; i + 48 <= in.size(); i += 48) { e.process (in.data() + i, in.data() + i, a.data(), b.data(), 48); f.push_back (-std::log2 (e.delayNow (0))); }
            const double low = f[480], high = f[1240]; went[n++] = high - low;
            if (m < 0.0f)
            {
                for (int i = 500; i < 1250 && f[(std::size_t) i] < low + 0.63 * (high - low); ++i) ++up;
                for (int i = 1250; i < 1999 && f[(std::size_t) i] > high - 0.63 * (high - low); ++i) ++down;
            }
        }
        CHECK (went[0] < -1.0 && went[1] > 1.0, "Follower: a loud track makes stage 1 %.1f octaves longer (plus), %.1f shorter (minus)", -went[0], went[1]);
        CHECK (up < 60 && down > 90 && down < 170, "Lag at 12:00: shorter in %d ms, longer in %d ms", up, down);
        std::printf ("lag at 12:00: %d ms shorter, %d ms longer\n", up, down);
    }
}

// ------------------------------------------------------------------------------------------ 7. smoothness, automation, rates

static void testSmooth()
{
    const double sr = 48000.0;
    // Every switch and knob thrown while a low tone plays: nothing sharper than the chips' own grain.
    auto base = [] { auto p = plain (-1); p.mix = 0.5f; p.lag = 0.3f; p.first = setFirst (0.12); p.size = setSize (0.05); p.feedback = 0.4f; p.damp = 0.6f; p.out = levelKnobFor (-3.0f); return p; };
    const V in = sine (sr, 6.0, 110.0, 0.15f);
    struct Move { const char* name; std::function<void (Params&, bool)> fn; };
    const std::vector<Move> moves = {
        { "nothing", [] (Params&, bool) {} },
        { "In", [] (Params& p, bool b) { p.in = b ? 0.0f : 0.72f; } },
        { "Stage 1", [] (Params& p, bool b) { p.first = setFirst (b ? 0.12 : 0.15); } },
        { "Size", [] (Params& p, bool b) { p.size = setSize (b ? 0.05 : 0.06); } },
        { "Uneven", [] (Params& p, bool b) { p.uneven = b ? 0.3f : 0.0f; } },
        { "Feedback", [] (Params& p, bool b) { p.feedback = b ? 0.9f : 0.0f; } },
        { "Feedback from", [] (Params& p, bool b) { p.from = b ? 4 : 5; } },
        { "Feedback from All", [] (Params& p, bool b) { p.from = b ? 9 : 2; } },
        { "Damp", [] (Params& p, bool b) { p.damp = b ? 0.0f : 1.0f; } },
        { "Keep going", [] (Params& p, bool b) { p.keepGoing = b; } },
        { "Moved by", [] (Params& p, bool b) { p.move = 0.2f; p.source = b ? MoveLfo : MoveOff; } },
        { "Swell", [] (Params& p, bool b) { p.swell = b ? 1.0f : -1.0f; } },
        { "Width", [] (Params& p, bool b) { p.stage[8].pan = 1.0f; p.width = b ? 1.0f : 0.0f; } },
        { "Mix", [] (Params& p, bool b) { p.mix = b ? 0.0f : 1.0f; } },
        { "Out", [] (Params& p, bool b) { p.out = b ? 0.2f : 0.6f; } },
        { "Heard", [] (Params& p, bool b) { p.stage[7].heard = b; } },
        { "Level", [] (Params& p, bool b) { p.stage[7].level = b ? 0.0f : 0.72f; } },
        { "Pan", [] (Params& p, bool b) { p.stage[7].pan = b ? -1.0f : 1.0f; } },
        { "Resonance", [] (Params& p, bool b) { p.resonance = b ? 0.5f : 0.0f; } },
        { "Tune", [] (Params& p, bool b) { p.resonance = 0.3f; p.tune = tuneKnobFor (b ? 100.0f : 300.0f); } },
    };
    double grain = 0.0;
    for (const auto& m : moves)
    {
        auto p = base();
        Engine e; e.setParams (p); e.prepare (sr);
        const auto o = run (e, in, in, 256, [&] (long i) { m.fn (p, (i / 12032) % 2 != 0); e.setParams (p); });
        const double c = highest (o.l, sr, 6000.0, 24000);
        if (grain == 0.0) { grain = c; CHECK (grain < 0.01, "the chips' own grain (%.5f)", grain); std::printf ("clicks: the chips' own grain peaks at %.5f", grain); continue; }
        CHECK (c < 2.0 * grain + 0.0015, "%s thrown back and forth: no clicks (%.5f, the grain alone %.5f)", m.name, c, grain);
        std::printf ("%s %s %.5f", &m == &moves[1] ? "; thrown:" : ",", m.name, c);
    }
    std::printf ("\n");
    // The same sound whatever the block size
    {
        Params p; p.resonance = 0.3f; const V n = noise (sr, 3.0, 0.3f, 9);
        const auto a = once (p, sr, n, 512), b = once (p, sr, n, 37), c = once (p, sr, n, 1);
        double off = 0.0;
        for (std::size_t i = 0; i < n.size(); ++i) off = std::max (off, (double) std::max (std::fabs (a.l[i] - b.l[i]), std::fabs (a.r[i] - c.r[i])));
        CHECK (off < 1.0e-6, "the same sound at block sizes 512, 37 and 1 (off by %.7f)", off);
    }
    // Everything automated at random, every rate
    for (double rate : { 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        std::mt19937 g ((unsigned) rate); std::uniform_real_distribution<float> u (0.0f, 1.0f);
        Params p; Engine e; e.setParams (p); e.prepare (rate);
        const auto o = run (e, noise (rate, 12.0, 0.9f, 4), noise (rate, 12.0, 0.9f, 5), 200, [&] (long)
        {
            auto pick = [&] (int n) { return std::min (n - 1, (int) (u (g) * (float) n)); };
            auto& x = p.stage[pick (kNumStages)];
            switch (pick (27))
            {
                case 0: p.in = u (g); break;              case 1: p.first = u (g); break;           case 2: p.firstSync = u (g) > 0.5f; break;
                case 3: p.size = u (g); break;            case 4: p.sizeSync = u (g) > 0.5f; break; case 5: p.uneven = u (g); break;
                case 6: p.feedback = kFeedbackMax * u (g); break; case 7: p.from = pick (kNumSources); break; case 8: p.damp = u (g); break;
                case 9: p.keepGoing = u (g) > 0.5f; break; case 10: p.breakdown = u (g); break;     case 11: p.source = pick (kNumMoveSources); break;
                case 12: p.move = 4.0f * u (g) - 2.0f; break; case 13: p.lag = u (g); break;        case 14: p.lfoRate = u (g); break;
                case 15: p.lfoShape = pick (kNumShapes); break; case 16: p.lfoSync = u (g) > 0.5f; break; case 17: p.swell = 2.0f * u (g) - 1.0f; break;
                case 18: p.width = u (g); break;          case 19: p.mix = u (g); break;            case 20: p.out = u (g); break;
                case 21: x.heard = u (g) > 0.3f; break;   case 22: x.level = u (g); break;          case 23: x.pan = 2.0f * u (g) - 1.0f; break;
                case 24: p.resonance = u (g); break;      case 25: p.tune = u (g); break;
                default: p.followGain = u (g); p.followSpeed = u (g); e.setTransport (40.0 + 200.0 * u (g), u (g) > 0.3f, 500.0 * u (g)); break;
            }
            e.setParams (p);
        });
        const double m = peakOf (o);
        CHECK (m < 1.0 && rms (o.l) > 0.001, "random automation of everything at %.0f Hz: alive and below full scale (%.3f)", rate, m);
    }
    // The same loudness and tone at every sample rate, after all nine stages
    {
        double apart = 0.0;
        for (double f : { 300.0, 1000.0, 3000.0 })
        {
            double lo = 99.0, hi = -99.0;
            for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
            {
                auto p = plain (8); p.size = setSize (0.05);
                const auto o = once (p, rate, sine (rate, 1.8, f, 0.1f));
                const double l = dB (amplitudeAt (o.l, (std::size_t) (0.9 * rate), o.l.size(), f, rate) / 0.1 / wantLevel (8)); lo = std::min (lo, l); hi = std::max (hi, l);
            }
            apart = std::max (apart, hi - lo);
            CHECK (hi < 1.0 && lo > (f > 2000.0 ? -5.0 : -1.5), "a %.0f Hz tone comes through all nine at %.2f to %.2f dB", f, lo, hi);
        }
        CHECK (apart < 1.5, "the same tone and loudness at every sample rate (%.2f dB apart)", apart);
    }
    {
        Params p; Engine e; e.setParams (p); e.prepare (sr);
        V a (512, 0.1f), l (512), r (512);
        e.setTransport (0.0, true, -4.0); e.process (a.data(), nullptr, l.data(), r.data(), 512);
        e.setTransport (120.0, true, -1.0e9); e.process (nullptr, nullptr, l.data(), r.data(), 512); e.process (a.data(), a.data(), l.data(), r.data(), 0);
        CHECK (std::isfinite (l[511]) && std::isfinite (r[511]), "odd input from the host is harmless");
    }
}

// ------------------------------------------------------------------------------------------ 8. first load, presets

static void testFirstLoad()
{
    const double sr = 48000.0;
    V in = material (1, sr, 6.0); std::fill (in.begin() + 48000 * 4, in.end(), 0.0f);
    const auto o = once (Params(), sr, in);
    const double dry = rms (in, 48000, 48000 * 4), tail = rms (o.l, (std::size_t) (48000 * 4.1), (std::size_t) (48000 * 4.6));
    double side = 0.0; for (std::size_t i = 48000; i < 48000 * 4; ++i) side += std::fabs (o.l[i] - o.r[i]);
    CHECK (dB (tail / dry) > -14.0, "first load on drums: after they stop, the room is clearly there (%.1f dB against the drums)", dB (tail / dry));
    CHECK (side / (48000.0 * 3) > 0.003, "first load on a mono sound: a stereo result");
    double e = 0.0; { Engine x; x.prepare (sr); const auto lat = (std::size_t) x.latencySamples(); for (std::size_t i = 48000; i < 48000 * 4; ++i) { const double d = o.l[i] - in[i - lat]; e += d * d; } }
    const double change = std::sqrt (e / (48000.0 * 3));
    CHECK (dB (change / dry) > -6.0, "first load: obviously different from the dry sound (%.1f dB)", dB (change / dry));
    std::printf ("first load: the room is %.1f dB against the drums just after they stop\n", dB (tail / dry));
}

static double presetLevel (const Params& p)
{
    double sum = 0.0;
    for (int m = 0; m < 3; ++m)
    {
        const V in = material (m, 48000.0, 16.0);
        const auto o = once (p, 48000.0, in);
        const double a = rms (o.l, 48000 * 4), b = rms (o.r, 48000 * 4);
        sum += dB (std::sqrt (0.5 * (a * a + b * b)) / rms (in, 48000 * 4));
    }
    return sum / 3.0;
}

static void testPresets (bool match)
{
    for (int i = 0; i < presets::kNumPresets; ++i)
    {
        auto p = presets::presetParams (i);
        if (match)
        {
            float out = 0.0f;
            for (int k = 0; k < 5; ++k) { p.out = levelKnobFor (out); out -= (float) presetLevel (p); }
            std::printf ("%-20s %.1f\n", presets::kInfo[i].name, out);
            continue;
        }
        const double l = presetLevel (p);
        if (i > 0) CHECK (std::fabs (l) < 1.0, "%s: level matched (%.2f dB)", presets::kInfo[i].name, l);
        else       CHECK (l > 0.0 && l < 5.0, "Init: %.2f dB", l);
        CHECK (p.keepGoing == (i >= presets::kNumPresets - 2), "%s: Keep going is on only in the last two", presets::kInfo[i].name);
        const auto o = once (p, 48000.0, noise (48000.0, 6.0, 0.9f, 8));
        CHECK (peakOf (o) < 1.0, "%s with loud noise: %.3f", presets::kInfo[i].name, peakOf (o));
        if (p.keepGoing)
        {
            const auto q = once (p, 48000.0, V (48000 * 14, 0.0f));
            CHECK (dB (rms (q.l, 48000 * 6)) > -30.0 && dB (rms (q.l, 48000 * 6)) < -11.0, "%s sounds without a track, at a safe loudness (%.1f dB)", presets::kInfo[i].name, dB (rms (q.l, 48000 * 6)));
        }
    }
}

// ------------------------------------------------------------------------------------------ 9. CPU

static void testCpu()
{
    Params p; p.keepGoing = true; p.breakdown = 1.0f; p.lfoShape = ShapeRandomSmooth; p.lfoRate = 0.8f; p.source = MoveLfo; p.move = 2.0f; p.first = setFirst (0.04); p.size = setSize (0.02);
    p.uneven = 1.0f; p.feedback = kFeedbackMax; p.from = kFromAll; p.resonance = 1.0f;
    auto measure = [&] (double sr)
    {
        Engine e; e.setParams (p); e.prepare (sr);
        const V in = noise (sr, 1.0, 0.5f, 2); V l (512), r (512);
        for (int s = 0; s < 2; ++s) for (std::size_t i = 0; i + 512 <= in.size(); i += 512) e.process (in.data() + i, in.data() + i, l.data(), r.data(), 512);
        double best = 1.0e9;
        for (int t = 0; t < 12; ++t)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (std::size_t i = 0; i + 512 <= in.size(); i += 512) e.process (in.data() + i, in.data() + i, l.data(), r.data(), 512);
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
        }
        return 100.0 * best;
    };
    const double at48 = measure (48000.0), at96 = measure (96000.0), at192 = measure (192000.0);
    std::printf ("CPU: worst case (short stages, all breaking down, everything going round, the room resonance on), %% of one core: 48 kHz %.2f (limit 15), 96 kHz %.2f, 192 kHz %.2f\n", at48, at96, at192);
    CHECK (at48 < 15.0, "CPU limit: under 15%% of one core at 48 kHz (%.2f)", at48);
}

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IOLBF, 0);
    if (argc > 1 && std::string (argv[1]) == "--match") { testPresets (true); return 0; }
    struct Part { const char* name; void (*run)(); };
    const Part parts[] = { { "curves", testCurves }, { "stages", testStages }, { "feedback", testFeedback }, { "room", testRoom }, { "mix", testMix }, { "tails", testTails },
                           { "breakdown", testBreakdown }, { "repeatable", testRepeatable }, { "movement", testMovement }, { "smooth", testSmooth },
                           { "firstload", testFirstLoad }, { "presets", [] { testPresets (false); } }, { "cpu", testCpu } };
    for (const auto& p : parts)
    {
        if (argc > 1 && std::string (argv[1]) != p.name) continue;                    // (a name runs that part alone)
        const auto t0 = std::chrono::steady_clock::now();
        p.run();
        std::printf ("  (%s: %.0f s)\n", p.name, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
    }
    std::printf ("engine tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
