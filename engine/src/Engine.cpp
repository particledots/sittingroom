#include "sittingroom/Engine.h"

namespace sitr
{
namespace
{
    // The last stage, at the oversampled rate: exactly linear up to 0.7 (-3 dB), then bends towards 0.9.
    // After the way down (whose steep filter can overshoot a little) a last guard: linear up to 0.9, never above 0.98.
    template <int kneePercent, int roomPercent>
    inline float bend (float x)
    {
        constexpr float knee = 0.01f * kneePercent, room = 0.01f * roomPercent;
        const float a = std::fabs (x);
        if (! (a > knee)) return x;
        const float y = knee + room * std::tanh ((a - knee) / room);
        return x < 0.0f ? -y : y;
    }

    // The random shapes: a value for every cycle, always the same one (so a synced random LFO repeats with the song).
    inline float cycleValue (std::int64_t cycle)
    {
        std::uint64_t h = (std::uint64_t) cycle * 0x9E3779B97F4A7C15ull + 0xD1B54A32D192ED03ull;
        h ^= h >> 32; h *= 0xD6E8FEB86659FD93ull; h ^= h >> 32; h *= 0xD6E8FEB86659FD93ull; h ^= h >> 32;
        return (float) ((double) (h >> 11) * (2.0 / 9007199254740992.0) - 1.0);
    }

    // A number that is not one (a faulty plugin earlier in the chain) must never get into the loop: it would stay for ever.
    inline float safe (float x) { return std::fabs (x) < 64.0f ? x : 0.0f; }
}

float Engine::lfoValue (int shape, double phase)
{
    const double whole = std::floor (phase);
    const float p = (float) (phase - whole);
    const auto cycle = (std::int64_t) whole;
    switch (shape)
    {
        case ShapeTriangle:     return p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f);
        case ShapeSawUp:        return 2.0f * p - 1.0f;
        case ShapeSawDown:      return 1.0f - 2.0f * p;
        case ShapeSquare:       return p < 0.5f ? 1.0f : -1.0f;
        case ShapeRandomSteps:  return cycleValue (cycle);
        case ShapeRandomSmooth:
        {
            const float a = cycleValue (cycle), b = cycleValue (cycle + 1);
            return a + (b - a) * (0.5f - 0.5f * (float) std::cos (kPi * (double) p));
        }
        default:                return (float) std::sin (2.0 * kPi * (double) p);
    }
}

Engine::Engine()
{
    for (int k = 0; k < kNumStages; ++k)
    {
        handOn[k] = kPassedOn[k];
        hearing[k] = 1.0f;
        bringBack[k] = 1.0f / arrives (k);
        makeUp[k] = 1.0f;
        shownDelay[k].store (0.1f);
        for (auto& b : bars[k]) b.store (0.0f);
        barHead[k].store (0);
    }
    for (auto& a : shownIn) a.store (0.0f);
    for (auto& a : shownOut) a.store (0.0f);
    shownLfo.store (0.0f);
    shownFollow.store (0.0f);
}

void Engine::prepare (double sampleRate)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    fac = factorFor (sr);
    overRate = sr * fac;
    for (auto& u : up) u.prepare (sr, fac);
    for (auto& d : dec) d.prepare (sr, fac);
    latency = (int) std::lround (up[0].latency() + dec[0].latency() - (double) (fac - 1) / fac);
    for (auto& S : stages) S.chip.prepare (overRate);
    knob = onePole (0.010, sr);
    step20 = (float) (1.0 / (0.020 * sr));
    every = std::max (1, (int) std::lround (sr / 12000.0));
    const double slow = sr / every;
    knobSlow = onePole (0.010, slow);
    step20Slow = step20 * (float) every;
    sizeSlow = onePole (0.060, slow);
    holdSlow = onePole (0.030, slow);
    allowSlow = onePole (0.045, slow);
    gateUp = onePole (0.004, sr); gateDown = onePole (0.12, sr);
    lowCut = lowpass (kLowCutHz, overRate);
    loopRate = onePole (1.2, overRate);
    settleDown = (float) std::exp (-1.0 / (0.8 * sr));
    powerRate = onePole (0.15, sr); levelDown = onePole (0.02, sr); levelUp = onePole (0.40, sr);
    reset();
}

