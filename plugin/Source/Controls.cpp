#include "Controls.h"
#include <SitrFontData.h>

using namespace SitrStyle;

// ------------------------------------------------------------------------------------------------ fonts (as Anamnesis)

namespace
{
    juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
    struct Faces
    {
        juce::Typeface::Ptr regular = load (SitrFontData::SpaceGroteskRegular_ttf, SitrFontData::SpaceGroteskRegular_ttfSize);
        juce::Typeface::Ptr medium  = load (SitrFontData::SpaceGroteskMedium_ttf, SitrFontData::SpaceGroteskMedium_ttfSize);
        juce::Typeface::Ptr title   = load (SitrFontData::MarcellusRegular_ttf, SitrFontData::MarcellusRegular_ttfSize);
    };
    Faces& faces() { static Faces f; return f; }

    juce::Font make (juce::Typeface::Ptr face, float size, float spacing)
    {
        // If a font could not be read for any reason, fall back to the system font rather than draw nothing.
        juce::FontOptions o = face != nullptr ? juce::FontOptions (face) : juce::FontOptions();
        juce::Font f (o.withPointHeight (size));
        if (spacing > 0.0f)
            f = f.withExtraKerningFactor (spacing / f.getHeight());
        return f;
    }
}

juce::Font SitrStyle::font (float size, bool medium, float spacing)
{
    return make (medium ? faces().medium : faces().regular, size, spacing);
}

juce::Font SitrStyle::titleFont()
{
    return make (faces().title, titleSize, 8.0f);
}

// ------------------------------------------------------------------------------------------------ look

SitrLookAndFeel::SitrLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, menu());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, lampFill());
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    setColour (juce::ComboBox::textColourId, text());
    setColour (juce::ComboBox::backgroundColourId, panel());
    setColour (juce::ComboBox::outlineColourId, gold());
    setColour (juce::ComboBox::arrowColourId, gold());
    setColour (juce::BubbleComponent::backgroundColourId, menu());
    setColour (juce::BubbleComponent::outlineColourId, gold());
    setColour (juce::TooltipWindow::textColourId, text());
    setColour (juce::Label::textColourId, text());
}

void SitrLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                      juce::Slider&)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float u = juce::jmin (r.getWidth(), r.getHeight()) / 62.0f;     // one panel unit of a full-size knob
    const auto c = r.getCentre();
    auto disc = [&] (float radius, juce::Colour fill, juce::Colour line, float lw)
    {
        g.setColour (fill);
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (line);
        g.drawEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, lw);
    };
    disc (22.0f * u, skirt(), skirtLine(), 1.2f * u);
    disc (16.0f * u, cap(), capLine(), 0.8f * u);

    const float a = start + pos * (end - start);
    const float sx = std::sin (a), sy = -std::cos (a);
    juce::Path p;
    p.startNewSubPath (c.x + 5.0f * u * sx, c.y + 5.0f * u * sy);
    p.lineTo (c.x + 15.0f * u * sx, c.y + 15.0f * u * sy);
    g.setColour (pointer());
    g.strokePath (p, juce::PathStrokeType (2.0f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void SitrLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.8f);
    auto* m = dynamic_cast<SitrMenu*> (&box);
    const bool compact = m != nullptr && m->isCompact();
    const float cs = compact ? 2.6f : 3.5f;                       // the chevron's half width
    juce::Path chevron;
    const float cx = (float) w - (compact ? 7.5f : 10.0f), cy = (float) h * 0.5f;
    chevron.startNewSubPath (cx - cs, cy - cs * 0.57f);
    chevron.lineTo (cx, cy + cs * 0.57f);
    chevron.lineTo (cx + cs, cy - cs * 0.57f);
    g.strokePath (chevron, juce::PathStrokeType (0.9f));
    if (m != nullptr)
    {
        const RecordAt at (box.getPosition().toFloat());
        textIn (g, m->shownText(), m->menuFont(), compact ? 7.0f : 9.0f, cy + (compact ? 3.0f : 3.5f), text(), juce::Justification::centredLeft);
    }
}

void SitrLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    if (dynamic_cast<SitrMenu*> (&box) != nullptr) { label.setBounds (0, 0, 0, 0); return; }   // drawn by drawComboBox
    label.setBorderSize (juce::BorderSize<int> (0));
    label.setBounds (0, 0, box.getWidth() - 14, box.getHeight());
    label.setJustificationType (juce::Justification::centred);
    label.setFont (font (11.0f, false, 1.0f));
}

// ------------------------------------------------------------------------------------------------ knob

SitrKnob::SitrKnob (juce::AudioProcessorValueTreeState& state, const char* paramId)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    setPopupDisplayEnabled (true, true, nullptr);
    setVelocityModeParameters (0.6, 1, 0.0, true, juce::ModifierKeys::shiftModifier);   // hold Shift for fine moves
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *this);
    if (auto* p = state.getParameter (paramId))
        setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));   // double-click: back to default
}

// ------------------------------------------------------------------------------------------------ switches

