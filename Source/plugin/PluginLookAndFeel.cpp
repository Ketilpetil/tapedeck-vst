#include "PluginLookAndFeel.h"
#include "../app/SovietTheme.h"
#include <cmath>

namespace tr {

namespace {
juce::Font monoFont (float size, bool bold = false)
{
    return juce::Font ("Menlo", size, bold ? juce::Font::bold : juce::Font::plain);
}
} // namespace

PluginLookAndFeel::PluginLookAndFeel()
{
    using namespace theme;

    setColour (juce::ResizableWindow::backgroundColourId, bgDeep);
    setColour (juce::Label::textColourId, text);
    setColour (juce::Label::outlineWhenEditingColourId, amber);

    setColour (juce::TextButton::buttonColourId, panelAlt);
    setColour (juce::TextButton::buttonOnColourId, amber);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::black);

    setColour (juce::ToggleButton::textColourId, text);
    setColour (juce::ToggleButton::tickColourId, amber);
    setColour (juce::ToggleButton::tickDisabledColourId, textDim);

    setColour (juce::Slider::backgroundColourId, panel);
    setColour (juce::Slider::trackColourId, line);
    setColour (juce::Slider::thumbColourId, amber);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxBackgroundColourId, panel);
    setColour (juce::Slider::textBoxOutlineColourId, line);

    setColour (juce::TooltipWindow::backgroundColourId, panel);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, amber);
}

void PluginLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                               const juce::Colour&, bool highlighted, bool down)
{
    using namespace theme;
    const auto r = button.getLocalBounds().toFloat();
    const bool on = button.getToggleState();
    const float rad = juce::jmin (6.0f, r.getHeight() * 0.25f);

    auto plate = r.reduced (1.0f);
    if (down)
        plate.translate (0.0f, 1.0f);

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (r.reduced (1.0f).translated (0.0f, 1.5f), rad);

    juce::ColourGradient grad (panelAlt.brighter (0.16f), plate.getX(), plate.getY(),
                                panelAlt.darker (down ? 0.35f : 0.18f), plate.getX(), plate.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (plate, rad);

    if (on)
    {
        g.setColour (button.findColour (juce::TextButton::buttonOnColourId).withAlpha (0.88f));
        g.fillRoundedRectangle (plate, rad);
    }

    g.setColour (on ? amberHot : line);
    g.drawRoundedRectangle (plate, rad, on ? 2.0f : 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawLine (plate.getX() + 2.0f, plate.getY() + 1.0f, plate.getRight() - 2.0f, plate.getY() + 1.0f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawLine (plate.getX() + 2.0f, plate.getBottom() - 1.0f, plate.getRight() - 2.0f, plate.getBottom() - 1.0f, 1.0f);

    if (on)
    {
        const float lx = plate.getCentreX(), ly = plate.getY() + 3.5f;
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (lx - 2.6f, ly - 2.6f, 5.2f, 5.2f);
    }
    else if (highlighted)
    {
        g.setColour (amber.withAlpha (0.7f));
        g.fillEllipse (plate.getCentreX() - 1.6f, plate.getY() + 3.5f - 1.6f, 3.2f, 3.2f);
    }
}

void PluginLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                           bool highlighted, bool down)
{
    // Hardware-knapp uten tickbox: samme plate som drawButtonBackground + sentrert tekst
    drawButtonBackground (g, button, button.findColour (juce::TextButton::buttonColourId), highlighted, down);
    g.setFont (monoFont (10.5f));
    const bool on = button.getToggleState();
    g.setColour (button.findColour (on ? juce::TextButton::textColourOnId
                                       : juce::TextButton::textColourOffId)
                     .withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
    auto r = button.getLocalBounds().reduced (2);
    g.drawText (button.getButtonText(), on ? r.withTrimmedTop (3) : r, juce::Justification::centred, true);
}

void PluginLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    using namespace theme;
    g.setFont (monoFont (10.5f));
    const bool on = button.getToggleState();
    g.setColour (button.findColour (on ? juce::TextButton::textColourOnId
                                       : juce::TextButton::textColourOffId)
                     .withMultipliedAlpha (button.isEnabled() ? 1.0f : 0.5f));
    const int yIndent = juce::jmin (4, button.getHeight() / 6);
    const auto r = button.getLocalBounds().reduced (yIndent);
    g.drawText (button.getButtonText(), on ? r.withTrimmedTop (3) : r, juce::Justification::centred, true);
}

void PluginLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float, float,
                                           juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style == juce::Slider::LinearVertical)
    {
        using namespace theme;
        const float cx = x + width * 0.5f;
        // spor: 10 px bredt
        const float trackW = 10.0f;
        g.setColour (inset);
        g.fillRoundedRectangle (cx - trackW * 0.5f, (float) y, trackW, (float) height, 5.0f);
        g.setColour (line);
        g.drawRoundedRectangle (cx - trackW * 0.5f, (float) y, trackW, (float) height, 5.0f, 1.0f);
        // ticks
        g.setColour (textDim.withAlpha (0.6f));
        for (int i = 0; i <= 10; ++i)
        {
            const float ty = (float) y + (float) height * i / 10.0f;
            g.drawLine (cx - trackW * 0.5f - 3.0f, ty, cx - trackW * 0.5f - 1.0f, ty, 1.0f);
            g.drawLine (cx + trackW * 0.5f + 1.0f, ty, cx + trackW * 0.5f + 3.0f, ty, 1.0f);
        }
        // cap: 18 px bred (ca. 3 px luft til kantene i et 24 px spor), 12 px høy
        const float capW = juce::jmin (18.0f, (float) width - 4.0f);
        const float fh = 12.0f;
        const auto cap = juce::Rectangle<float> (cx - capW * 0.5f, sliderPos - fh * 0.5f, capW, fh);
        juce::ColourGradient hg (panelAlt.brighter (0.3f), cap.getX(), cap.getY(),
                                 panelAlt.darker (0.3f), cap.getX(), cap.getBottom(), false);
        g.setGradientFill (hg);
        g.fillRoundedRectangle (cap, 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (cap, 2.0f, 1.2f);
        g.setColour (amberHot);
        g.fillRect (cx - capW * 0.32f, sliderPos - 1.5f, capW * 0.64f, 3.0f);
        (void) slider;
        return;
    }
    if (style == juce::Slider::LinearHorizontal)
    {
        using namespace theme;
        const float cy = y + height * 0.5f;
        // spor: 10 px høyt
        const float trackH = 10.0f;
        g.setColour (inset);
        g.fillRoundedRectangle ((float) x, cy - trackH * 0.5f, (float) width, trackH, 5.0f);
        g.setColour (line);
        g.drawRoundedRectangle ((float) x, cy - trackH * 0.5f, (float) width, trackH, 5.0f, 1.0f);
        g.setColour (textDim.withAlpha (0.6f));
        for (int i = 0; i <= 10; ++i)
        {
            const float tx = (float) x + (float) width * i / 10.0f;
            g.drawLine (tx, cy - trackH * 0.5f - 3.0f, tx, cy - trackH * 0.5f - 1.0f, 1.0f);
            g.drawLine (tx, cy + trackH * 0.5f + 1.0f, tx, cy + trackH * 0.5f + 3.0f, 1.0f);
        }
        // cap: 12 px bred, 18 px høy
        const float capW = 12.0f, capH = juce::jmin (18.0f, (float) height - 2.0f);
        const auto cap = juce::Rectangle<float> (sliderPos - capW * 0.5f, cy - capH * 0.5f, capW, capH);
        juce::ColourGradient hg (panelAlt.brighter (0.3f), cap.getX(), cap.getY(),
                                 panelAlt.darker (0.3f), cap.getX(), cap.getBottom(), false);
        g.setGradientFill (hg);
        g.fillRoundedRectangle (cap, 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (cap, 2.0f, 1.2f);
        g.setColour (amberHot);
        g.fillRect (sliderPos - 1.5f, cy - capH * 0.32f, 3.0f, capH * 0.64f);
        (void) slider;
        return;
    }
    juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0.0f, 0.0f, style, slider);
}

void PluginLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPosProportional, float rotaryStartAngle,
                                           float rotaryEndAngle, juce::Slider& slider)
{
    using namespace theme;
    const float cx = x + width * 0.5f;
    const float cy = y + height * 0.5f;
    const float radius = juce::jmin (width, height) * 0.5f - 3.0f;
    if (radius < 3.0f)
        return;

    const float arcR = radius + 2.5f;
    const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
    juce::Path arcBg, arcFg;
    arcBg.addCentredArc (cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    arcFg.addCentredArc (cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, angle, true);
    g.setColour (bgDeep);
    g.strokePath (arcBg, juce::PathStrokeType (3.0f));
    g.setColour (amber);
    g.strokePath (arcFg, juce::PathStrokeType (3.0f));
    for (float a : { rotaryStartAngle, rotaryEndAngle })
    {
        g.setColour (textDim);
        g.drawLine (cx + std::sin (a) * (arcR - 3.0f), cy - std::cos (a) * (arcR - 3.0f),
                    cx + std::sin (a) * (arcR + 3.0f), cy - std::cos (a) * (arcR + 3.0f), 1.5f);
    }

    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (cx - radius + 1.5f, cy - radius + 2.5f, radius * 2.0f, radius * 2.0f);

    juce::ColourGradient body (panelAlt.brighter (0.35f), cx - radius * 0.5f, cy - radius * 0.6f,
                               panelAlt.darker (0.45f), cx + radius * 0.6f, cy + radius * 0.7f, false);
    g.setGradientFill (body);
    g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

    const int knurl = 28;
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    for (int i = 0; i < knurl; ++i)
    {
        const float a = (float) i / knurl * juce::MathConstants<float>::twoPi;
        const float c = std::cos (a), s = std::sin (a);
        g.drawLine (cx + c * (radius - 1.0f), cy + s * (radius - 1.0f),
                    cx + c * (radius - 3.5f), cy + s * (radius - 3.5f), 1.2f);
    }

    g.setColour (line.darker (0.3f));
    g.drawEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 1.2f);

    const float capR = radius * 0.62f;
    juce::ColourGradient cap (panelAlt.brighter (0.22f), cx - capR * 0.5f, cy - capR * 0.6f,
                              panelAlt.darker (0.2f), cx + capR * 0.6f, cy + capR * 0.7f, false);
    g.setGradientFill (cap);
    g.fillEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
    g.setColour (line);
    g.drawEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.0f);

    const float px = cx + std::sin (angle) * (radius - 4.5f);
    const float py = cy - std::cos (angle) * (radius - 4.5f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawLine (cx + 0.8f, cy + 0.8f, px + 0.8f, py + 0.8f, 3.0f);
    g.setColour (slider.isEnabled() ? amberHot : textDim);
    g.drawLine (cx, cy, px, py, 2.2f);
}

} // namespace tr