void Engine::empty()
{
    for (int k = 0; k < kNumStages; ++k)
    {
        auto& S = stages[k];
        S.chip.reset(); S.chip.seed (0x9E3779B9u + 0x5BD1E995u * (unsigned) k);
        S.room.reset();
        S.y = 0.0f;
    }
    hiss.s = 777u;
    cutA = cutB = damped = 0.0f;
    loopPower = 0.0f; hold = 1.0f; hissGate = 1.0f;
    power = 0.0f; levelled = 1.0f; settled = 1.0f;
}

void Engine::restart()
{
    for (int k = 0; k < kNumStages; ++k) stages[k].chip.seed (0x9E3779B9u + 0x5BD1E995u * (unsigned) k);
    hiss.s = 777u;
    lfoPhase = 0.0;
    untilMove = 0;
    // When nothing is sounding, the chips start afresh too, so a second pass is the first one again, sample for sample.
    snap = true;
    for (const auto& S : stages) snap = snap && S.gate <= 0.0f;
    if (snap) { quiet = 0.0; empty(); }
}

void Engine::reset()
{
    lfoPhase = 0.0; untilMove = 0;
    empty();
    follow = followOut = 0.0f;
    quiet = 0.0;
    playing = false; asleep = true;                                        // the chips rest until something comes in
    snap = true;
    lfoOut = lfoValue (params.lfoShape, 0.0);
    for (auto& u : up) u.reset();
    for (auto& d : dec) d.reset();
    inGain = levelGain (params.in);
    mixDry = dryGain (params.mix); mixWet = wetGain (params.mix);
    outGain = levelGain (params.out);
    breakdown = unit (params.breakdown);
    keep = params.keepGoing ? 1.0f : 0.0f;
    feedback = feedbackGain (params.feedback);
    allowed = 1.0f;
    damp = lowpass (dampHz (params.damp), overRate);
    uneven = unit (params.uneven);
    moveKnob = std::clamp (params.move, -kMoveMax, kMoveMax);
    source = sourceWas = params.source; sourceMix = 1.0f;
    light.v = -std::log2 ((float) timeSecondsUsed (kFirst, params.first, params.firstSync, bpm));
    sizeLog = std::log2 ((float) timeSecondsUsed (kSize, params.size, params.sizeSync, bpm));
    share = RoomTones::kMost * unit (params.resonance); tuneNow = tuneHz (params.tune);
    shapeRoom();
    all = params.from == kFromAll ? 1.0f : 0.0f;
    for (int k = 0; k < kNumStages; ++k)
    {
        auto& S = stages[k];
        S.source = params.from == k ? 1.0f : 0.0f;
        S.awake = S.gate = S.put = S.music = 0.0f;
        S.delay = k == 0 ? std::exp2 (-(double) light.v) : std::exp2 ((double) sizeLog) * unevenFactor (k, uneven);
        shownDelay[k].store ((float) S.delay);
        barPhase[k] = 0.0; barPeak[k] = 0.0f;
        for (auto& b : bars[k]) b.store (0.0f, std::memory_order_relaxed);
    }
    aimGains();
    for (auto& S : stages) { S.gainL = S.wantL; S.gainR = S.wantR; }
}

void Engine::setTransport (double tempo, bool isPlaying, double ppq)
{
    bpm = (tempo > 1.0 && tempo < 2000.0) ? tempo : 120.0;
    if (isPlaying && ! playing) restart();                                 // every pass and every bounce starts from the same numbers
    playing = isPlaying;
    ppqNow = ppq;
    transportNew = true;
}

float Engine::sourceValue (int s) const
{
    return s == MoveLfo ? lfoOut : (s == MoveFollow ? followOut : 0.0f);
}

