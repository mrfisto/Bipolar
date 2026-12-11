#pragma once
// Colours and the look of knobs/buttons for the Bipolar UI.
#include <juce_gui_basics/juce_gui_basics.h>

namespace bp::theme
{
inline const juce::Colour background { 0xff121419 };
inline const juce::Colour grid       { 0xff1d2027 };
inline const juce::Colour panel      { 0xff1a1d23 };
inline const juce::Colour nodeBody   { 0xff22252d };
inline const juce::Colour nodeTitle  { 0xff2c3039 };
inline const juce::Colour border     { 0xff3a3f4b };
inline const juce::Colour text       { 0xffd9dde6 };
inline const juce::Colour textDim    { 0xff858c9c };
inline const juce::Colour accent     { 0xff9b7dff };   // selection, knob values
inline const juce::Colour audio      { 0xff4fc3f7 };   // audio cables and ports
inline const juce::Colour cv         { 0xffffb74d };   // CV cables and ports
inline const juce::Colour on         { 0xff66e08a };   // node active
inline const juce::Colour error      { 0xffff6b6b };

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, background);
        setColour (juce::Label::textColourId, text);
        setColour (juce::TextButton::buttonColourId, nodeTitle);
        setColour (juce::TextButton::buttonOnColourId, accent.withAlpha (0.8f));
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        setColour (juce::ComboBox::backgroundColourId, nodeTitle);
        setColour (juce::ComboBox::outlineColourId, border);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::arrowColourId, textDim);
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.5f));
        setColour (juce::PopupMenu::headerTextColourId, textDim);
        setColour (juce::BubbleComponent::backgroundColourId, panel);
        setColour (juce::BubbleComponent::outlineColourId, border);
        setColour (juce::TooltipWindow::textColourId, text);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (11.0f); }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (4, 1, box.getWidth() - 14, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
        label.setMinimumHorizontalScale (0.8f);
    }
    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId)); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (box.findColour (juce::ComboBox::outlineColourId)); g.drawRoundedRectangle (r, 4.0f, 1.0f);
        juce::Path arrow;
        const float ax = (float) w - 8.0f, ay = (float) h * 0.5f;
        arrow.addTriangle (ax - 3.0f, ay - 1.5f, ax + 3.0f, ay - 1.5f, ax, ay + 2.5f);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId)); g.fillPath (arrow);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        const float size = juce::jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (size, size);
        const auto c = r.getCentre();
        const float rad = size * 0.5f;
        const float ang = a0 + pos * (a1 - a0);
        const auto col = s.findColour (juce::Slider::rotarySliderFillColourId, true);

        juce::Path bg; bg.addCentredArc (c.x, c.y, rad - 2, rad - 2, 0, a0, a1, true);
        g.setColour (border); g.strokePath (bg, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Bipolar ranges (e.g. pan -1..+1) start the arc from the centre.
        const bool fromCentre = s.getMinimum() < 0.0 && s.getMaximum() > 0.0 && s.getProperties()["bipolar"];
        const float start = fromCentre ? a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0) : a0;
        juce::Path val; val.addCentredArc (c.x, c.y, rad - 2, rad - 2, 0, juce::jmin (start, ang), juce::jmax (start, ang), true);
        g.setColour (col); g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (nodeTitle.brighter (0.15f)); g.fillEllipse (r.reduced (6.0f));
        const juce::Point<float> tip (c.x + (rad - 9) * std::sin (ang), c.y - (rad - 9) * std::cos (ang));
        g.setColour (text); g.drawLine (juce::Line<float> (c, tip), 2.0f);
    }
};

inline juce::String formatValue (float v, const juce::String& unit)
{
    juce::String s;
    if (unit == "Hz" && v >= 1000.0f) return juce::String (v / 1000.0f, 2) + " kHz";
    const float a = std::abs (v);
    s = a >= 100.0f ? juce::String (juce::roundToInt (v)) : a >= 10.0f ? juce::String (v, 1) : juce::String (v, 2);
    return unit.isEmpty() ? s : s + " " + unit;
}
} // namespace bp::theme
