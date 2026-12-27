// Sitting Room engine: the building blocks. Header only, plain C++17.
//
//   softLimit   the limiter in front of the first stage: every feedback path passes it.
//   SlowLight   a value that follows its target like a light sensor: quick one way, slow the other.
//   Chip        the delay chip: 44,000 one-bit cells with an adaptive delta coder in front and behind (what the PT2399's
//               data sheet describes), the module's two tone filters round it, and the ways it breaks down (Breakdown).
//   RoomTones   the optional room resonance: four tones that build up, because the sound passes them after every stage.
//
// The limiter, the light follower, the coder and the breakdowns come from No More Waiting (some of them there from Disperson
// Delayed). New here: the chip's inner loop. It jumps from clock tick to clock tick and hands on the average, not a snapshot,
// so short delays are cleaner than long ones, as on the real chip; and RoomTones.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#if defined (__SSE2__) || defined (_M_X64)
 #include <xmmintrin.h>
#endif

namespace sitr
{
    // While one of these exists, numbers too small to matter count as zero (they would make silence slow to work out).
    class NoTinyNumbers
    {
    public:
       #if defined (__SSE2__) || defined (_M_X64)
        NoTinyNumbers() : was (_mm_getcsr()) { _mm_setcsr (was | 0x8040u); }
        ~NoTinyNumbers() { _mm_setcsr (was); }
    private:
        unsigned was;
       #elif defined (__aarch64__) && (defined (__GNUC__) || defined (__clang__))
        NoTinyNumbers() { asm volatile ("mrs %0, fpcr" : "=r" (was)); const std::uint64_t now = was | (1ull << 24); asm volatile ("msr fpcr, %0" : : "r" (now)); }
        ~NoTinyNumbers() { asm volatile ("msr fpcr, %0" : : "r" (was)); }
    private:
        std::uint64_t was = 0;
       #else
        NoTinyNumbers() {}
        ~NoTinyNumbers() {}
       #endif
        NoTinyNumbers (const NoTinyNumbers&) = delete;
        NoTinyNumbers& operator= (const NoTinyNumbers&) = delete;
    };

    inline constexpr double kPi = 3.14159265358979323846;
    inline float onePole (double seconds, double rate) { return (float) (1.0 - std::exp (-1.0 / (std::max (1.0e-6, seconds) * rate))); }
    inline float lowpass (double hz, double rate) { return onePole (1.0 / (2.0 * kPi * hz), rate); }

