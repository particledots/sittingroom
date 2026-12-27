#include "PluginEditor.h"

using namespace SitrStyle;
using namespace SitrParams;
using Kind = SitrSegments::Kind;

namespace
{
    const juce::Font& capsFont()  { static const juce::Font f = font (11.0f, false, 2.0f); return f; }
    const juce::Font& labelFont() { static const juce::Font f = font (9.5f, false, 1.0f); return f; }
    const juce::Font& rowFont()   { static const juce::Font f = font (9.5f, true, 1.4f); return f; }

    // ---- layout (panel units, from the approved draft)
    constexpr float kFirstBox = 162.0f, kPitch = 75.0f, kBoxW = 58.0f, kBoxY = 118.0f, kBoxH = 54.0f;     // the nine delays
    constexpr float kRow = 144.0f, kLane = 100.0f, kSum = 146.0f, kBus = 352.0f, kDry = 386.0f;           // the row, the feedback lane, the way into chip 1, the mix, the dry sound
    constexpr float kAllLamp = 851.0f, kInX = 63.0f, kInY = 242.0f, kTrackY = 322.0f, kOutX = 935.0f, kOutY = 310.0f, kMixY = 398.0f;
    constexpr float kLevelY = 222.0f, kPanY = 292.0f, kRoomY = 402.5f, kRoomKnob = 452.0f, kRoomLabel = 483.0f;
    constexpr float kMoveY = 530.5f, kMoveKnob = 582.0f, kMoveLabel = 611.0f, kFirstKnobX = 56.0f;
    constexpr float kLfoLampX = 300.0f, kFollowLampX = 532.0f, kMoveLampY = 552.6f;
    constexpr float kValueDY = 13.0f;
    constexpr float boxX (int k) { return kFirstBox + kPitch * (float) k; }
    constexpr float middle (int k) { return boxX (k) + 0.5f * kBoxW; }
    constexpr float wayOut (int k) { return boxX (k) + kBoxW + 4.5f; }                                    // where stage k's feedback leaves the row

    void line (juce::Graphics& g, std::initializer_list<juce::Point<float>> pts, float w = 0.9f, float alpha = 1.0f)
    {
        juce::Path p;
        bool first = true;
        for (auto q : pts) { if (first) p.startNewSubPath (q); else p.lineTo (q); first = false; }
        g.setColour (gold().withMultipliedAlpha (alpha));
        g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
    }