float Engine::memoryBar (int k, int bar) const
{
    const auto head = barHead[k].load (std::memory_order_relaxed);
    const auto at = head - 1 - (std::int64_t) std::clamp (bar, 0, kMemoryBars - 1);
    return at < 0 ? 0.0f : bars[k][(std::size_t) (at & (kBarRing - 1))].load (std::memory_order_relaxed);
}

// The room's four tones for the knobs' present places, and what brings each stage's loudness back up.
void Engine::shapeRoom()
{
    const bool off = share <= 0.0f;
    if (off) for (auto& S : stages) S.room.reset();
    if (std::fabs (share - shapeShare) > 0.0f) for (int k = 0; k < kNumStages; ++k) makeUp[k] = off ? 1.0f : RoomTones::makeUp (share, k + 1);
    shapeShare = share; shapeTune = tuneNow;
    room = RoomTones::shape (share, (double) tuneNow, overRate);
}

// Where each stage's level in the mix should go: the module's own level for it, Swell, Heard, Level, Pan and Width.
// The nine together (at 0 dB) are as loud as one sound at 0 dB, whatever Swell says.
void Engine::aimGains()
{
    float own[kNumStages], sum = 0.0f;
    for (int k = 0; k < kNumStages; ++k)
    {
        own[k] = moduleLevel (k) * std::pow (10.0f, swellDb (params.swell, k) / 20.0f);
        sum += own[k] * own[k];
    }
    const float together = 1.0f / std::sqrt (sum);
    for (int k = 0; k < kNumStages; ++k)
    {
        const auto& s = params.stage[k];
        const float a = (std::clamp (s.pan, -1.0f, 1.0f) * unit (params.width) + 1.0f) * 0.25f * (float) kPi;               // equal power; the middle is 0 dB
        const float g = (s.heard ? levelGain (s.level) : 0.0f) * own[k] * together * makeUp[k] * 1.41421356f * (k == kNumStages - 1 ? 1.0f : -1.0f);
        stages[k].wantL = g * std::cos (a); stages[k].wantR = g * std::sin (a);
    }
}

// About 12,000 times a second: the LFO, the follower's reading, the slow light, the delay times, the room.
void Engine::move (float baseFirst, float baseSize, double lfoInc)
{
    const Params& P = params;
    lfoPhase += lfoInc * every;
    lfoOut = lfoValue (P.lfoShape, lfoPhase);
    followOut = follow > 0.0039810717f ? std::min (1.0f, (20.0f * std::log10 (follow) + 48.0f) / 48.0f) : 0.0f;
    breakdown += knobSlow * (unit (P.breakdown) - breakdown);
    uneven += sizeSlow * (unit (P.uneven) - uneven);
    moveKnob += knobSlow * (std::clamp (P.move, -kMoveMax, kMoveMax) - moveKnob);

    if (P.source != source) { sourceWas = source; source = P.source; sourceMix = 0.0f; }
    if (sourceMix < 1.0f) sourceMix = std::min (1.0f, sourceMix + step20Slow);
    float moved = sourceMix * sourceValue (source);
    if (sourceMix < 1.0f) moved += (1.0f - sourceMix) * sourceValue (sourceWas);

    const float shortest = -std::log2 ((float) kFirstFloor), longest = -std::log2 ((float) kFirstCeil);
    const float target = std::clamp (-(baseFirst + moveKnob * moved), longest, shortest);
    if (snap) { light.v = target; sizeLog = baseSize; }
    light.to (target);
    const float n = sizeLog + sizeSlow * (baseSize - sizeLog);
    sizeLog = std::fabs (baseSize - n) < 1.0e-5f ? baseSize : n;
    snap = false;

    const double rate = sr / every, size = std::exp2 ((double) sizeLog);
    for (int k = 0; k < kNumStages; ++k)
    {
        auto& S = stages[k];
        S.delay = k == 0 ? std::exp2 (-(double) light.v) : size * unevenFactor (k, uneven);
        if (! asleep) S.chip.control (S.delay, k == 0 ? breakdown : kOthers * breakdown, rate);
    }

    // The room: worked out again (at most 250 times a second) only while one of its knobs moves
    {
        const float wantShare = RoomTones::kMost * unit (P.resonance), wantTune = tuneHz (P.tune);
        share += knobSlow * (wantShare - share); if (std::fabs (wantShare - share) < 1.0e-4f) share = wantShare;
        tuneNow += knobSlow * (wantTune - tuneNow); if (std::fabs (wantTune - tuneNow) < 0.01f) tuneNow = wantTune;
        if (roomWait > 0) --roomWait;
        else if ((std::fabs (share - shapeShare) > 0.0f || std::fabs (tuneNow - shapeTune) > 0.0f))
        {
            roomWait = (int) (rate / 250.0);
            shapeRoom();
            aimGains();
        }
    }

    // How much may come back, and the level the loop holds by itself with Keep going on
    const float closing = kTopOff * (float) std::clamp ((kClosed - quiet) / (kClosed - kCloseFrom), 0.0, 1.0);
    const float off = quiet < kStillPlaying ? kFeedbackMax : closing;
    const float wantHold = std::clamp (std::pow (kHold / std::max (1.0e-5f, std::sqrt (loopPower)), 0.35f), 0.55f, kTopKeep / std::max (0.25f, feedback));
    hold += holdSlow * ((1.0f + keep * (wantHold - 1.0f)) - hold);
    const float top = off + keep * (kTopKeep - off);
    allowed += allowSlow * (std::min (1.0f, top / std::max (1.0e-6f, feedback * hold)) - allowed);
}