    struct Random                          // xorshift: the same numbers on every computer
    {
        std::uint32_t s = 0x9E3779B9u;
        std::uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
        float unit() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }           // 0 .. <1
    };

    // From Mimic-Phon (through Anamnesis): exactly linear below 0.8, bends smoothly towards 1.0 and never goes above it.
    inline float softLimit (float x)
    {
        constexpr float knee = 0.8f, room = 1.0f - knee;
        const float a = std::fabs (x);
        if (! (a > knee)) return x;
        const float y = knee + room * std::tanh ((a - knee) / room);
        return x < 0.0f ? -y : y;
    }

    struct SlowLight
    {
        float v = 0.0f, up = 0.1f, down = 0.1f;
        void setTimes (double secondsUp, double secondsDown, double rate) { up = onePole (secondsUp, rate); down = onePole (secondsDown, rate); }
        float to (float target) { v += (target > v ? up : down) * (target - v); return v; }
    };

    // The adaptive delta coder: each bit says "go up" or "go down"; a run of equal bits makes the steps bigger, a mix makes
    // them smaller. The same circuit rebuilds the sound from the bits. The steps are counted in ticks of the clock, so a
    // slower clock plays the same sound lower and rougher, not louder.
    struct DeltaCoder
    {
        static constexpr float kStepMin = 0.0012f, kStepMax = 0.40f;       // of full scale, for one tick
        float est = 0.0f, steep = 0.0f, step = 0.0f;
        unsigned run = 2;
        void reset() { est = steep = step = 0.0f; run = 2; }
        // "settle": 1 / how many ticks the step size takes to settle.
        void take (bool b, float settle)
        {
            static constexpr float hit[8] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f }, sign[2] = { -1.0f, 1.0f };
            run = ((run << 1) | (unsigned) b) & 7u;                          // (three equal bits in a row, or not)
            steep += settle * (hit[run] - steep);
            step = sign[b] * (kStepMin + kStepMax * steep * steep);
        }
    };

    class Chip
    {
    public:
        enum Event { None = 0, Slip, Stall, Zipper, Stutter };
        static constexpr double kCells = 44000.0;
        static constexpr double kFastest = 384000.0;       // the clock's ceiling (short delays then use fewer cells)
        static constexpr double kToneHz = 15915.5;         // the schematic's filters: 10k and 1 nF before, 1k and 10 nF after
        static constexpr double kBlockHz = 8.0;            // keeps it centred (low, because nine in a row add up)
        static constexpr int kRing = 1 << 18;

        void prepare (double overRate)
        {
            if (bits.empty()) bits.assign (kRing, 0);
            rate = overRate;
            leak = (float) (1.0 / (overRate * 0.020));
            tone = lowpass (kToneHz, overRate);
            block = lowpass (kBlockHz, overRate);
            reset();
        }
        void reset()
        {
            in.reset(); out.reset();
            tick = 0; phase = before = after = centre = 0.0f;
            eventLeft = 0; event = None; loopLen = 0; clockMul = 1.0f; nextFlip = 500; wobble = 0.0f; stress = 0.0f; ticks = 0.1f; delayWas = 0.0;
        }
        void seed (std::uint32_t v) { rnd.s = v; }

        // About 12,000 times a second ("controlRate"): the delay time wanted, and how badly the chip is doing (0 = perfectly).
        void control (double delaySeconds, float breakdown, double controlRate)
        {
            if (std::fabs (controlRate - controlWas) > 0.0) { controlWas = controlRate; quick = onePole (0.0004, controlRate); soon = onePole (0.0015, controlRate); }
            if (std::fabs (delaySeconds - delayWas) > 0.0)
            {
                delayWas = delaySeconds;
                clock = std::min (kCells / delaySeconds, kFastest);
                cells = (int) std::lround (clock * delaySeconds);
                settle = (float) (1.0 / std::max (180.0, 0.004 * clock));                // 4 ms, or 180 ticks of a slow clock
                // The longer the delay, the more the chip is outside what it was made for, and the more goes wrong.
                longness = (float) std::clamp (std::log2 (delaySeconds / 0.2) / std::log2 (15.0), 0.0, 1.0);              // 0.2 s .. 3 s
            }
            stress = breakdown * (0.30f + 0.70f * longness);
            if (event != None && --eventLeft <= 0) { event = None; loopLen = 0; }
            if (event == None && stress > 0.0f)
            {
                const float perSecond = 9.0f * std::pow (stress, 1.6f);
                if (rnd.unit() < perSecond / (float) controlRate) begin (clock, controlRate);
            }
            float target = 1.0f;
            if (event == Slip) target = slipTo;
            else if (event == Stall) target = 0.0f;
            else if (event == Zipper)                                       // the clock falls in audible steps, 55 a second
            {
                const float gone = (float) (1.0 - (double) eventLeft / eventLen), steps = (float) (eventLen / controlRate * 55.0);
                target = std::exp2 (-zipTo * std::floor (gone * steps) / std::max (1.0f, steps));
            }
            clockMul += (event == Zipper ? quick : soon) * (target - clockMul);        // the clock takes a moment
            if (stress > 0.0f) wobble += 0.01f * ((rnd.unit() - 0.5f) - wobble);       // a slightly unsteady clock
            else wobble = 0.0f;
            ticks = (float) (clock / rate * std::max (0.0, (double) clockMul * (1.0 + 1.5 * stress * wobble)));
        }

        // One oversampled sample. Between two ticks everything is a straight line, so it goes from tick to tick exactly.
        float process (float x)
        {
            const float was = before;
            before += tone * (x - before);
            float area;
            if (ticks > 1.0e-6f)
            {
                const bool fine = event != Stutter && stress <= 0.0f && tick > cells + 8;
                const float slope = (before - was) / ticks;
                std::uint8_t* const mem = bits.data();
                float left = ticks, done = 0.0f, p = phase;
                area = 0.0f;
                while (p + left >= 1.0f)
                {
                    const float r = std::max (0.0f, 1.0f - p);
                    area += out.est * r + 0.5f * out.step * r * r;
                    in.est += in.step * r; out.est += out.step * r;
                    left -= r; done += r; p = 0.0f;
                    const bool b = was + slope * done > in.est;
                    in.take (b, settle);
                    mem[(std::size_t) (tick & (kRing - 1))] = (std::uint8_t) b;
                    ++tick;
                    out.take (fine ? mem[(std::size_t) ((tick - 1 - cells) & (kRing - 1))] != 0 : fetch(), settle);
                }
                left = std::max (0.0f, left);
                area += out.est * left + 0.5f * out.step * left * left;
                in.est += in.step * left; out.est += out.step * left;
                phase = p + left;
                area /= ticks;
            }
            else area = out.est;                                            // (a stalled clock holds its last value)
            in.est -= leak * in.est; out.est -= leak * out.est;
            after += tone * (area - after);
            centre += block * (after - centre);
            return after - centre;
        }

        Event now() const { return event; }
        float strain() const { return stress; }
        std::uint64_t troubles() const { return count; }

    private:
        // Something goes wrong: the clock slips down, stalls, falls in steps, or a scrap of memory repeats. Always ends by itself.
        void begin (double clockNow, double controlRate)
        {
            ++count;
            const float r = rnd.unit(), how = rnd.unit();
            if (r < 0.28f)
            {
                event = Slip;
                slipTo = std::exp2 (-1.0f - 3.0f * stress * rnd.unit());
                eventLeft = (int) (controlRate * (0.010 + 0.160 * how));
            }
            else if (r < 0.45f)
            {
                event = Stall;
                eventLeft = (int) (controlRate * (0.015 + (0.05 + 0.45 * stress) * how * how));
            }
            else if (r < 0.68f)
            {
                event = Zipper;
                zipTo = 1.0f + 3.0f * stress * rnd.unit();
                eventLen = eventLeft = std::max (1, (int) (controlRate * (0.08 + 0.45 * how * stress)));
            }
            else
            {
                event = Stutter;
                const double len = 0.004 + 0.070 * how * how;               // 4 .. 74 ms, two to nine times
                const int times = 2 + (int) (rnd.unit() * (2.0f + 6.0f * stress));
                loopLen = std::max (16, (int) (len * clockNow));
                loopFrom = tick - cells;
                loopAt = 0;
                eventLeft = (int) (controlRate * std::min (0.6, len * times));
            }
        }
        bool fetch()
        {
            std::int64_t at = tick - 1 - cells;
            if (event == Stutter && loopLen > 0) { at = loopFrom + loopAt; if (++loopAt >= loopLen) loopAt = 0; }
            if (at < 0 || tick - at >= kRing) return (tick & 1) != 0;       // nothing there yet: the bit pattern of silence
            bool b = bits[(std::size_t) (at & (kRing - 1))] != 0;
            // (only while there is a sound in the memory: forgotten bits of silence would crackle for ever)
            if (stress > 0.0f && out.steep > 0.002f && --nextFlip <= 0)
            {
                b = ! b;                                                    // a cell that forgot
                nextFlip = 1 + (int) (-std::log (1.0f - rnd.unit()) / (0.0002f + 0.030f * stress * stress));
            }
            else if (stress <= 0.0f) nextFlip = 0;
            return b;
        }

        std::vector<std::uint8_t> bits;
        DeltaCoder in, out;
        Random rnd;
        int cells = 44000, eventLeft = 0, eventLen = 1, loopLen = 0, loopAt = 0, nextFlip = 0;
        double rate = 192000.0, clock = kFastest, delayWas = 0.0, controlWas = 0.0;
        float quick = 0.2f, soon = 0.05f, longness = 0.0f;
        std::int64_t tick = 0, loopFrom = 0;
        std::uint64_t count = 0;
        float ticks = 0.1f, phase = 0.0f;                                   // clock ticks in one oversampled sample; how far into a tick
        float leak = 0.0f, settle = 1.0f / 180.0f, tone = 1.0f, block = 0.0f, before = 0.0f, after = 0.0f, centre = 0.0f;
        float clockMul = 1.0f, slipTo = 1.0f, zipTo = 1.0f, stress = 0.0f, wobble = 0.0f;
        Event event = None;
    };

    // The room resonance: four tones (at the uneven distances of a real room's) that every stage's sound passes. A little of
    // everything else is lost each time, so after nine stages, and every trip round, mostly the tones are left. At no
    // frequency does it ever hand on more than it was given: the four together are scaled to 1 at most.
    struct RoomTones
    {
        static constexpr int kTones = 4;
        static constexpr double kRatio[kTones] = { 1.0, 1.627, 2.655, 4.303 }, kQ = 6.0;
        static constexpr float kMost = 0.45f;                               // the share that only the tones keep, at Resonance 100%

        struct Shape { alignas (16) float a1[kTones] = {}, a2[kTones] = {}, a3[kTones] = {}, k = 0.0f, straight = 1.0f, tones = 0.0f; };
        struct Memory { alignas (16) float s1[kTones] = {}, s2[kTones] = {}; void reset() { *this = {}; } };

        // The four band-passes together at frequency "f" (in units of the lowest tone).
        static void answer (double f, double& re, double& im)
        {
            re = im = 0.0;
            for (double r : kRatio)
            {
                const double w = f / r, d = 1.0 - w * w, e = w / kQ, n = d * d + e * e;
                re += e * e / n; im += e * d / n;
            }
        }
        static float largest()                                              // of the four together, worked out once
        {
            static const float v = [] { double m = 1.0; for (double f = 0.5; f < 8.0; f *= 1.0005) { double a, b; answer (f, a, b); m = std::max (m, std::sqrt (a * a + b * b)); } return (float) (m * 1.0005); }();
            return v;
        }
        static Shape shape (float share, double lowest, double rate)
        {
            Shape s;
            s.k = (float) (1.0 / kQ);
            for (int i = 0; i < kTones; ++i)
            {
                const double g = std::tan (kPi * std::min (lowest * kRatio[i], 0.45 * rate) / rate), a1 = 1.0 / (1.0 + g * (g + 1.0 / kQ));
                s.a1[i] = (float) a1; s.a2[i] = (float) (g * a1); s.a3[i] = (float) (g * g * a1);
            }
            s.straight = 1.0f - share; s.tones = share / largest();
            return s;
        }
        static float process (float x, const Shape& c, Memory& m)
        {
            float v[kTones];                                                // (two steps, so the four are worked out side by side)
            for (int i = 0; i < kTones; ++i)
            {
                const float v3 = x - m.s2[i], v1 = c.a1[i] * m.s1[i] + c.a2[i] * v3, v2 = m.s2[i] + c.a2[i] * m.s1[i] + c.a3[i] * v3;
                m.s1[i] = 2.0f * v1 - m.s1[i]; m.s2[i] = 2.0f * v2 - m.s2[i];
                v[i] = v1;
            }
            return c.straight * x + c.tones * c.k * ((v[0] + v[1]) + (v[2] + v[3]));
        }
        // How much quieter pink noise is after "passes" rooms (so the later stages can be brought back up; at most 9 dB).
        static float makeUp (float share, int passes)
        {
            double e = 0.0; int n = 0;
            for (double f = 0.35; f < 40.0; f *= 1.19, ++n)
            {
                double a, b; answer (f, a, b);
                const double t = share / largest(), re = 1.0 - share + t * a, im = t * b;
                e += std::pow (re * re + im * im, (double) passes);
            }
            return (float) std::min (2.8184, std::sqrt ((double) n / std::max (1.0e-12, e)));
        }
    };
} // namespace sitr