SitrSegments::SitrSegments (juce::RangedAudioParameter& p, juce::StringArray l, Kind k, float size)
    : param (p), labels (std::move (l)), kind (k), textSize (size),
      attachment (p, [this] (float v) { selected = juce::roundToInt (v); repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

void SitrSegments::paint (juce::Graphics& g)
{
    if (! isEnabled())
    {
        g.beginTransparencyLayer (dimAlpha);
        paintSwitch (g);
        g.endTransparencyLayer();
        return;
    }
    paintSwitch (g);
}

void SitrSegments::paintSwitch (juce::Graphics& g)
{
    const RecordAt at (getPosition().toFloat());
    const auto b = getLocalBounds().toFloat();
    const int n = labels.size();
    const auto f = font (textSize, false, 1.1f);

    switch (kind)
    {
        case Kind::Option:
        {
            const bool on = selected == 1;
            drawLamp (g, b.getX() + 8.0f, b.getCentreY(), on, on ? 3.2f : 3.0f);
            if (labels[0].isNotEmpty())
                textIn (g, labels[0], font (textSize, false, 1.2f), b.getX() + 17.0f, b.getCentreY() + 3.5f,
                        on ? text() : soft(), juce::Justification::centredLeft);
            return;
        }

        case Kind::Stage:
        {
            const bool on = selected == 1;
            drawLamp (g, b.getX() + 9.0f, b.getCentreY(), on, 3.2f);
            textIn (g, labels[0], font (textSize, true), b.getX() + 19.0f, b.getCentreY() + 4.0f, on ? text() : soft(), juce::Justification::centredLeft);
            return;
        }

        case Kind::Pill:
        {
            const auto r = b.reduced (0.5f);
            g.setColour (gold());
            g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.7f);
            const float cw = r.getWidth() / (float) n;
            for (int i = 1; i < n; ++i)
                g.fillRect (r.getX() + cw * (float) i - 0.35f, r.getY() + 0.5f, 0.7f, r.getHeight() - 1.0f);
            for (int i = 0; i < n; ++i)
            {
                const bool on = selected == i;
                const float cx = r.getX() + cw * ((float) i + 0.5f), cy = r.getCentreY();
                const float tw = widthOf (labels[i], f);
                const float shift = on ? 4.0f : 0.0f;                       // room for the lamp in front
                textIn (g, labels[i], f, cx + shift, cy + 3.5f, on ? text() : muted(), juce::Justification::centred);
                if (on) drawLamp (g, cx + shift - tw * 0.5f - 6.5f, cy, true, 2.2f);
            }
            return;
        }
    }
}

void SitrSegments::press()
{
    if (! isEnabled() || ! isToggle()) return;
    attachment.setValueAsCompleteGesture (selected == 1 ? 0.0f : 1.0f);
}

void SitrSegments::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    if (isToggle()) { press(); return; }
    const int n = labels.size();
    const int i = juce::jlimit (0, n - 1, (int) ((float) e.x / (float) getWidth() * (float) n));
    attachment.setValueAsCompleteGesture ((float) i);
}

// ------------------------------------------------------------------------------------------------ feedback lamps

SitrSourceLamps::SitrSourceLamps (juce::RangedAudioParameter& p, std::vector<float> places, float height)
    : xs (std::move (places)), y (height),
      attachment (p, [this] (float v) { selected = juce::jlimit (0, (int) xs.size() - 1, juce::roundToInt (v)); repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

void SitrSourceLamps::paint (juce::Graphics& g)
{
    const RecordAt at (getPosition().toFloat());
    static const auto f = font (9.0f), wide = font (9.0f, false, 1.0f);
    for (int i = 0; i < (int) xs.size(); ++i)
    {
        const bool on = i == selected;
        const bool last = i == (int) xs.size() - 1;
        drawLamp (g, xs[(size_t) i], y, on, 3.2f);
        const auto c = on ? text() : muted();
        if (last) textIn (g, "ALL", wide, xs[(size_t) i] + 0.5f, y - 9.0f, c, juce::Justification::centred);
        else      textIn (g, juce::String (i + 1), f, xs[(size_t) i] + 8.0f, y - 3.0f, c, juce::Justification::centredLeft);
    }
}

int SitrSourceLamps::nearest (float x) const
{
    int best = 0;
    for (int i = 1; i < (int) xs.size(); ++i) if (std::fabs (xs[(size_t) i] - x) < std::fabs (xs[(size_t) best] - x)) best = i;
    return best;
}

void SitrSourceLamps::choose (int index) { attachment.setValueAsCompleteGesture ((float) index); }

// ------------------------------------------------------------------------------------------------ menus

SitrMenu::SitrMenu (juce::String p, juce::StringArray s, bool c) : prefix (std::move (p)), compact (c), shortNames (std::move (s)) {}

void SitrMenu::bind (juce::AudioProcessorValueTreeState& state, const char* paramId)
{
    if (auto* prm = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramId)))
    {
        clear (juce::dontSendNotification);
        addItemList (prm->choices, 1);                   // the pop-up shows the full names
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, paramId, *this);
    }
    setComponentID (paramId);
}

juce::String SitrMenu::shownTextFor (int index) const
{
    const auto s = juce::isPositiveAndBelow (index, shortNames.size()) ? shortNames[index] : juce::String();
    return prefix.isEmpty() ? s : prefix + " " + s;
}

juce::String SitrMenu::shownText() const { return shownTextFor (getSelectedItemIndex()); }
