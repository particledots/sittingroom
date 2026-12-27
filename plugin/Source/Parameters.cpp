#include "Parameters.h"

namespace SitrParams
{
namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    using TextFn = std::function<juce::String (float)>;

    void addFloat (Layout& l, const char* id, const juce::String& name, float lo, float hi, float def, TextFn text)
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 0.0f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([text] (float v, int) { return text (v); })));
    }
    void addChoice (Layout& l, const char* id, const juce::String& name, const juce::StringArray& items, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    }
    void addBool (Layout& l, const char* id, const juce::String& name, bool def)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    }
    bool isOn (const std::atomic<float>* a) { return a != nullptr && a->load (std::memory_order_relaxed) > 0.5f; }
}

juce::String timeText (sitr::TimeRange range, float v, bool sync, double bpm)
{
    if (sync) return sitr::kNoteNames[sitr::noteIndexUsed (range, v, bpm)];
    char buf[32];
    sitr::formatSeconds (sitr::timeSeconds (range, v), buf, (int) sizeof (buf));
    return buf;
}
juce::String moveText (float octaves)
{
    const int tenths = juce::roundToInt (octaves * 10.0f);
    return (tenths > 0 ? "+" : "") + juce::String (tenths / 10.0, 1) + " oct";
}
juce::String signedPercentText (float v)
{
    const int p = juce::roundToInt (v * 100.0f);
    return (p > 0 ? "+" : "") + juce::String (p) + "%";
}
juce::String hzText (float hz)
{
    if (hz >= 9950.0f) return juce::String (juce::roundToInt (hz / 1000.0f)) + " kHz";
    return hz >= 999.5f ? juce::String (hz / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
}
juce::String percentText (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
juce::String levelText (float v)
{
    const float db = sitr::levelDb (v);
    if (db <= -99.5f) return "-inf dB";
    if (std::fabs (db) < 0.05f) return "0.0 dB";
    return (db > 0.0f ? "+" : "") + (std::fabs (db) < 9.95f ? juce::String (db, 1) : juce::String (juce::roundToInt (db))) + " dB";
}
juce::String panText (float v)
{
    const int p = juce::roundToInt (std::fabs (v) * 100.0f);
    return p == 0 ? juce::String ("C") : juce::String (p) + (v < 0.0f ? " L" : " R");
}
juce::String msText (float ms)
{
    if (ms >= 999.5f) return juce::String (ms / 1000.0f, 2) + " s";
    // (juce::String takes "0 decimals" to mean "as many as there are", so whole numbers go through roundToInt)
    return (ms < 9.95f ? juce::String (ms, 1) : juce::String (juce::roundToInt (ms))) + " ms";
}
juce::String rateText (float v, bool sync)
{
    if (sync) return sitr::kDivisionNames[sitr::divisionIndex (v)];
    const float hz = sitr::lfoHz (v);
    return juce::String (hz, hz < 0.995f ? 2 : 1) + " Hz";
}
juce::String followGainText (float v)
{
    const int db = juce::roundToInt (sitr::followGainDb (v));
    return (db > 0 ? "+" : "") + juce::String (db) + " dB";
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout (std::shared_ptr<ReadoutContext> ctx)
{
    Layout l;
    const sitr::Params d;
    const juce::StringArray sources { "Off", "LFO", "Follower" };
    const juce::StringArray shapes { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random steps", "Random smooth" };
    juce::StringArray from;
    for (int k = 0; k < sitr::kNumStages; ++k) from.add ("Stage " + juce::String (k + 1));
    from.add ("All");

    addFloat (l, in, "In", 0.0f, 1.0f, d.in, levelText);
    addFloat (l, first, "Stage 1 Time", 0.0f, 1.0f, d.first, [ctx] (float v) { return timeText (sitr::kFirst, v, isOn (ctx->firstSync), ctx->bpm.load()); });
    addBool (l, firstSync, "Stage 1 Sync", d.firstSync);
    addFloat (l, size, "Size", 0.0f, 1.0f, d.size, [ctx] (float v) { return timeText (sitr::kSize, v, isOn (ctx->sizeSync), ctx->bpm.load()); });
    addBool (l, sizeSync, "Size Sync", d.sizeSync);
    addFloat (l, uneven, "Uneven", 0.0f, 1.0f, d.uneven, percentText);
    addFloat (l, feedback, "Feedback", 0.0f, sitr::kFeedbackMax, d.feedback, percentText);
    addChoice (l, feedbackFrom, "Feedback from", from, d.from);
    addFloat (l, damp, "Damp", 0.0f, 1.0f, d.damp, [] (float v) { return hzText (sitr::dampHz (v)); });
    addBool (l, keepGoing, "Keep going", d.keepGoing);
    addFloat (l, breakdown, "Breakdown", 0.0f, 1.0f, d.breakdown, percentText);
    addChoice (l, movedBy, "Moved by", sources, d.source);
    addFloat (l, move, "Move", -sitr::kMoveMax, sitr::kMoveMax, d.move, moveText);
    addFloat (l, lag, "Lag", 0.0f, 1.0f, d.lag, [] (float v) { return msText (sitr::lagMs (v)); });
    addFloat (l, lfoRate, "LFO Rate", 0.0f, 1.0f, d.lfoRate, [ctx] (float v) { return rateText (v, isOn (ctx->lfoSync)); });
    addChoice (l, lfoShape, "LFO Shape", shapes, d.lfoShape);
    addBool (l, lfoSync, "LFO Sync", d.lfoSync);
    addFloat (l, followGain, "Follower Gain", 0.0f, 1.0f, d.followGain, followGainText);
    addFloat (l, followSpeed, "Follower Speed", 0.0f, 1.0f, d.followSpeed, [] (float v) { return msText (sitr::followMs (v)); });
    addFloat (l, swell, "Swell", -1.0f, 1.0f, d.swell, signedPercentText);
    addFloat (l, width, "Width", 0.0f, 1.0f, d.width, percentText);
    addFloat (l, mix, "Mix", 0.0f, 1.0f, d.mix, percentText);
    addFloat (l, out, "Out", 0.0f, 1.0f, d.out, levelText);
    for (int k = 0; k < sitr::kNumStages; ++k)
    {
        const auto& s = d.stage[k];
        const juce::String n = "Stage " + juce::String (k + 1) + " ";
        addBool (l, stage[k][Heard], n + "Heard", s.heard);
        addFloat (l, stage[k][Level], n + "Level", 0.0f, 1.0f, s.level, levelText);
        addFloat (l, stage[k][Pan], n + "Pan", -1.0f, 1.0f, s.pan, panText);
    }
    addFloat (l, resonance, "Resonance", 0.0f, 1.0f, d.resonance, percentText);
    addFloat (l, tune, "Tune", 0.0f, 1.0f, d.tune, [] (float v) { return hzText (sitr::tuneHz (v)); });
    return l;
}
}