void Engine::process (const float* inL, const float* inR, float* outL, float* outR, int numSamples)
{
    const NoTinyNumbers fast;
    const Params& P = params;
    float xl[kMaxFactor], xr[kMaxFactor], yl[kMaxFactor], yr[kMaxFactor], wl[kMaxFactor], wr[kMaxFactor];
    float peakIn[2] = {}, peakOut[2] = {};

    // ---- once per block: what the knobs ask for
    const double beats = kDivisionBeats[divisionIndex (P.lfoRate)];
    const double lfoInc = (P.lfoSync ? bpm / 60.0 / beats : (double) lfoHz (P.lfoRate)) / sr;
    if (transportNew && playing && ppqNow > -1.0e6 && P.lfoSync) lfoPhase = ppqNow / beats;                                   // follows the song
    transportNew = false;
    const double fms = followMs (P.followSpeed) * 0.001;
    const float followUp = onePole (std::max (0.0005, 0.1 * fms), sr), followDown = onePole (fms, sr);
    const float followBoost = std::pow (10.0f, followGainDb (P.followGain) / 20.0f);
    const double lag = lagMs (P.lag) * 0.001;
    light.setTimes (0.25 * lag, lag, sr / every);                                                                              // brighter = shorter: quick
    const float tIn = levelGain (P.in), tDry = dryGain (P.mix), tWet = wetGain (P.mix), tOut = levelGain (P.out);
    const float tFeedback = feedbackGain (P.feedback), tDamp = lowpass (dampHz (P.damp), overRate);
    const float baseFirst = std::log2 ((float) timeSecondsUsed (kFirst, P.first, P.firstSync, bpm));
    const float baseSize = std::log2 ((float) timeSecondsUsed (kSize, P.size, P.sizeSync, bpm));
    aimGains();
    const double tick = 1.0 / sr;
    // towards the knob over about 10 ms, and exactly there in the end
    auto glide = [this] (float v, float target) { const float n = v + knob * (target - v); return std::fabs (target - n) < 1.0e-5f ? target : n; };

    for (int i = 0; i < numSamples; ++i)
    {
        const float l = inL != nullptr ? safe (inL[i]) : 0.0f, r = inR != nullptr ? safe (inR[i]) : l;
        const float loudest = std::max (std::fabs (l), std::fabs (r));
        peakIn[0] = std::max (peakIn[0], std::fabs (l));
        peakIn[1] = std::max (peakIn[1], std::fabs (r));

        // ---- the movers
        follow += (loudest * followBoost > follow ? followUp : followDown) * (loudest * followBoost - follow);
        if (follow < 1.0e-9f) follow = 0.0f;
        if (loudest > kSilence) quiet = 0.0; else quiet += tick;
        {
            const float target = P.keepGoing ? 1.0f : 0.0f;
            if (keep != target)
            {
                keep = keep < target ? std::min (target, keep + step20) : std::max (target, keep - step20);
                if (! P.keepGoing) quiet = 0.0;                              // switched off: the tail gets its time to die away
            }
        }
        // Nothing in, nothing sounding: the chips rest. They wake up fresh, so every start from silence is the same.
        if (asleep && (P.keepGoing || loudest > 1.0e-7f))
        {
            asleep = false; quiet = 0.0; untilMove = 0;
            for (auto& S : stages) S.awake = S.music = 0.1f;
        }
        if (--untilMove <= 0) { untilMove = every; move (baseFirst, baseSize, lfoInc); }

        // ---- smoothed settings
        inGain += knob * (tIn - inGain);
        mixDry += knob * (tDry - mixDry);
        mixWet += knob * (tWet - mixWet);
        outGain += knob * (tOut - outGain);
        feedback = glide (feedback, tFeedback);
        damp += knob * (tDamp - damp);
        for (int k = 0; k < kNumStages; ++k)
        {
            auto& S = stages[k];
            S.gainL += knob * (S.wantL - S.gainL);
            S.gainR += knob * (S.wantR - S.gainR);
            S.source = P.from == k ? std::min (1.0f, S.source + step20) : std::max (0.0f, S.source - step20);
        }
        all = P.from == kFromAll ? std::min (1.0f, all + step20) : std::max (0.0f, all - step20);

        up[0].process (l, xl);
        up[1].process (r, xr);

        if (asleep)
        {
            for (int o = 0; o < fac; ++o) wl[o] = wr[o] = 0.0f;
        }
        else
        {
            const bool resonant = shapeShare > 0.0f;
            const float back = feedback * hold * allowed * settled;
            float share9[kNumStages];
            for (int k = 0; k < kNumStages; ++k) share9[k] = bringBack[k] * (stages[k].source + all * (1.0f / (float) kNumStages));
            // the chips' own hiss, more in a bigger room and with more Breakdown; it goes when the track has been silent for a while
            if (quiet > 6.0 && ! P.keepGoing) hissGate *= 1.0f - (float) (tick / 4.0); else hissGate += knob * (1.0f - hissGate);
            float noise[kNumStages];
            for (int k = 0; k < kNumStages; ++k) noise[k] = 0.0468f * breakdown * (float) stages[k].delay * hissGate;
            float put[kNumStages] = {};
            for (int o = 0; o < fac; ++o)
            {
                float b = 0.0f;
                for (int k = 0; k < kNumStages; ++k) b += share9[k] * stages[k].y;
                b *= back;
                cutA += lowCut * (b - cutA); b -= cutA;
                cutB += lowCut * (b - cutB); b -= cutB;
                damped += damp * (b - damped); b = damped;
                loopPower += loopRate * (b * b - loopPower);
                float x = inGain * 0.5f * (xl[o] + xr[o]) + b;
                if (keep > 0.0f) x += 0.004f * keep * (hiss.unit() - 0.5f);                               // something to start from
                x = softLimit (x);
                float suml = 0.0f, sumr = 0.0f;
                for (int k = 0; k < kNumStages; ++k)
                {
                    auto& S = stages[k];
                    put[k] = std::max (put[k], std::fabs (x));
                    if (noise[k] > 0.0f) x += noise[k] * (hiss.unit() - 0.5f);
                    float v = S.chip.process (x);
                    if (resonant) v = RoomTones::process (v, room, S.room);
                    S.y = -handOn[k] * S.gate * v;                                                         // every stage turns it upside down
                    x = S.y;
                    suml += S.gainL * bringBack[k] * S.y;
                    sumr += S.gainR * bringBack[k] * S.y;
                }
                wl[o] = suml; wr[o] = sumr;
            }

            // ---- a stage falls silent once nothing but its own grain is left in its memory (Keep going off)
            double whole = 0.3; for (const auto& S : stages) whole += S.delay;
            bool sounding = false, music = P.keepGoing || quiet < whole;
            for (int k = 0; k < kNumStages; ++k)
            {
                auto& S = stages[k];
                const float loud = put[k] * bringBack[k];                                                  // (as if nothing had been lost on the way)
                if ((loud > 0.0018f + 0.006f * breakdown && quiet < kClosed + whole) || quiet < whole) S.awake = (float) S.delay + 0.1f;
                else S.awake -= (float) tick;
                const float open = P.keepGoing || S.awake > 0.0f ? 1.0f : 0.0f;
                S.gate += (open > S.gate ? gateUp : gateDown) * (open - S.gate);
                if (S.gate < 1.0e-5f) S.gate = 0.0f;
                sounding = sounding || S.gate > 0.0f;
                S.put = std::max (S.put, loud);
                S.music = loud > kMusic ? (float) S.delay + 0.1f : S.music - (float) tick;
                music = music || S.music > 0.0f;
            }
            // Only the chips' own noise is left of the tail: it fades out over a few seconds instead of hissing on.
            if (music) settled += knob * (1.0f - settled); else settled *= settleDown;
            if (settled < 0.002f) for (auto& S : stages) S.awake = 0.0f;
            if (! sounding && ! P.keepGoing && loudest <= 1.0e-7f) { asleep = true; empty(); }
        }

        // ---- the leveller: loud sound that goes on and on is held at a safe loudness
        {
            float e = 0.0f;
            for (int o = 0; o < fac; ++o) e += wl[o] * wl[o] + wr[o] * wr[o];
            power += powerRate * (0.5f * e / (float) fac - power);
            const float want = power > kLevellerRms * kLevellerRms ? kLevellerRms / std::sqrt (power) : 1.0f;
            levelled += (want < levelled ? levelDown : levelUp) * (want - levelled);
        }

        // ---- out
        const float wet = mixWet * levelled * settled;
        for (int o = 0; o < fac; ++o)
        {
            yl[o] = bend<70, 20> (outGain * (mixDry * xl[o] + wet * wl[o]));
            yr[o] = bend<70, 20> (outGain * (mixDry * xr[o] + wet * wr[o]));
        }
        outL[i] = bend<90, 8> (dec[0].process (yl));
        outR[i] = bend<90, 8> (dec[1].process (yr));
        peakOut[0] = std::max (peakOut[0], std::fabs (outL[i]));
        peakOut[1] = std::max (peakOut[1], std::fabs (outR[i]));

        // ---- for the panel
        for (int k = 0; k < kNumStages; ++k)
        {
            auto& S = stages[k];
            barPeak[k] = std::max (barPeak[k], S.put); S.put = 0.0f;
            barPhase[k] += (double) kMemoryBars / (S.delay * sr);
            if (barPhase[k] >= 1.0)
            {
                barPhase[k] = std::min (barPhase[k] - 1.0, 0.999);
                const auto h = barHead[k].load (std::memory_order_relaxed);
                bars[k][(std::size_t) (h & (kBarRing - 1))].store (barPeak[k] > 0.002f ? barPeak[k] : 0.0f, std::memory_order_relaxed);
                barHead[k].store (h + 1, std::memory_order_relaxed);
                barPeak[k] = 0.0f;
            }
        }
    }

    const float fall = (float) std::exp (-(double) numSamples / (0.15 * sr));
    auto show = [fall] (std::atomic<float>& a, float v) { a.store (std::max (v, a.load (std::memory_order_relaxed) * fall), std::memory_order_relaxed); };
    for (int c = 0; c < 2; ++c) { show (shownIn[c], peakIn[c]); show (shownOut[c], peakOut[c]); }
    shownLfo.store (lfoOut, std::memory_order_relaxed);
    shownFollow.store (followOut, std::memory_order_relaxed);
    for (int k = 0; k < kNumStages; ++k) shownDelay[k].store ((float) stages[k].delay, std::memory_order_relaxed);
}
} // namespace sitr
