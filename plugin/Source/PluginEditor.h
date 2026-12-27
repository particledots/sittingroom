// The Sitting Room panel. Laid out at 1000 x 652 units like the approved draft 1 with the room resonance (2026-12-27, the gold
// "sections" look of Anamnesis 0.3.1) and scaled to the window by the Zoom menu (75% to 200%, proportions locked, saved with
// the project).
//
// Drawing is split in two so the panel stays light to draw (as in Anamnesis 0.3.1):
//   - the fixed artwork (frames, titles, labels, knob arcs, flow lines, boxes) is a child component drawn once into a stored
//     picture. It is drawn again only when the window opens, the zoom changes, or a switch changes what is dimmed or which
//     flow lines there are;
//   - 30 times a second only the live areas are redrawn: the sound inside the nine delays with their real delay times, the
//     input and output lights and the movement lamps. A knob's value is redrawn when it changes.
//     Nothing is drawn while the window is closed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"

class SittingRoomPanel : public juce::Component, private juce::Timer
{
public:
    explicit SittingRoomPanel (SittingRoomAudioProcessor&);
    ~SittingRoomPanel() override;

    void paintOverChildren (juce::Graphics&) override;

    std::function<void (int)> onZoomChosen;
    SitrMenu& getZoomMenu() { return *zoomMenu; }
    // For the check program: the fixed artwork layer, the areas redrawn 30 times a second (panel units), the menus,
    // the knobs and their value texts' room.
    juce::Component& getBackdrop() { return backdrop; }
    static const std::vector<juce::Rectangle<int>>& liveAreas();
    std::vector<SitrMenu*> getMenus();
    struct KnobInfo { const char* id; float x, y, r; const char* label; bool bipolar; float labelY, room; int stage; };
    static const std::vector<KnobInfo>& knobInfo();
    static juce::Rectangle<int> valueArea (const KnobInfo&);              // redrawn only when the text changes
    static juce::Rectangle<int> presetLineArea() { return { 722, 594, 250, 14 }; }
    // Where the flow lines run, for the check: the line down from stage k's box to its Level, and its way up to the feedback lane.
    static juce::Point<int> heardLineAt (int k);
    static juce::Point<int> feedbackLineAt (int k);
    static juce::Point<int> feedbackReturnAt();
    static juce::Point<int> movementLineAt();
    void refresh() { timerCallback(); }

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (SittingRoomPanel& p) : owner (p) {}
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        SittingRoomPanel& owner;
    };

    void timerCallback() override;
    void option (const char* id, const juce::String& label, juce::Rectangle<int> r, SitrSegments::Kind kind = SitrSegments::Kind::Option);
    SitrMenu& menuFor (const char* id, const juce::String& prefix, juce::StringArray shortNames, juce::Rectangle<int> r, bool compact = false);
    void paintBackdrop (juce::Graphics&);
    void setLive (const char* id, bool live);
    bool isLive (const char* id) const;
    juce::String valueText (const KnobInfo&) const;

    SittingRoomAudioProcessor& proc;
    SitrLookAndFeel lnf;
    Backdrop backdrop { *this };
    std::vector<std::unique_ptr<SitrKnob>> knobs;
    std::vector<std::unique_ptr<SitrSegments>> segments;
    std::vector<std::unique_ptr<SitrMenu>> menus;
    SitrMenu* zoomMenu = nullptr;
    SitrMenu* presetMenu = nullptr;

    // the live state shown (updated 30 times a second)
    sitr::Params shown;
    std::unique_ptr<SitrSourceLamps> sourceLamps;
    unsigned artworkState = ~0u;
    struct Value { juce::String text; bool live = true; };
    std::vector<Value> values;                       // the knobs' values as drawn
    int presetShown = -1;
};

class SittingRoomAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit SittingRoomAudioProcessorEditor (SittingRoomAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    SittingRoomPanel& getPanel() { return panel; }
    void applyZoom (int zoomIndex);

private:
    SittingRoomAudioProcessor& proc;
    SittingRoomPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SittingRoomAudioProcessorEditor)
};