    // A flow line: it hops over the lines it only crosses, and small arrows show which way the sound goes.
    struct Arrow { float x, y; char way; };
    void flow (juce::Graphics& g, std::initializer_list<juce::Point<float>> pts, std::initializer_list<juce::Point<float>> hops = {}, std::initializer_list<Arrow> arrows = {})
    {
        constexpr float r = 3.2f, half = juce::MathConstants<float>::halfPi;
        juce::Path p;
        juce::Point<float> last;
        bool first = true;
        for (auto q : pts)
        {
            if (first) { p.startNewSubPath (q); last = q; first = false; continue; }
            const bool across = std::fabs (last.y - q.y) < 0.01f, forward = across ? q.x > last.x : q.y > last.y;
            std::vector<juce::Point<float>> on;
            for (auto h : hops)
                if (across ? (std::fabs (h.y - q.y) < 0.01f && h.x > std::min (last.x, q.x) && h.x < std::max (last.x, q.x))
                           : (std::fabs (h.x - q.x) < 0.01f && h.y > std::min (last.y, q.y) && h.y < std::max (last.y, q.y))) on.push_back (h);
            std::sort (on.begin(), on.end(), [&] (auto a, auto b) { return last.getDistanceFrom (a) < last.getDistanceFrom (b); });
            for (auto h : on)
            {
                const float s = forward ? 1.0f : -1.0f;
                p.lineTo (across ? h.translated (-s * r, 0.0f) : h.translated (0.0f, -s * r));
                if (across) p.addCentredArc (h.x, h.y, r, r, 0.0f, -s * half, s * half);                                  // over the top
                else        p.addCentredArc (h.x, h.y, r, r, 0.0f, forward ? 0.0f : 2.0f * half, forward ? 2.0f * half : 0.0f);   // round the right
            }
            p.lineTo (q);
            last = q;
        }
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (0.9f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
        for (auto a : arrows)
        {
            const float dx = a.way == 'r' ? 1.0f : (a.way == 'l' ? -1.0f : 0.0f), dy = a.way == 'd' ? 1.0f : (a.way == 'u' ? -1.0f : 0.0f);
            juce::Path t;
            t.addTriangle (a.x + 3.4f * dx, a.y + 3.4f * dy, a.x - 2.2f * dx - 2.4f * dy, a.y - 2.2f * dy - 2.4f * dx, a.x - 2.2f * dx + 2.4f * dy, a.y - 2.2f * dy + 2.4f * dx);
            g.fillPath (t);
        }
    }
    void node (juce::Graphics& g, float x, float y, float r = 2.4f)
    {
        g.setColour (panel());
        g.fillEllipse (x - r, y - r, 2.0f * r, 2.0f * r);
        g.setColour (gold());
        g.drawEllipse (x - r, y - r, 2.0f * r, 2.0f * r, 0.9f);
    }
    void box (juce::Graphics& g, float x, float y, float w, float h)
    {
        g.setColour (panel());
        g.fillRoundedRectangle (x, y, w, h, 5.0f);
        g.setColour (gold());
        g.drawRoundedRectangle (x, y, w, h, 5.0f, 0.8f);
    }
    // Level lights: 3 dB each, the top one lights at -3 dB.
    int lit (float level, int n)
    {
        const float db = 20.0f * std::log10 (std::max (1.0e-6f, level));
        return juce::jlimit (0, n, (int) std::floor (db / 3.0f) + n + 1);
    }
    // A group of little lights is collected and drawn in two strokes, the lit and the unlit ones (their corners just rounded).
    struct Lights
    {
        juce::RectangleList<float> on, off;
        void add (float x, float y, float w, float h, bool lit)
        {
            constexpr float c = 0.5f;
            auto& l = lit ? on : off;
            l.addWithoutMerging ({ x + c, y, w - 2.0f * c, h });
            l.addWithoutMerging ({ x, y + c, c, h - 2.0f * c });
            l.addWithoutMerging ({ x + w - c, y + c, c, h - 2.0f * c });
        }
        void draw (juce::Graphics& g)
        {
            g.setColour (text().withAlpha (0.75f)); g.fillRectList (on);
            g.setColour (faint().withAlpha (0.5f)); g.fillRectList (off);
            on.clear(); off.clear();
        }
    };
}

juce::Point<int> SittingRoomPanel::heardLineAt (int k)    { return { (int) middle (k), 175 }; }
juce::Point<int> SittingRoomPanel::feedbackLineAt (int k) { return { (int) wayOut (k), 125 }; }
juce::Point<int> SittingRoomPanel::feedbackReturnAt()     { return { (int) kSum, 112 }; }
juce::Point<int> SittingRoomPanel::movementLineAt()       { return { (int) kFirstKnobX, 505 }; }

// ================================================================================================ the controls

const std::vector<SittingRoomPanel::KnobInfo>& SittingRoomPanel::knobInfo()
{
    static const std::vector<KnobInfo> k = []
    {
        std::vector<KnobInfo> v;
        v.push_back ({ in, kInX, kInY, 22.0f, "IN", false, 277.0f, 60.0f, -1 });
        for (int s = 0; s < sitr::kNumStages; ++s)
        {
            v.push_back ({ stage[s][Level], middle (s), kLevelY, 19.0f, "LEVEL", false, 253.0f, 56.0f, s });
            v.push_back ({ stage[s][Pan],   middle (s), kPanY,   15.0f, "PAN",   true,  319.0f, 50.0f, s });
        }
        auto row = [&v] (const char* id, float x, float r, const char* label, float room, bool bipolar = false) { v.push_back ({ id, x, kRoomKnob, r, label, bipolar, kRoomLabel, room, -1 }); };
        row (first, kFirstKnobX, 22.0f, "STAGE 1", 60.0f);  row (size, 154.0f, 22.0f, "SIZE", 60.0f);      row (uneven, 242.0f, 22.0f, "UNEVEN", 60.0f);
        row (resonance, 318.0f, 22.0f, "RESONANCE", 60.0f); row (tune, 384.0f, 22.0f, "TUNE", 44.0f);
        row (feedback, 472.0f, 22.0f, "FEEDBACK", 60.0f);   row (damp, 536.0f, 22.0f, "DAMP", 60.0f);
        row (breakdown, 706.0f, 20.0f, "BREAKDOWN", 60.0f); row (swell, 772.0f, 20.0f, "SWELL", 52.0f, true); row (width, 830.0f, 20.0f, "WIDTH", 52.0f);
        v.push_back ({ move,        158.0f, kMoveKnob,        17.0f, "MOVE",  true,  kMoveLabel, 56.0f, -1 });
        v.push_back ({ lag,         218.0f, kMoveKnob,        17.0f, "LAG",   false, kMoveLabel, 56.0f, -1 });
        v.push_back ({ lfoRate,     292.0f, kMoveKnob + 2.0f, 16.0f, "RATE",  false, kMoveLabel, 52.0f, -1 });
        v.push_back ({ followGain,  486.0f, kMoveKnob + 2.0f, 16.0f, "GAIN",  false, kMoveLabel, 52.0f, -1 });
        v.push_back ({ followSpeed, 542.0f, kMoveKnob + 2.0f, 16.0f, "SPEED", false, kMoveLabel, 52.0f, -1 });
        v.push_back ({ out, kOutX, kOutY, 22.0f, "OUT", false, 342.0f, 60.0f, -1 });
        v.push_back ({ mix, kOutX, kMixY, 22.0f, "MIX", false, 430.0f, 60.0f, -1 });
        return v;
    }();
    return k;
}

SittingRoomPanel::SittingRoomPanel (SittingRoomAudioProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    shown = proc.readParams();

    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // Header: Zoom
    {
        juce::StringArray zooms;
        for (float z : SittingRoomAudioProcessor::kZooms) zooms.add (juce::String (juce::roundToInt (z * 100.0f)) + "%");
        menus.push_back (std::make_unique<SitrMenu> ("ZOOM", zooms));
        zoomMenu = menus.back().get();
        for (int i = 0; i < zooms.size(); ++i) zoomMenu->addItem ("Zoom " + zooms[i], i + 1);
        zoomMenu->setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
        zoomMenu->setBounds (882, 15, 104, 20);
        zoomMenu->setComponentID ("zoom");
        zoomMenu->onChange = [this]
        {
            const int z = zoomMenu->getSelectedId() - 1;
            if (z >= 0 && onZoomChosen) onZoomChosen (z);
        };
        addAndMakeVisible (*zoomMenu);
    }

    for (const auto& k : knobInfo())
    {
        knobs.push_back (std::make_unique<SitrKnob> (proc.getValueTreeState(), k.id));
        auto& s = *knobs.back();
        const int d = juce::roundToInt (k.r * 2.0f);
        s.setBounds (juce::roundToInt (k.x - k.r), juce::roundToInt (k.y - k.r), d, d);
        s.setComponentID (k.id);
        addAndMakeVisible (s);
    }

    // Which stage goes back: ten lamps on the feedback lane
    {
        const juce::Rectangle<int> r (214, 82, 652, 26);
        std::vector<float> xs;
        for (int k = 0; k < sitr::kNumStages; ++k) xs.push_back (wayOut (k) - (float) r.getX());
        xs.push_back (kAllLamp - (float) r.getX());
        auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (feedbackFrom));
        jassert (prm != nullptr);
        sourceLamps = std::make_unique<SitrSourceLamps> (*prm, std::move (xs), kLane - (float) r.getY());
        sourceLamps->setBounds (r);
        sourceLamps->setComponentID (feedbackFrom);
        addAndMakeVisible (*sourceLamps);
    }
    for (int k = 0; k < sitr::kNumStages; ++k)
        option (stage[k][Heard], juce::String (k + 1), { (int) middle (k) - 16, 180, 32, 14 }, Kind::Stage);

