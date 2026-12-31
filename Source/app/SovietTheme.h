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
inline juce::Colour sky      { 0xff6fb7ff }; // v2.07: blå aksent (loop/markører/valg) — var ad-hoc spredt i viewene
inline juce::Colour leaf     { 0xff6fbf5a }; // v2.07: grønn aksent (regioner/målere) — var ad-hoc
inline juce::Colour hot      { 0xffff3b30 }; // v2.11: alarm-rød (klipping/opptak) — var ad-hoc spredt i viewene
inline juce::Colour violet   { 0xff9b59b6 }; // v2.11: lilla aksent (pan/az/binaural/modulasjon)
inline juce::Colour pink     { 0xffff2e88 }; // v2.11: rosa aksent

// v2.11: felles skriftskala — bruk fontPx(px, bold) i stedet for ad-hoc FontOptions
inline juce::Font fontPx (float px, bool bold = false)
{
    return juce::Font (juce::FontOptions { px, bold ? juce::Font::bold : juce::Font::plain });
}

// v2.45: monospace til seksjonsoverskrifter (vintage-pult)
inline juce::Font fontMonoPx (float px, bool bold = false)
{
    return juce::Font (juce::FontOptions { "Menlo", px, bold ? juce::Font::bold : juce::Font::plain });
}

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

// v2.34: "Sovjetisk hardware møter topp-moderne DAW" — felles panel-tegning:
// rundede hjørner, vertikal gradient (lys topp -> mørkere bunn, som børstet
// metall), 1 px ramme, skruehode i hjørnene og en diskret topp-highlight.
inline void drawPanel (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour base,
                       float corner = 6.0f, bool screws = true)
{
    auto rf = r.toFloat().reduced (0.5f);
    juce::ColourGradient grad (base.brighter (0.10f), rf.getX(), rf.getY(),
                                base.darker (0.22f), rf.getX(), rf.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (rf, corner);
    g.setColour (line.withAlpha (0.9f));
    g.drawRoundedRectangle (rf, corner, 1.0f);
    // topp-highlight (lys kant øverst — hardware følelse)
    g.setColour (base.brighter (0.28f).withAlpha (0.55f));
    g.drawLine (rf.getX() + corner, rf.getY() + 1.0f, rf.getRight() - corner, rf.getY() + 1.0f, 1.0f);
    if (screws)
        drawScrews (g, r, line);
}

// v2.34: chunky "+"-knapp (Bitwig-stil tom device-celle, men i sovjetisk metall):
// stor glødene pluss midt på platen. glyph = "+" eller f.eks. "♪".
inline void drawBigGlyphButton (juce::Graphics& g, juce::Rectangle<int> r,
                                const juce::String& glyph, juce::Colour accent, bool hover)
{
    drawPanel (g, r, panel, 8.0f, true);
    const auto rf = r.toFloat();
    // v2.42: pluss enda mindre, med absolutt cap — ikke gigantisk i store celler
    const float sz = glyph == "+" ? juce::jmin (juce::jmin (rf.getWidth(), rf.getHeight()) * 0.30f, 54.0f)
                                  : juce::jmin (rf.getWidth(), rf.getHeight()) * 0.52f;
    if (glyph == "+")
    {
        // tykk pluss tegnet som to avrundede rektangler — chunky hardware
        const float t = sz * 0.28f;
        const float cx = rf.getCentreX(), cy = rf.getCentreY();
        g.setColour (accent);
        if (hover) g.setColour (accent.brighter (0.35f));
        g.fillRoundedRectangle (cx - sz / 2.0f, cy - t / 2.0f, sz, t, t * 0.5f);
        g.fillRoundedRectangle (cx - t / 2.0f, cy - sz / 2.0f, t, sz, t * 0.5f);
    }
    else
    {
        g.setColour (hover ? accent.brighter (0.35f) : accent);
        g.setFont (fontPx (sz, true));
        g.drawText (glyph, rf, juce::Justification::centred);
    }
}

} // namespace tr::theme
