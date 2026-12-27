// The plugin wrapper. It talks to Logic, reads the control values, Logic's tempo and the audio, and passes them to the
// engine. It contains no sound-making code.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <sittingroom/Engine.h>
#include <sittingroom/Presets.h>
#include "Parameters.h"

class SittingRoomAudioProcessor : public juce::AudioProcessor
{
public:
    SittingRoomAudioProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return sitr::Engine::tailSeconds(); }

    // The factory presets (Logic's preset menu, and the panel's): they set every control, never Zoom.
    int getNumPrograms() override { return sitr::presets::kNumPresets; }
    int getCurrentProgram() override { return currentPreset.load(); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override
    {
        return sitr::presets::kInfo[juce::jlimit (0, sitr::presets::kNumPresets - 1, index)].name;
    }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }
    sitr::Params readParams() const;                                     // what the engine is given
    void writeParams (const sitr::Params&);                              // sets the controls
    const sitr::Engine& getEngine() const { return engine; }
    double getTempo() const { return readout->bpm.load(); }

    // The panel's zoom (saved with the project). Index into kZooms.
    static constexpr int kNumZooms = 5;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
    static constexpr int kDefaultZoom = 1;
    int getZoom() const { return zoom.load(); }
    void setZoom (int z) { zoom = juce::jlimit (0, kNumZooms - 1, z); }

private:
    std::shared_ptr<SitrParams::ReadoutContext> readout { std::make_shared<SitrParams::ReadoutContext>() };
    juce::AudioProcessorValueTreeState apvts;
    sitr::Engine engine;
    std::atomic<int> zoom { kDefaultZoom };
    std::atomic<int> currentPreset { 0 };
    std::vector<float> inL, inR, outL, outR;

    // Fast access to the controls, in the order of the control list.
    juce::RangedAudioParameter* prm[SitrParams::kNumControls] {};
    std::atomic<float>* p[SitrParams::kNumControls] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SittingRoomAudioProcessor)
};