    option (firstSync, "SYNC", { 82, 413, 50, 17 });
    option (sizeSync, "SYNC", { 180, 413, 50, 17 });
    option (keepGoing, "KEEP GOING", { 558, 413, 94, 17 });
    menuFor (movedBy, "", { "OFF", "LFO", "FOLLOWER" }, { 32, 570, 92, 18 });
    menuFor (lfoShape, "", { "SINE", "TRIANGLE", "SAW UP", "SAW DN", "SQUARE", "RND STEP", "RND SMTH" }, { 326, 566, 100, 18 });
    option (lfoSync, "SYNC", { 326, 588, 58, 17 });

    // Presets: Logic's preset menu has the same list
    {
        juce::StringArray shortNames;
        for (const auto& info : sitr::presets::kInfo) shortNames.add (info.shortName);
        menus.push_back (std::make_unique<SitrMenu> ("", shortNames));
        presetMenu = menus.back().get();
        for (int i = 0; i < sitr::presets::kNumPresets; ++i) presetMenu->addItem (sitr::presets::kInfo[i].name, i + 1);
        presetMenu->setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
        presetMenu->setBounds (730, 560, 234, 20);
        presetMenu->setComponentID ("preset");
        presetMenu->onChange = [this]
        {
            const int i = presetMenu->getSelectedId() - 1;
            if (i < 0) return;
            proc.setCurrentProgram (i);
            proc.updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withProgramChanged (true));
        };
        addAndMakeVisible (*presetMenu);
    }

    timerCallback();
    startTimerHz (30);
}

