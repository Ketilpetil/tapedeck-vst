#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include "../core/TrTheme.h"

// "Soviet wave"-palett v2: slate/blå-grå flater utgått fra #2f363c (roligere enn
// oliven, bedre kontrast), khaki-tekst, rav-farget CRT-aksent, mursteinsrød.
// Monospace typografi settes i SovietLookAndFeel (Menlo).
namespace tr::theme {

// Mutable globale: endres av applyPalette() ved temabyte (lastes fra .trtheme
// eller innebygde temaer). Alle paint()-rutiner leser dem ved tegnetid.
inline juce::Colour bgDeep   { 0xff14171b }; // vindusbakgrunn
inline juce::Colour timeline { 0xff0e1114 }; // tidslinje
inline juce::Colour panel    { 0xff2f363c }; // sporhoder / paneler (basefarge)
inline juce::Colour panelAlt { 0xff3b434d }; // knapper / felter
inline juce::Colour line     { 0xff4d5661 }; // rammer / linjer
inline juce::Colour inset    { 0xff171b20 }; // innfelte felter (bølgeform, rutenett)
inline juce::Colour text     { 0xffdcd8c8 }; // khaki-tekst
inline juce::Colour textDim  { 0xff8e939c }; // dempet tekst
inline juce::Colour amber    { 0xffd9962e }; // CRT-rav (aksent)
inline juce::Colour amberHot { 0xffffb347 };
inline juce::Colour brick    { 0xffb0532f }; // mute/rød

inline juce::String currentThemeName { "Soviet wave" };

// Setter alle palettfarger fra en core-palett (f.eks. parset fra .trtheme).
inline void applyPalette (const tr::ThemePalette& p)
{
    currentThemeName = p.name;
    bgDeep   = juce::Colour (p.bgDeep);
    timeline = juce::Colour (p.timeline);
    panel    = juce::Colour (p.panel);
    panelAlt = juce::Colour (p.panelAlt);
    line     = juce::Colour (p.line);
    inset    = juce::Colour (p.inset);
    text     = juce::Colour (p.text);
    textDim  = juce::Colour (p.textDim);
    amber    = juce::Colour (p.amber);
    amberHot = juce::Colour (p.amberHot);
    brick    = juce::Colour (p.brick);
}

// Bygger en core-palett av nåværende globale farger (for lagring som .trtheme).
inline tr::ThemePalette currentPalette()
{
    tr::ThemePalette p;
    p.name = currentThemeName;
    p.bgDeep   = bgDeep.getARGB();   p.timeline = timeline.getARGB();
    p.panel    = panel.getARGB();    p.panelAlt = panelAlt.getARGB();
    p.line     = line.getARGB();     p.inset    = inset.getARGB();
    p.text     = text.getARGB();     p.textDim  = textDim.getARGB();
    p.amber    = amber.getARGB();    p.amberHot = amberHot.getARGB();
    p.brick    = brick.getARGB();
    return p;
}

// Tegner transformator-symbolet (to spoler mot hverandre + to kjernelinjer med
// tilførsler) — samme motiv som app-ikonet (Resources/appicon_*.png).
inline void drawTransformerSymbol (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour col)
{
    auto r = area.toFloat();
    auto U = [&r] (float x, float y) { return juce::Point<float> (r.getX() + x * r.getWidth(), r.getY() + y * r.getHeight()); };
    juce::Path p;
    auto seg = [&] (float x1, float y1, float x2, float y2)
    {
        p.startNewSubPath (U (x1, y1));
        p.addLineSegment (juce::Line<float> (U (x1, y1), U (x2, y2)), false);
    };
    seg (0.14, 0.205f, 0.44f, 0.205f);
    seg (0.14, 0.795f, 0.44f, 0.795f);
    seg (0.56f, 0.205f, 0.86f, 0.205f);
    seg (0.56f, 0.795f, 0.86f, 0.795f);
    seg (0.478f, 0.12f, 0.478f, 0.88f);
    seg (0.522f, 0.12f, 0.522f, 0.88f);
    const float rad = r.getHeight() * 0.59f / 8.0f; // 4 buler per spole
    for (int k = 0; k < 4; ++k)
    {
        const float cy = r.getY() + r.getHeight() * (0.205f + 0.07375f + k * 0.1475f);
        const float cxL = r.getX() + r.getWidth() * 0.44f;
        const float cxR = r.getX() + r.getWidth() * 0.56f;
        // JUCE 8: 0 rad = 12 o'lokke, positiv vinkel med klokken.
        p.addArc (cxL - rad, cy - rad, 2 * rad, 2 * rad,
                  juce::MathConstants<float>::pi, 2.0f * juce::MathConstants<float>::pi, true); // venstre bul (bunnen -> venstre -> toppen)
        p.addArc (cxR - rad, cy - rad, 2 * rad, 2 * rad,
                  0.0f, juce::MathConstants<float>::pi, true); // høyre bul (toppen -> høyre -> bunnen)
    }
    g.setColour (col);
    g.strokePath (p, juce::PathStrokeType (r.getWidth() * 0.052f,
                                            juce::PathStrokeType::curved,
                                            juce::PathStrokeType::rounded));
}

// Skruehode i hvert hjørne av et panel — klassisk hardware-detalj.
inline void drawScrews (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour col)
{
    const int m = 5, d = 7;
    for (auto p : { r.getTopLeft() + juce::Point<int> (m, m), r.getTopRight() + juce::Point<int> (-m - d, m),
                    r.getBottomLeft() + juce::Point<int> (m, -m - d), r.getBottomRight() + juce::Point<int> (-m - d, -m - d) })
    {
        g.setColour (col.darker (0.5f));
        g.fillEllipse ((float) p.getX(), (float) p.getY(), (float) d, (float) d);
        g.setColour (col.brighter (0.25f));
        g.fillEllipse ((float) p.getX() + 0.5f, (float) p.getY() + 0.5f, (float) d - 1.5f, (float) d - 1.5f);
        // skrutrekkspor (tilfeldig vinkel per hjørne — stabilt via koordinater)
        const float a = (float) ((p.getX() * 31 + p.getY() * 17) % 628) / 100.0f;
        g.setColour (col.darker (0.7f));
        g.drawLine ((float) p.getX() + 1.0f + std::cos (a) * 2.4f, (float) p.getY() + 1.0f + std::sin (a) * 2.4f,
                    (float) p.getX() + (float) d - 1.0f - std::cos (a) * 2.4f, (float) p.getY() + (float) d - 1.0f - std::sin (a) * 2.4f, 1.2f);
    }
}

// Styler en toggle-knapp med tydelig av/på-state (samme som inspektørens M/S/R):
// mørk panelAlt når av, mettet farge når på, mørk tekst på lyst felt.
inline void styleToggle (juce::Button& b, juce::Colour onCol) // TextButton OG ToggleButton
{
    b.setClickingTogglesState (true);
    b.setColour (juce::TextButton::buttonColourId, panelAlt);
    b.setColour (juce::TextButton::buttonOnColourId, onCol);
    b.setColour (juce::TextButton::textColourOffId, textDim);
    b.setColour (juce::TextButton::textColourOnId, bgDeep);
}

} // namespace tr::theme
