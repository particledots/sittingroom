#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace SitrParams;

SittingRoomAudioProcessor::SittingRoomAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createLayout (readout))
{
    int i = 0;
    for (auto* base : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (base))
            if (i < kNumControls) { prm[i] = rp; p[i++] = apvts.getRawParameterValue (rp->paramID); }
    jassert (i == kNumControls);
    readout->firstSync = p[sFirstSync];
    readout->sizeSync = p[sSizeSync];
    readout->lfoSync = p[sLfoSync];
    // So the panel shows the right numbers even before Logic starts the audio (Logic prepares it again anyway).
    engine.setParams (readParams());
    engine.prepare (48000.0);
}

sitr::Params SittingRoomAudioProcessor::readParams() const
{
    auto v = [this] (int s) { return p[s]->load (std::memory_order_relaxed); };
    auto n = [this] (int s) { return juce::roundToInt (p[s]->load (std::memory_order_relaxed)); };
    auto b = [this] (int s) { return p[s]->load (std::memory_order_relaxed) > 0.5f; };
    sitr::Params P;
    P.in = v (sIn); P.first = v (sFirst); P.firstSync = b (sFirstSync); P.size = v (sSize); P.sizeSync = b (sSizeSync); P.uneven = v (sUneven);
    P.feedback = v (sFeedback); P.from = n (sFrom); P.damp = v (sDamp); P.keepGoing = b (sKeepGoing); P.breakdown = v (sBreakdown);
    P.source = n (sMovedBy); P.move = v (sMove); P.lag = v (sLag); P.lfoRate = v (sLfoRate); P.lfoShape = n (sLfoShape); P.lfoSync = b (sLfoSync);
    P.followGain = v (sFollowGain); P.followSpeed = v (sFollowSpeed); P.swell = v (sSwell); P.width = v (sWidth); P.mix = v (sMix); P.out = v (sOut);
    for (int k = 0; k < sitr::kNumStages; ++k)
    {
        const int o = sStages + k * kPerStage;
        auto& x = P.stage[k];
        x.heard = b (o + Heard); x.level = v (o + Level); x.pan = v (o + Pan);
    }
    P.resonance = v (sResonance); P.tune = v (sTune);
    return P;
}

void SittingRoomAudioProcessor::writeParams (const sitr::Params& P)
{
    auto set = [this] (int s, float real)
    {
        auto* r = prm[s];
        const float v = r->convertTo0to1 (real);
        if (std::fabs (r->getValue() - v) > 1.0e-7f) r->setValueNotifyingHost (v);
    };
    auto setOn = [&set] (int s, bool on) { set (s, on ? 1.0f : 0.0f); };
    set (sIn, P.in); set (sFirst, P.first); setOn (sFirstSync, P.firstSync); set (sSize, P.size); setOn (sSizeSync, P.sizeSync); set (sUneven, P.uneven);
    set (sFeedback, P.feedback); set (sFrom, (float) P.from); set (sDamp, P.damp); setOn (sKeepGoing, P.keepGoing); set (sBreakdown, P.breakdown);
    set (sMovedBy, (float) P.source); set (sMove, P.move); set (sLag, P.lag); set (sLfoRate, P.lfoRate); set (sLfoShape, (float) P.lfoShape); setOn (sLfoSync, P.lfoSync);
    set (sFollowGain, P.followGain); set (sFollowSpeed, P.followSpeed); set (sSwell, P.swell); set (sWidth, P.width); set (sMix, P.mix); set (sOut, P.out);
    for (int k = 0; k < sitr::kNumStages; ++k)
    {
        const int o = sStages + k * kPerStage;
        const auto& x = P.stage[k];
        setOn (o + Heard, x.heard); set (o + Level, x.level); set (o + Pan, x.pan);
    }
    set (sResonance, P.resonance); set (sTune, P.tune);
}

void SittingRoomAudioProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, sitr::presets::kNumPresets - 1, index);
    writeParams (sitr::presets::presetParams (index));
    currentPreset = index;
}

void SittingRoomAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (readParams());
    engine.prepare (sampleRate);
    setLatencySamples (engine.latencySamples());
    const size_t n = (size_t) juce::jmax (samplesPerBlock, 8192);
    for (auto* v : { &inL, &inR, &outL, &outR }) v->assign (n, 0.0f);
}

void SittingRoomAudioProcessor::reset()
{
    engine.setParams (readParams());
    engine.reset();
}

bool SittingRoomAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    return (in == mono && out == mono) || (in == mono && out == stereo) || (in == stereo && out == stereo);
}

void SittingRoomAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    engine.setParams (readParams());
    {
        // Logic's tempo and song position (120 bpm, free-running, if Logic does not say)
        double bpm = 120.0, ppq = -1.0e9;
        bool playing = false;
        if (auto* ph = getPlayHead())
            if (const auto pos = ph->getPosition())
            {
                bpm = pos->getBpm().orFallback (120.0);
                playing = pos->getIsPlaying();
                if (const auto q = pos->getPpqPosition()) ppq = *q;
            }
        engine.setTransport (bpm, playing, ppq);
        readout->bpm = (bpm > 1.0 && bpm < 2000.0) ? bpm : 120.0;
    }

    const int numIn = getMainBusNumInputChannels(), numOut = getMainBusNumOutputChannels();
    if (numIn == 0 || numOut == 0 || buffer.getNumChannels() < juce::jmax (numIn, numOut)) return;

    // The input and the output share memory, so the input is copied out first (in pieces, whatever block size comes).
    for (int done = 0; done < buffer.getNumSamples();)
    {
        const int n = juce::jmin ((int) inL.size(), buffer.getNumSamples() - done);
        if (n <= 0) return;
        juce::FloatVectorOperations::copy (inL.data(), buffer.getReadPointer (0, done), n);
        if (numIn > 1) juce::FloatVectorOperations::copy (inR.data(), buffer.getReadPointer (1, done), n);
        engine.process (inL.data(), numIn > 1 ? inR.data() : nullptr, outL.data(), outR.data(), n);
        if (numOut == 1)
        {
            auto* o = buffer.getWritePointer (0, done);
            for (int i = 0; i < n; ++i) o[i] = 0.5f * (outL[(size_t) i] + outR[(size_t) i]);
        }
        else
        {
            juce::FloatVectorOperations::copy (buffer.getWritePointer (0, done), outL.data(), n);
            juce::FloatVectorOperations::copy (buffer.getWritePointer (1, done), outR.data(), n);
        }
        done += n;
    }
}

juce::AudioProcessorEditor* SittingRoomAudioProcessor::createEditor()
{
    return new SittingRoomAudioProcessorEditor (*this);
}

void SittingRoomAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    state.setProperty ("preset", currentPreset.load(), nullptr);   // the Preset menu's entry (0 = Init)
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void SittingRoomAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto tree = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (tree);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            currentPreset = tree.hasProperty ("preset") ? juce::jlimit (0, sitr::presets::kNumPresets - 1, (int) tree["preset"]) : 0;
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SittingRoomAudioProcessor();
}
