// Sitting Room engine: nine delay chips in a row, one of them fed back to the front. Plain C++17, no plugin code.
// Inspired by the Nonlinearcircuits "I was Sitting in a Room" (not a copy, not affiliated).
//
//   track ─► In ─►(+)─► limiter ─► chip 1 ─► room ─► chip 2 ─► room ─► .. ─► chip 9 ─► room
//                  ▲                        │               │                      │
//                  │                        ├─► Heard, Level, Pan of each stage ───┴─► leveller ─► Mix ─► Out ─► limiter ─► out
//                  └── Damp ◄─ Feedback ◄───┴ the chosen stage (or all nine)
//   track ─────────────────────────────── dry ─────────────────────────────────────────────────────┘
//
// From the module's schematic: the order, what every stage hands on, how loud each is heard, that every stage turns the
// sound upside down (so feedback from an even stage comes back upright and from an odd one inverted), stage 6 as the usual
// source, stage 9 upside down in the mix, and the two 15.9 kHz filters round each chip. Everything else is this plugin's
// own; the README lists it.
//
// Every way round passes the limiter in front of chip 1. Keep going off: at most 1.5 may come back while the track plays,
// less than 1 from 1.5 seconds after it stops, nothing after 34, so every tail ends. Keep going on: the loop holds its own
// level. Everything runs at 4x the project's sample rate (2x at 88.2 / 96 kHz, 1x above).

#pragma once

#include "Params.h"
#include "Parts.h"
#include "Resampling.h"

#include <atomic>

namespace sitr
{
    class Engine
    {
    public:
        static constexpr int kMaxFactor = 4, kMemoryBars = 22;             // the bars of each stage's delay, for the panel
        static constexpr float kTopKeep = 2.4f, kTopOff = 0.97f;           // the most that may come back: Keep going on; off, once the track is silent
        static constexpr double kStillPlaying = 1.5, kCloseFrom = 14.0, kClosed = 34.0;      // seconds of silence in
        static constexpr float kSilence = 0.0005f, kMusic = 0.016f;         // peak levels: a silent track; a tail that is more than the chips' own noise
        static constexpr float kHold = 0.12f;                              // the level the loop holds by itself
        static constexpr float kLevellerRms = 0.2f;                        // the stages together: -14 dB RMS over a longer time
        static constexpr double kLowCutHz = 90.0;                          // twice, in the feedback
        static constexpr float kOthers = 0.35f;                            // Breakdown's share for the stages 2 to 9 (on the module only stage 1 can leave the chip's range)
        static int factorFor (double sampleRate) { return sampleRate >= 176000.0 ? 1 : (sampleRate >= 88000.0 ? 2 : 4); }

        Engine();
        void prepare (double sampleRate);
        void reset();                                                      // everything empty, every random number from the start

        // Audio thread only.
        void setParams (const Params& p) { params = p; }
        void setTransport (double bpm, bool playing, double ppq);          // ppq < 0: not known
        // inR may be nullptr (a mono track). Never writes to the inputs.
        void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples);

        int latencySamples() const { return latency; }
        static double tailSeconds() { return 60.0; }                       // with Keep going off, always silent by then

        // For the panel (any thread).
        float delayNow (int k) const      { return shownDelay[k].load (std::memory_order_relaxed); }      // seconds
        float inPeak (int c) const        { return shownIn[c].load (std::memory_order_relaxed); }
        float outPeak (int c) const       { return shownOut[c].load (std::memory_order_relaxed); }
        float lfoNow() const              { return shownLfo.load (std::memory_order_relaxed); }            // -1 .. 1
        float followNow() const           { return shownFollow.load (std::memory_order_relaxed); }         // 0 .. 1
        // What is in a delay right now: bar 0 went in last, bar kMemoryBars - 1 is about to come out.
        float memoryBar (int k, int bar) const;
        // For tests.
        std::uint64_t troubles (int k) const { return stages[k].chip.troubles(); }
        int eventNow (int k) const { return (int) stages[k].chip.now(); }
        bool isAsleep() const { return asleep; }

        static float lfoValue (int shape, double phase);                   // -1 .. 1; phase counts whole cycles

    private:
        struct Stage
        {
            Chip chip;
            RoomTones::Memory room;
            float y = 0.0f;                                                // what it hands on
            float gainL = 0.0f, gainR = 0.0f, wantL = 0.0f, wantR = 0.0f;
            float source = 0.0f;                                           // how much of it goes back (0 .. 1 while the source changes)
            double delay = 0.1;
            float awake = 0.0f, gate = 0.0f, put = 0.0f, music = 0.0f;
        };

        void restart();                                                    // the random numbers, the free LFO, and the chips when nothing sounds
        void empty();                                                      // every chip and filter
        float sourceValue (int source) const;
        void move (float baseFirst, float baseSize, double lfoInc);
        void shapeRoom();
        void aimGains();

        Params params;
        double sr = 48000.0, overRate = 192000.0;
        int fac = 4, latency = 0;
        Stage stages[kNumStages];
        float handOn[kNumStages] = {}, hearing[kNumStages] = {}, bringBack[kNumStages] = {};      // the schematic's shares
        SlowLight light;                                                   // -log2 (stage 1's seconds)
        float sizeLog = 0.0f, uneven = 0.0f, moveKnob = 0.0f;
        int source = 0, sourceWas = 0;
        float sourceMix = 1.0f, all = 0.0f;
        float cutA = 0.0f, cutB = 0.0f, damped = 0.0f;                     // the feedback's filters
        float loopPower = 0.0f, hold = 1.0f, allowed = 0.0f, feedback = 0.0f, keep = 0.0f;
        double quiet = 0.0;                                                // seconds since the track last played
        bool asleep = true;
        Random hiss;
        float hissGate = 1.0f;

        RoomTones::Shape room;
        float share = 0.0f, tuneNow = 140.0f, shapeShare = -1.0f, shapeTune = 0.0f, makeUp[kNumStages] = {};
        int roomWait = 0;

        double lfoPhase = 0.0;                                             // whole cycles since the start (or the song's start)
        float lfoOut = 0.0f;
        double bpm = 120.0, ppqNow = -1.0;
        bool playing = false, transportNew = false, snap = false;
        float follow = 0.0f, followOut = 0.0f;

        float inGain = 1.0f, mixDry = 1.0f, mixWet = 1.0f, outGain = 1.0f, breakdown = 0.0f, damp = 0.1f;
        float knob = 0.01f, step20 = 0.001f, gateUp = 0.1f, gateDown = 0.01f;
        int every = 4, untilMove = 0;                                      // the movers are worked out about 12,000 times a second
        float knobSlow = 0.04f, step20Slow = 0.004f, sizeSlow = 0.001f, holdSlow = 0.001f, allowSlow = 0.001f;
        float lowCut = 0.0f, loopRate = 0.0f;
        float settled = 1.0f, settleDown = 0.999f;                         // fades out what is left when a tail is only noise
        float power = 0.0f, levelled = 1.0f, powerRate = 0.0f, levelDown = 0.0f, levelUp = 0.0f;

        Upsampler up[2];
        Decimator dec[2];

        std::atomic<float> shownDelay[kNumStages], shownIn[2], shownOut[2], shownLfo, shownFollow;
        static constexpr int kBarRing = 64;
        std::atomic<float> bars[kNumStages][kBarRing];
        std::atomic<std::int64_t> barHead[kNumStages];
        double barPhase[kNumStages] = {};
        float barPeak[kNumStages] = {};
    };
} // namespace sitr