SittingRoomPanel::~SittingRoomPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SittingRoomPanel::option (const char* id, const juce::String& label, juce::Rectangle<int> r, Kind kind)
{
    auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
    jassert (prm != nullptr);
    segments.push_back (std::make_unique<SitrSegments> (*prm, juce::StringArray { label }, kind, kind == Kind::Stage ? 11.0f : 9.5f));
    auto& s = *segments.back();
    s.setBounds (r);
    s.setComponentID (id);
    addAndMakeVisible (s);
}

SitrMenu& SittingRoomPanel::menuFor (const char* id, const juce::String& prefix, juce::StringArray shortNames, juce::Rectangle<int> r, bool compact)
{
    menus.push_back (std::make_unique<SitrMenu> (prefix, std::move (shortNames), compact));
    auto& m = *menus.back();
    m.bind (proc.getValueTreeState(), id);
    m.setBounds (r);
    addAndMakeVisible (m);
    return m;
}

std::vector<SitrMenu*> SittingRoomPanel::getMenus()
{
    std::vector<SitrMenu*> v;
    for (auto& m : menus) v.push_back (m.get());
    return v;
}

void SittingRoomPanel::setLive (const char* id, bool live)
{
    for (auto* c : getChildren())
        if (c->getComponentID() == id) { if (c->isEnabled() != live) c->setEnabled (live); return; }     // drawn dimmed by itself
}

bool SittingRoomPanel::isLive (const char* id) const
{
    for (auto* c : getChildren())
        if (c->getComponentID() == id) return c->isEnabled();
    return true;
}

const std::vector<juce::Rectangle<int>>& SittingRoomPanel::liveAreas()
{
    static const std::vector<juce::Rectangle<int>> areas = []
    {
        std::vector<juce::Rectangle<int>> a;
        for (int k = 0; k < sitr::kNumStages; ++k) a.push_back ({ (int) boxX (k) + 1, (int) kBoxY + 1, (int) kBoxW - 2, (int) kBoxH - 2 });   // the sound in the delay, its time
        a.push_back ({ 26, 140, 20, 82 });                         // the input lights
        a.push_back ({ 919, 119, 32, 130 });                       // the output lights
        a.push_back ({ (int) kLfoLampX - 7, 545, 15, 15 });
        a.push_back ({ (int) kFollowLampX - 7, 545, 15, 15 });
        return a;
    }();
    return areas;
}

juce::Rectangle<int> SittingRoomPanel::valueArea (const KnobInfo& k)
{
    return juce::Rectangle<float> (k.x - 0.5f * k.room, k.labelY + kValueDY - 9.5f, k.room, 12.5f).getSmallestIntegerContainer();
}

