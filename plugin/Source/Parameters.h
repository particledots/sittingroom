// Every control of Sitting Room, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0) and must never change.
// Saved projects and automation refer to them. If something must be added one day, add it at the END with ParameterID
// version 2.
//
// Not controls: Zoom (saved with the project), the Preset menu (Logic's own preset list).

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <sittingroom/Params.h>
#include <atomic>
#include <memory>

namespace SitrParams
{
    inline constexpr const char* in           = "in";
    inline constexpr const char* first        = "stage1Time";
    inline constexpr const char* firstSync    = "stage1Sync";
    inline constexpr const char* size         = "size";
    inline constexpr const char* sizeSync     = "sizeSync";
    inline constexpr const char* uneven       = "uneven";
    inline constexpr const char* feedback     = "feedback";
    inline constexpr const char* feedbackFrom = "feedbackFrom";   // 1 .. 9, All
    inline constexpr const char* damp         = "damp";
    inline constexpr const char* keepGoing    = "keepGoing";
    inline constexpr const char* breakdown    = "breakdown";
    inline constexpr const char* movedBy      = "movedBy";        // Off, LFO, Follower
    inline constexpr const char* move         = "move";
    inline constexpr const char* lag          = "lag";
    inline constexpr const char* lfoRate      = "lfoRate";
    inline constexpr const char* lfoShape     = "lfoShape";
    inline constexpr const char* lfoSync      = "lfoSync";
    inline constexpr const char* followGain   = "followGain";
    inline constexpr const char* followSpeed  = "followSpeed";
    inline constexpr const char* swell        = "swell";
    inline constexpr const char* width        = "width";
    inline constexpr const char* mix          = "mix";
    inline constexpr const char* out          = "out";
    // Each stage has these three, in this order.
    enum StageControl { Heard = 0, Level, Pan, kPerStage };
    inline constexpr const char* stage[sitr::kNumStages][kPerStage] = {
        { "s1Heard", "s1Level", "s1Pan" }, { "s2Heard", "s2Level", "s2Pan" }, { "s3Heard", "s3Level", "s3Pan" },
        { "s4Heard", "s4Level", "s4Pan" }, { "s5Heard", "s5Level", "s5Pan" }, { "s6Heard", "s6Level", "s6Pan" },
        { "s7Heard", "s7Level", "s7Pan" }, { "s8Heard", "s8Level", "s8Pan" }, { "s9Heard", "s9Level", "s9Pan" },
    };
    inline constexpr const char* resonance    = "resonance";
    inline constexpr const char* tune         = "tune";

    // Where each control stands in the list.
    enum Slot
    {
        sIn = 0, sFirst, sFirstSync, sSize, sSizeSync, sUneven, sFeedback, sFrom, sDamp, sKeepGoing, sBreakdown, sMovedBy, sMove, sLag,
        sLfoRate, sLfoShape, sLfoSync, sFollowGain, sFollowSpeed, sSwell, sWidth, sMix, sOut, sStages,
        sResonance = sStages + sitr::kNumStages * kPerStage, sTune, kNumControls
    };
    static_assert (kNumControls == 52, "52 controls, as approved");

    // What the read-outs need to know besides the value itself: whether Sync is on, and Logic's tempo.
    struct ReadoutContext
    {
        std::atomic<float>* firstSync = nullptr;
        std::atomic<float>* sizeSync = nullptr;
        std::atomic<float>* lfoSync = nullptr;
        std::atomic<double> bpm { 120.0 };
    };

    // The texts Logic shows (and the panel), for the knobs.
    juce::String timeText (sitr::TimeRange range, float v, bool sync, double bpm);
    juce::String moveText (float octaves);
    juce::String percentText (float v);
    juce::String signedPercentText (float v);
    juce::String levelText (float v);
    juce::String panText (float v);
    juce::String msText (float ms);
    juce::String hzText (float hz);
    juce::String rateText (float v, bool sync);
    juce::String followGainText (float v);

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout (std::shared_ptr<ReadoutContext>);
}