void SittingRoomPanel::timerCallback()
{
    shown = proc.readParams();

    // Controls that do nothing at the moment are dimmed.
    const bool lfo = shown.source == sitr::MoveLfo, follower = shown.source == sitr::MoveFollow;
    setLive (move, lfo || follower);
    for (const char* id : { lfoRate, lfoShape, lfoSync }) setLive (id, lfo);
    for (const char* id : { followGain, followSpeed }) setLive (id, follower);
    setLive (tune, shown.resonance > 0.0f);
    setLive (damp, shown.feedback > 0.0f);
    unsigned heard = 0u;
    for (int k = 0; k < sitr::kNumStages; ++k)
    {
        const bool on = shown.stage[k].heard;
        setLive (stage[k][Level], on);
        setLive (stage[k][Pan], on);
        if (on) heard |= 1u << k;
    }

    // The fixed artwork is drawn again only when something in it changes: what is dimmed, or which lines there are.
    const unsigned state = heard | (unsigned) shown.from << 9 | (lfo ? 1u : 0u) << 13 | (follower ? 1u : 0u) << 14 | (shown.resonance > 0.0f ? 1u : 0u) << 15
                         | (shown.feedback > 0.0f ? 1u : 0u) << 16 | (shown.keepGoing ? 1u : 0u) << 17;
    if (state != artworkState) { artworkState = state; backdrop.repaint(); }

    if (presetMenu->getSelectedId() != proc.getCurrentProgram() + 1)
        presetMenu->setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);

    for (const auto& r : liveAreas()) repaint (r);
    // The values and the preset's line are drawn again only when they change.
    const auto& info = knobInfo();
    values.resize (info.size());
    for (size_t i = 0; i < info.size(); ++i)
    {
        const auto t = valueText (info[i]);
        const bool liveNow = isLive (info[i].id);
        if (t != values[i].text || liveNow != values[i].live) { values[i] = { t, liveNow }; repaint (valueArea (info[i])); }
    }
    if (presetShown != proc.getCurrentProgram()) { presetShown = proc.getCurrentProgram(); repaint (presetLineArea()); }
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void SittingRoomPanel::paintBackdrop (juce::Graphics& g)
{
    g.setColour (panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);

    // Header
    textIn (g, "SITTING ROOM", titleFont(), 504.0f, titleBaseline, goldText(), juce::Justification::centred);
    g.setColour (gold());
    g.fillRect (260.0f, 24.6f, ornamentLeftEnd - 260.0f, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, 740.0f - ornamentRightStart, 0.8f);
    g.fillEllipse (258.2f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (738.2f, 23.2f, 3.6f, 3.6f);
    textAt (g, "PARTICLEDOTS", 22.0f, 29.0f, muted(), 11.0f, juce::Justification::centredLeft, false, 2.5f);

    // ---- the flow lines (true connections only)
    // the track through In to chip 1, and past everything to Mix
    flow (g, { { kInX, kTrackY }, { kInX, 294.0f } });
    flow (g, { { kInX, kInY - 22.0f }, { kInX, kRow }, { kFirstBox, kRow } }, {}, { { 120.0f, kRow, 'r' } });
    flow (g, { { kInX, kTrackY }, { kInX, kDry }, { 892.0f, kDry }, { 892.0f, kMixY + 6.0f }, { kOutX - 22.0f, kMixY + 6.0f } }, {}, { { 500.0f, kDry, 'r' } });
    node (g, kInX, kTrackY, 3.4f);
    // from chip to chip
    for (int k = 0; k + 1 < sitr::kNumStages; ++k)
        flow (g, { { boxX (k) + kBoxW, kRow }, { boxX (k + 1), kRow } }, {}, { { boxX (k) + kBoxW + 11.0f, kRow, 'r' } });
    // back to the front: from the chosen stage, or from all nine (only while Feedback is up)
    if (shown.feedback > 0.0f)
    {
        const int from = juce::jlimit (0, sitr::kNumSources - 1, shown.from);
        const bool all = from == sitr::kFromAll;
        flow (g, { { all ? kAllLamp : wayOut (from), kLane }, { kSum, kLane }, { kSum, kRow } }, {}, { { from == 0 ? 200.0f : 262.0f, kLane, 'l' }, { kSum, 124.0f, 'd' } });
        for (int k = 0; k < sitr::kNumStages; ++k)
            if (all || k == from)
            {
                if (k == sitr::kNumStages - 1) flow (g, { { boxX (k) + kBoxW, kRow }, { wayOut (k), kRow }, { wayOut (k), kLane } });
                else { flow (g, { { wayOut (k), kRow }, { wayOut (k), kLane } }); node (g, wayOut (k), kRow); }
            }
        node (g, kSum, kRow);
        g.setColour (panel());                                              // room for the lamps on the lane
        for (int k = 0; k < sitr::kNumSources; ++k)
        {
            const float x = k == sitr::kFromAll ? kAllLamp : wayOut (k);
            if (k <= from) g.fillEllipse (x - 7.0f, kLane - 7.0f, 14.0f, 14.0f);
        }
    }
    // each stage down through Heard, Level and Pan into the mix, on to Mix, Out and the limiter
    int firstHeard = -1;
    for (int k = 0; k < sitr::kNumStages; ++k)
    {
        if (! shown.stage[k].heard) continue;
        const float x = middle (k);
        flow (g, { { x, kBoxY + kBoxH }, { x, 180.0f } });
        flow (g, { { x, 194.0f }, { x, kLevelY - 19.0f } });
        flow (g, { { x, kLevelY + 13.0f }, { x, 244.0f } });
        flow (g, { { x, 270.0f }, { x, kPanY - 15.0f } });
        flow (g, { { x, kPanY + 10.0f }, { x, 309.5f } });
        flow (g, { { x, 336.0f }, { x, kBus } });
        if (firstHeard < 0) firstHeard = k;
    }
    if (firstHeard >= 0)
    {
        flow (g, { { middle (firstHeard), kBus }, { 900.0f, kBus }, { 900.0f, kMixY - 6.0f }, { kOutX - 22.0f, kMixY - 6.0f } }, {}, { { 876.0f, kBus, 'r' } });
        for (int k = firstHeard + 1; k < sitr::kNumStages; ++k) if (shown.stage[k].heard) node (g, middle (k), kBus);
    }
    flow (g, { { kOutX + 22.0f, kMixY }, { kOutX + 31.0f, kMixY }, { kOutX + 31.0f, kOutY }, { kOutX + 22.0f, kOutY } });
    flow (g, { { kOutX, kOutY - 22.0f }, { kOutX, 250.0f } });
    // what moves stage 1
    if (shown.source != sitr::MoveOff) flow (g, { { kFirstKnobX, kMoveY - 7.0f }, { kFirstKnobX, kRoomLabel + 17.0f } }, {}, { { kFirstKnobX, kMoveY - 12.0f, 'u' } });

    // ---- the sections' frames, each with its title set into the top line
    struct Frame { float x, y, w, h; juce::String title; };
    const Frame frames[] = {
        { 14.5f, 66.5f, 98.0f, 302.0f, "INPUT" },
        { 128.5f, 66.5f, 740.0f, 302.0f, "NINE STAGES" },
        { 884.5f, 66.5f, 101.0f, 446.0f, "OUTPUT" },
        { 14.5f, kRoomY, 404.0f, 110.0f, "ROOM" },
        { 430.5f, kRoomY, 226.0f, 110.0f, "FEEDBACK" },
        { 668.5f, kRoomY, 200.0f, 110.0f, "CHIPS + SHAPE" },
        { 14.5f, kMoveY, 682.0f, 110.0f, "MOVEMENT OF STAGE 1" },
        { 708.5f, kMoveY, 277.0f, 110.0f, "PRESETS" } };
    for (const auto& f : frames)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (f.x, f.y, f.w, f.h, 10.0f, 0.9f);
        g.setColour (panel());
        g.fillRect (f.x + 12.0f, f.y - 5.0f, widthOf (f.title, capsFont()) + 12.0f, 10.0f);
        textIn (g, f.title, capsFont(), f.x + 18.0f, f.y + 4.0f, goldText(), juce::Justification::centredLeft);
    }
    for (int k = 0; k < sitr::kNumStages; ++k) box (g, boxX (k), kBoxY, kBoxW, kBoxH);

    // ---- Knob arcs (7:30 round to 4:30) with a dot at each end (and the centre for the two-sided ones), and their labels
    for (const auto& k : knobInfo())
    {
        const float a = isLive (k.id) ? 1.0f : dimAlpha;
        juce::Path arc;
        arc.addCentredArc (k.x, k.y, k.r, k.r, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        g.setColour (gold().withMultipliedAlpha (a));
        g.strokePath (arc, juce::PathStrokeType (0.9f));
        const float d = k.r * 0.70710678f;
        g.fillEllipse (k.x - d - 1.5f, k.y + d - 1.5f, 3.0f, 3.0f);
        g.fillEllipse (k.x + d - 1.5f, k.y + d - 1.5f, 3.0f, 3.0f);
        if (k.bipolar) g.fillEllipse (k.x - 1.5f, k.y - k.r - 1.5f, 3.0f, 3.0f);
        textIn (g, k.label, labelFont(), k.x + 0.5f, k.labelY, text().withMultipliedAlpha (a), juce::Justification::centred);
    }

    // ---- the small texts
    textIn (g, "FEEDBACK FROM", labelFont(), 162.0f, 84.6f, text(), juce::Justification::centredLeft);
    textAt (g, "TRACK", kInX + 7.0f, 337.0f, muted(), 9.0f, juce::Justification::centredLeft, false, 1.2f);
    textAt (g, "DRY", 230.0f, kDry - 4.0f, muted(), 9.0f, juce::Justification::centred, false, 1.2f);
    textAt (g, "LIMITER", kOutX, 94.0f, muted(), 8.5f, juce::Justification::centred, false, 0.8f);
    textAt (g, "ALWAYS ON", kOutX, 107.0f, muted(), 8.5f, juce::Justification::centred, false, 0.8f);
    box (g, 918.0f, 118.0f, 34.0f, 132.0f);
    textAt (g, "100%: AS THE MODULE,", kOutX, 476.0f, muted(), 8.2f);
    textAt (g, "NO DRY SOUND", kOutX, 489.0f, muted(), 8.5f, juce::Justification::centred, false, 0.2f);
    {
        const char* const off[] = { "OFF: WITH", "SILENCE IN, THE", "TAIL DIES AWAY" };
        const char* const on[] = { "ON: SOUNDS", "WITHOUT", "A TRACK" };
        for (int i = 0; i < 3; ++i) textAt (g, shown.keepGoing ? on[i] : off[i], 569.0f, 447.0f + 13.0f * (float) i, muted(), 8.5f, juce::Justification::centredLeft, false, 0.3f);
    }
    textIn (g, "MOVED BY", labelFont(), 78.0f, 606.0f, text(), juce::Justification::centred);
    textIn (g, "LFO", rowFont(), 268.0f, 556.0f, goldText(), juce::Justification::centredLeft);
    textIn (g, "FOLLOWER", rowFont(), 458.0f, 556.0f, goldText(), juce::Justification::centredLeft);
    textAt (g, "SETTINGS NOT IN USE", 578.0f, 580.0f, muted(), 8.5f, juce::Justification::centredLeft, false, 0.3f);
    textAt (g, "ARE DIMMED", 578.0f, 593.0f, muted(), 8.5f, juce::Justification::centredLeft, false, 0.3f);
    for (float x : { 256.0f, 446.0f }) line (g, { { x, 546.0f }, { x, 632.0f } }, 0.6f, 0.7f);
}

// ------------------------------------------------------------------------------------------------ live drawing

juce::String SittingRoomPanel::valueText (const KnobInfo& k) const
{
    if (k.stage >= 0)
    {
        const auto& s = shown.stage[k.stage];
        return k.id == stage[k.stage][Level] ? levelText (s.level) : panText (s.pan);
    }
    if (k.id == in) return levelText (shown.in);
    if (k.id == first) return timeText (sitr::kFirst, shown.first, shown.firstSync, proc.getTempo());
    if (k.id == size) return timeText (sitr::kSize, shown.size, shown.sizeSync, proc.getTempo());
    if (k.id == uneven) return percentText (shown.uneven);
    if (k.id == resonance) return percentText (shown.resonance);
    if (k.id == tune) return hzText (sitr::tuneHz (shown.tune));
    if (k.id == feedback) return percentText (shown.feedback);
    if (k.id == damp) return hzText (sitr::dampHz (shown.damp));
    if (k.id == breakdown) return percentText (shown.breakdown);
    if (k.id == swell) return signedPercentText (shown.swell);
    if (k.id == width) return percentText (shown.width);
    if (k.id == move) return moveText (shown.move);
    if (k.id == lag) return msText (sitr::lagMs (shown.lag));
    if (k.id == lfoRate) return rateText (shown.lfoRate, shown.lfoSync);
    if (k.id == followGain) return followGainText (shown.followGain);
    if (k.id == followSpeed) return msText (sitr::followMs (shown.followSpeed));
    if (k.id == mix) return percentText (shown.mix);
    return levelText (shown.out);
}

void SittingRoomPanel::paintOverChildren (juce::Graphics& g)
{
    const auto& eng = proc.getEngine();

    // (each part is skipped when it is not being redrawn)
    const auto& info = knobInfo();
    for (size_t i = 0; i < info.size() && i < values.size(); ++i)
        if (g.clipRegionIntersects (valueArea (info[i])))
            textAt (g, values[i].text, info[i].x, info[i].labelY + kValueDY, muted().withMultipliedAlpha (values[i].live ? 1.0f : dimAlpha), 9.5f);

    // What is in the nine delays: the sound walks from left to right through each box and on into the next
    {
        juce::RectangleList<float> bars, lines;
        const float w = kBoxW - 8.0f, mid = kRow - 7.0f;
        const int n = sitr::Engine::kMemoryBars;
        for (int k = 0; k < sitr::kNumStages; ++k)
        {
            const float x0 = boxX (k) + 4.0f;
            for (int i = 0; i < n; ++i)
            {
                const float h = 2.0f * std::round (13.0f * std::sqrt (std::min (1.0f, eng.memoryBar (k, i))) / 2.0f);
                if (h > 0.3f) bars.addWithoutMerging ({ x0 + w * ((float) i + 0.5f) / (float) n - 0.7f, mid - h, 1.4f, 2.0f * h });
            }
            lines.addWithoutMerging ({ x0, mid - 0.25f, w, 0.5f });
        }
        g.setColour (text().withAlpha (0.55f)); g.fillRectList (bars);
        g.setColour (text().withAlpha (0.35f)); g.fillRectList (lines);
        // how long each delay really is right now
        for (int k = 0; k < sitr::kNumStages; ++k)
        {
            char buf[32];
            sitr::formatSeconds (eng.delayNow (k), buf, (int) sizeof (buf));
            textAt (g, buf, middle (k), kBoxY + kBoxH - 5.0f, text(), 9.5f, juce::Justification::centred, true);
        }
    }

    Lights input, output;
    for (int c = 0; c < 2; ++c)
    {
        const int i = lit (eng.inPeak (c), 10), o = lit (eng.outPeak (c), 15);
        for (int k = 0; k < 10; ++k) input.add (28.0f + 10.0f * (float) c, 214.0f - 8.0f * (float) k, 6.0f, 5.5f, k < i);
        for (int k = 0; k < 15; ++k) output.add (926.0f + 12.0f * (float) c, 239.0f - 8.0f * (float) k, 6.0f, 5.5f, k < o);
    }
    input.draw (g); output.draw (g);

    // Movement: the LFO's lamp lights in its upper half (so it blinks at its rate), the follower's while the track is loud
    drawLamp (g, kLfoLampX, kMoveLampY, shown.source == sitr::MoveLfo && eng.lfoNow() > 0.0f, 2.6f);
    drawLamp (g, kFollowLampX, kMoveLampY, shown.source == sitr::MoveFollow && eng.followNow() > 0.5f, 2.6f);

    if (g.clipRegionIntersects (presetLineArea()))
        textAt (g, sitr::presets::kInfo[juce::jlimit (0, sitr::presets::kNumPresets - 1, proc.getCurrentProgram())].line, 847.0f, 604.0f, text(), 9.5f);
}

// ================================================================================================ editor

SittingRoomAudioProcessorEditor::SittingRoomAudioProcessorEditor (SittingRoomAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void SittingRoomAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = SittingRoomAudioProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void SittingRoomAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (window());
}

void SittingRoomAudioProcessorEditor::resized()
{
    const float s = (float) getWidth() / (float) panelW;
    panel.setTransform (juce::AffineTransform::scale (s));
}
