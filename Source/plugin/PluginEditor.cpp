#include "PluginEditor.h"
#include "../app/SovietTheme.h"
#include <cmath>

namespace tr {

namespace {

juce::Font monoFont (float size, bool bold = false)
{
    return juce::Font ("Menlo", size, bold ? juce::Font::bold : juce::Font::plain);
}

juce::String noteName (int n)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[n % 12]) + juce::String (n / 12 - 1);
}

// Samme spolehjul som i DAW-en (TapeDeckView.cpp)
void drawReel (juce::Graphics& g, float cx, float cy, float r, float angle)
{
    using namespace theme;
    g.setColour (bgDeep);
    g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour (line);
    g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 2.0f);
    g.setColour (textDim);
    for (int k = 0; k < 3; ++k)
    {
        const float a = angle + (float) k * 2.0f * (float) M_PI / 3.0f;
        g.drawLine (cx, cy, cx + std::cos (a) * (r - 3.0f), cy + std::sin (a) * (r - 3.0f), 2.0f);
    }
    g.setColour (amber);
    g.fillEllipse (cx - 3.0f, cy - 3.0f, 6.0f, 6.0f);
}

} // namespace

//==============================================================================
// Knob — rotary (L&F tegner metallknott) + monospace-etikett under.
//==============================================================================
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, const juce::String& label)
        : slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
    {
        addAndMakeVisible (slider);
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
        attachment = std::make_unique<juce::SliderParameterAttachment> (*p, slider);
        if (label.isNotEmpty())
        {
            lbl.setText (label, juce::dontSendNotification);
            lbl.setJustificationType (juce::Justification::centred);
            lbl.setColour (juce::Label::textColourId, theme::text);
            lbl.setFont (monoFont (8.5f, true));
            addAndMakeVisible (lbl);
        }
        slider.setTooltip (id);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        if (lbl.getText().isNotEmpty())
        {
            lbl.setBounds (r.removeFromBottom (11));
            slider.setBounds (r.reduced (1));
        }
        else
            slider.setBounds (r);
    }

    juce::Slider slider;

private:
    juce::Label lbl;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
};

//==============================================================================
// SymbolButton — REC-sirkel / VISK-viskelær / LIVE-looppil, tegnet som i DAW-en.
//==============================================================================
class SymbolButton : public juce::Button
{
public:
    enum Sym { Rec, Erase, Live };

    SymbolButton (Sym s, juce::String lbl) : juce::Button (lbl), sym (s), label (std::move (lbl))
    {
        setWantsKeyboardFocus (false);
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        using namespace theme;
        auto r = getLocalBounds().toFloat().reduced (1.5f);
        const bool on = getToggleState();
        g.setColour (down ? bgDeep : (highlighted ? panel.brighter (0.12f) : panelAlt));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (on ? amberHot : line);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);

        const float s = juce::jmin (r.getWidth(), r.getHeight() * 0.6f) - 3.0f;
        const float cx = r.getCentreX(), cy = r.getY() + r.getHeight() * 0.36f;
        if (sym == Sym::Rec)
        {
            g.setColour (on ? juce::Colour (0xffff3b30) : juce::Colour (0xffb0532f));
            g.fillEllipse (cx - s * 0.42f, cy - s * 0.42f, s * 0.84f, s * 0.84f);
            if (on)
            {
                g.setColour (juce::Colour (0xffff3b30).withAlpha (0.35f));
                g.drawEllipse (cx - s * 0.55f, cy - s * 0.55f, s * 1.1f, s * 1.1f, 2.0f);
                g.setColour (juce::Colours::white.withAlpha (0.6f));
                g.fillEllipse (cx - s * 0.18f, cy - s * 0.22f, s * 0.22f, s * 0.22f);
            }
        }
        else if (sym == Sym::Erase)
        {
            g.saveState();
            auto af = juce::AffineTransform::rotation (-0.6f, cx, cy);
            auto er = juce::Rectangle<float> (cx - s * 0.55f, cy - s * 0.3f, s * 1.1f, s * 0.6f);
            er = er.transformedBy (af);
            g.setColour (highlighted ? amberHot : theme::text);
            g.fillRoundedRectangle (er, 2.0f);
            g.setColour (bgDeep);
            g.fillRect (er.getX() + er.getWidth() * 0.55f, er.getY(), er.getWidth() * 0.14f, er.getHeight());
            g.setColour (line);
            g.drawRoundedRectangle (er, 2.0f, 1.0f);
            g.restoreState();
        }
        else
        {
            const float rr = s * 0.42f;
            juce::Path p;
            p.addArc (cx - rr, cy - rr, rr * 2.0f, rr * 2.0f, 0.4f, 5.6f, true);
            g.setColour (on ? amberHot : textDim);
            g.strokePath (p, juce::PathStrokeType (2.2f));
            const float ha = 5.6f;
            const float hx = cx + std::cos (ha) * rr, hy = cy + std::sin (ha) * rr;
            juce::Path head;
            head.addTriangle (hx, hy, hx - 5.0f, hy + 1.0f, hx - 1.5f, hy - 5.0f);
            g.fillPath (head);
        }

        g.setColour (on ? amberHot : textDim);
        g.setFont (monoFont (7.5f, true));
        g.drawText (label, r.withY (r.getY() + r.getHeight() * 0.64f).withHeight (r.getHeight() * 0.34f),
                    juce::Justification::centred);
    }

private:
    Sym sym;
    juce::String label;
};

//==============================================================================
// JackSlider — matrise-celle: messing-jack (som i RoutingMatrixView), fyll ∝ gain.
//==============================================================================
class JackSlider : public juce::Slider
{
public:
    JackSlider (juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
        : juce::Slider (juce::Slider::LinearVertical, juce::Slider::NoTextBox)
    {
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
        attachment = std::make_unique<juce::SliderParameterAttachment> (*p, *this);
        setTooltip (id + " - click to connect/disconnect (full level)");
    }

    // Av/på i GUI: klikk toggler mellom 0 og 1 (ikke drag-nivå). Verts-automatisering
    // kan fortsatt skrive vilkårlige gain-verdier 0..1; da vises jacken som på ved > 0.5.
    void mouseDown (const juce::MouseEvent&) override
    {
        setValue (getValue() > 0.5 ? 0.0 : 1.0, juce::sendNotificationSync);
    }
    void mouseDrag (const juce::MouseEvent&) override {}
    void mouseUp (const juce::MouseEvent&) override {}

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto r = getLocalBounds().toFloat();
        const float cx = r.getCentreX(), cy = r.getCentreY();
        const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.36f;
        const bool on = getValue() > 0.5f;
        g.setColour (bgDeep);
        g.fillEllipse (cx - rad, cy - rad, rad * 2.0f, rad * 2.0f);
        g.setColour (on ? amberHot : juce::Colour (0xff5a5348));
        g.drawEllipse (cx - rad, cy - rad, rad * 2.0f, rad * 2.0f, on ? 2.0f : 1.2f);
        if (on)
        {
            const float fr = rad * 0.9f;
            g.setColour (amberHot);
            g.fillEllipse (cx - fr, cy - fr, fr * 2.0f, fr * 2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.55f));
            g.fillEllipse (cx - fr * 0.25f, cy - fr * 0.3f, fr * 0.3f, fr * 0.3f);
        }
    }

private:
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
};

//==============================================================================
// DeckStrip — ett tape deck, samme layout som DeckView i DAW-en.
//==============================================================================
class TapeDeckVstEditor::DeckStrip : public juce::Component
{
public:
    static constexpr int topH = 26, reelH = 100, lcdH = 22, ioH = 14, neveH = 78, ctrlH = 112;
    static constexpr int totalH = topH + reelH + lcdH + ioH + neveH + ctrlH + 12; // + reduced(6) x2

    DeckStrip (TapeDeckVstEditor& ed, TapeDeckVstAudioProcessor& p, int deckIndex)
        : editor (ed), proc (p), idx (deckIndex)
    {
        const auto pf = TapeDeckVstAudioProcessor::deckPrefix (idx);

        auto& recB = static_cast<SymbolButton&> (editor.addSymbol (*this, SymbolButton::Sym::Rec, "REC", pf + "rec", "REC - record the input source from the matrix"));
        recB.setClickingTogglesState (true);
        auto& viskB = static_cast<SymbolButton&> (editor.addSymbol (*this, SymbolButton::Sym::Erase, "ERASE", "", "Erase tape (clear the loop)"));
        viskB.onClick = [this] { proc.eraseDeck (idx); };
        auto& liveB = static_cast<SymbolButton&> (editor.addSymbol (*this, SymbolButton::Sym::Live, "LIVE", pf + "live", "LIVE LOOP - tape length follows the host loop; REC = overdub"));
        liveB.setClickingTogglesState (true);

        editor.addToggle (*this, pf + "rev",  "REV",  theme::amber);
        auto& midiB = editor.addToggle (*this, pf + "midi", "MIDI", theme::amberHot);
        midiB.setTooltip ("MIDI pitch mode - speed = 2^((note-root)/12), root = C1");

        // båndlengde øverst høyre (liten rotary)
        editor.addRotary (*this, pf + "loop", "TAPE s");

        // pitch/hastighet — stor rotary med DAW-ens vinkel (1.00x rett opp)
        auto& speedS = editor.addRotary (*this, pf + "speed", "PITCH");
        juce::Slider::RotaryParameters rp;
        rp.startAngleRadians = juce::MathConstants<float>::pi * 1.2f;
        rp.endAngleRadians   = juce::MathConstants<float>::pi * 2.7f;
        speedS.setRotaryParameters (rp);

        // fem fadere: flutter / slitt / spiser / sat / OUT (+ etiketter, én gang)
        editor.addFader (*this, pf + "flutter");
        editor.addFader (*this, pf + "worn");
        editor.addFader (*this, pf + "eat");
        editor.addFader (*this, pf + "sat");
        editor.addFader (*this, pf + "outfader");
        const char* faderLbl[5] = { "FLUT", "WORN", "EAT", "SAT", "OUT" };
        for (int q = 0; q < 5; ++q)
        {
            auto l = std::make_unique<juce::Label> (juce::String(), faderLbl[q]);
            l->setJustificationType (juce::Justification::centred);
            l->setColour (juce::Label::textColourId, theme::text);
            l->setFont (monoFont (8.5f, true));
            addAndMakeVisible (*l);
            faderLabels.push_back (std::move (l));
        }

        // Neve-rad: UT DRIVE LO MID HI + ROOT
        editor.addRotary (*this, pf + "outg",   "NEVE");
        editor.addRotary (*this, pf + "drive",  "DRIVE");
        editor.addRotary (*this, pf + "lowg",   "LO");
        editor.addRotary (*this, pf + "midg",   "MID");
        editor.addRotary (*this, pf + "hig",    "HI");
        editor.addRotary (*this, pf + "root",   "ROOT");
    }

    void tick() // kalles fra editor-timer
    {
        const auto& d = proc.decks[(size_t) idx];
        if (d.isRecording() || d.hasTape())
            reelAngle += d.speed() * 0.12;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto r = getLocalBounds();
        // børstet metall-bakgrunn + skannelinjer (som DeckView)
        juce::ColourGradient grad (panel.brighter (0.08f), (float) r.getX(), (float) r.getY(),
                                    panel.darker (0.25f), (float) r.getX(), (float) r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRect (r);
        g.setColour (line.withAlpha (0.2f));
        for (int yy = r.getY() + 4; yy < r.getBottom(); yy += 4)
            g.drawLine ((float) r.getX() + 3, (float) yy, (float) r.getRight() - 3, (float) yy, 0.5f);
        g.setColour (line);
        g.drawRect (r, 1);
        theme::drawScrews (g, r, line);

        const auto& d = proc.decks[(size_t) idx];
        const auto pf = TapeDeckVstAudioProcessor::deckPrefix (idx);

        // tittel + REC-lampe
        juce::String title = "TAPE " + juce::String (idx + 1);
        if (d.isRecording())       title += "  REC";
        else if (d.hasTape())      title += (proc.paramBool (pf + "live") ? "  LIVE " : "  LOOP ")
                                          + juce::String (d.recordedSpanSeconds(), 1) + "s";
        else if (proc.paramBool (pf + "live")) title += "  LIVE";
        g.setFont (monoFont (11.0f, true));
        g.setColour (d.isRecording() ? brick : (d.hasTape() ? amberHot : amber));
        g.drawText (title, r.getX() + 8, 4, r.getWidth() - 60, 16, juce::Justification::centredLeft);
        {
            const float lx = (float) r.getX() + 14.0f + juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title) + 2.0f;
            const float ly = 12.0f;
            g.setColour (d.isRecording() ? juce::Colour (0xffff3b30) : (d.hasTape() ? amberHot : bgDeep));
            g.fillEllipse (lx - 4.0f, ly - 4.0f, 8.0f, 8.0f);
            g.setColour (line);
            g.drawEllipse (lx - 4.0f, ly - 4.0f, 8.0f, 8.0f, 1.0f);
            if (d.isRecording())
            {
                g.setColour (juce::Colours::white.withAlpha (0.5f));
                g.fillEllipse (lx - 2.5f, ly - 2.8f, 2.5f, 2.5f);
            }
        }

        // spolehjul + båndløype
        const float cy = (float) (topH + 4) + reelH * 0.46f;
        const float rl = r.getX() + r.getWidth() * 0.28f;
        const float rr = r.getX() + r.getWidth() * 0.72f;
        const float rad = juce::jlimit (15.0f, 24.0f, r.getWidth() * 0.11f);
        g.setColour (juce::Colour (0xff6b4f2a));
        g.drawLine (rl, cy + rad * 0.4f, rr, cy + rad * 0.4f, 2.5f);
        g.drawLine (rl, cy - rad * 0.4f, rr, cy - rad * 0.4f, 1.5f);
        g.setColour (textDim);
        g.fillEllipse (r.getCentreX() - 3.0f, cy + rad * 0.4f - 3.0f, 6.0f, 6.0f);
        drawReel (g, rl, cy, rad, (float) reelAngle);
        drawReel (g, rr, cy, rad, (float) -reelAngle * 1.13f);

        // LED-nivåmåler helt høyre (10 segmenter, som i DAW-en)
        {
            const auto mr = juce::Rectangle<float> (r.getRight() - 12.0f, cy - rad, 7.0f, rad * 2.0f);
            g.setColour (bgDeep);
            g.fillRect (mr);
            g.setColour (line);
            g.drawRect (mr, 1.0f);
            const double norm = juce::jlimit (0.0, 1.0, (d.outPeakDb.load() + 60.0) / 63.0);
            const int lit = (int) (norm * 10);
            for (int i = 0; i < 10; ++i)
            {
                const auto seg = mr.reduced (1.5f).withY (mr.getBottom() - 2.0f - (i + 1) * (mr.getHeight() - 3.0f) / 10.0f)
                                    .withHeight ((mr.getHeight() - 3.0f) / 10.0f - 1.0f);
                g.setColour (i < lit ? (i >= 8 ? juce::Colour (0xffff3b30) : (i >= 6 ? amberHot : juce::Colour (0xff6fbf5a)))
                                     : line);
                g.fillRect (seg);
            }
        }

        // LCD-pitchboks under spolehjulene
        {
            auto pr = juce::Rectangle<int> ((int) r.getCentreX() - 66, topH + reelH - 2, 132, lcdH);
            g.setColour (bgDeep);
            g.fillRect (pr);
            const bool midi = proc.paramBool (pf + "midi");
            const int note = proc.deckLastNote[(size_t) idx];
            const int root = (int) proc.param (pf + "root");
            const double sp = juce::jmax (0.01, (double) proc.param (pf + "speed"));
            const double st = 12.0 * std::log2 (sp);
            const bool detuned = std::abs (st) > 0.05;
            g.setColour (detuned || midi ? amberHot : line);
            g.drawRect (pr.toFloat(), 1.5f);
            g.setFont (monoFont (12.0f, true));
            g.setColour (detuned || midi ? amberHot : text);
            juce::String txt;
            if (midi && note >= 0)
            {
                const double mst = 12.0 * std::log2 (midiNoteToSpeed (note, root));
                txt = noteName (note) + "  " + (mst >= 0 ? "+" : "") + juce::String (mst, 1) + " st";
            }
            else
                txt = juce::String (sp, 2) + "x  " + (st >= 0 ? "+" : "") + juce::String (st, 1) + " st";
            g.drawText (txt, pr, juce::Justification::centred);
        }

        // ruting-sammendrag fra matrisen: INN -> UT
        {
            juce::String inn, ut;
            if (proc.param (TapeDeckVstAudioProcessor::mxId (0, idx)) > 0.0f)
                inn = "IN";
            for (int k = 0; k < TapeDeckVstAudioProcessor::kNumDecks; ++k)
                if (k != idx && proc.param (TapeDeckVstAudioProcessor::mxId (k + 1, idx)) > 0.0f)
                    inn = inn.isEmpty() ? "T" + juce::String (k + 1)
                                        : inn + ",T" + juce::String (k + 1);
            for (int c = 0; c < TapeDeckVstAudioProcessor::kMatrixCols; ++c)
                if (proc.param (TapeDeckVstAudioProcessor::mxId (idx + 1, c)) > 0.0f)
                    ut = ut.isEmpty() ? TapeDeckVstAudioProcessor::colName (c)
                                      : ut + "," + TapeDeckVstAudioProcessor::colName (c);
            g.setFont (monoFont (7.5f));
            g.setColour (textDim);
            g.drawText ("IN " + (inn.isEmpty() ? juce::String ("(none)") : inn)
                          + "  ->  OUT " + (ut.isEmpty() ? juce::String ("(none)") : ut),
                       r.getX() + 4, topH + reelH + lcdH - 2, r.getWidth() - 8, ioH,
                       juce::Justification::centredLeft);
        }

        // Neve-seksjon-tittel
        g.setFont (monoFont (8.0f, true));
        g.setColour (textDim);
        g.drawText ("NEVE 1073/1081", r.getX() + 8, topH + reelH + lcdH + ioH + 2,
                    r.getWidth() - 16, 10, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6);

        auto top = r.removeFromTop (topH);
        // båndlengde-knott øverst høyre
        for (auto& c : getChildren())
            if (auto* k = dynamic_cast<Knob*> (c))
                if (k->slider.getTooltip() == TapeDeckVstAudioProcessor::deckPrefix (idx) + "loop")
                    k->setBounds (top.removeFromRight (52).reduced (0, 2));

        r.removeFromTop (reelH + lcdH + ioH); // spolehjul/LCD/INN-UT tegnes i paint

        // Neve-rad
        auto neve = r.removeFromTop (neveH);
        int n = 0;
        constexpr int neveCount = 6;
        const int nw = neve.getWidth() / neveCount;
        for (auto& c : getChildren())
            if (auto* k = dynamic_cast<Knob*> (c))
            {
                const auto id = k->slider.getTooltip();
                if (id == TapeDeckVstAudioProcessor::deckPrefix (idx) + "loop"
                    || id == TapeDeckVstAudioProcessor::deckPrefix (idx) + "speed")
                    continue; // båndlengde i topp-raden, pitch i kontroll-raden
                k->setBounds (neve.getX() + (n % neveCount) * nw, neve.getY(), nw, neve.getHeight());
                ++n;
            }

        // kontroll-rad nederst
        auto ctrl = r.removeFromBottom (ctrlH);
        auto lblRow = ctrl.removeFromBottom (12);
        const int bw = 30, sw = 62;
        int btnX = ctrl.getX();
        // knapper: REC VISK LIVE REV MIDI
        for (auto& c : getChildren())
        {
            if (auto* b = dynamic_cast<juce::Button*> (c))
            {
                b->setBounds (btnX, ctrl.getY(), bw, ctrl.getHeight());
                btnX += bw + 3;
            }
        }
        // pitch-knott etter knappene
        for (auto& c : getChildren())
            if (auto* k = dynamic_cast<Knob*> (c))
                if (k->slider.getTooltip() == TapeDeckVstAudioProcessor::deckPrefix (idx) + "speed")
                    k->setBounds (btnX, ctrl.getY() - 2, sw, ctrl.getHeight() + 2);
        int fx = btnX + sw + 4;
        const int fw = (ctrl.getRight() - fx) / 5;
        const char* faderIds[5] = { "flutter", "worn", "eat", "sat", "outfader" };
        int fi = 0;
        for (auto& c : getChildren())
            if (auto* s = dynamic_cast<juce::Slider*> (c))
            {
                const auto id = s->getTooltip();
                for (int q = 0; q < 5; ++q)
                    if (id == TapeDeckVstAudioProcessor::deckPrefix (idx) + faderIds[q])
                    {
                        s->setBounds (fx + fi * fw, ctrl.getY(), fw - 2, ctrl.getHeight());
                        if (fi < (int) faderLabels.size())
                            faderLabels[(size_t) fi]->setBounds (fx + fi * fw, lblRow.getY(), fw - 2, lblRow.getHeight());
                        ++fi;
                    }
            }
    }

private:
    TapeDeckVstEditor& editor;
    TapeDeckVstAudioProcessor& proc;
    int idx;
    double reelAngle = 0.0;
    std::vector<std::unique_ptr<juce::Label>> faderLabels;
};

//==============================================================================
// MatrixPanel — patch-bay-matrise, alltid synlig (som RoutingMatrixView i DAW-en).
//==============================================================================
class TapeDeckVstEditor::MatrixPanel : public juce::Component
{
public:
    explicit MatrixPanel (TapeDeckVstAudioProcessor& p) : proc (p) {}

    void build()
    {
        constexpr int R = TapeDeckVstAudioProcessor::kMatrixRows;
        constexpr int C = TapeDeckVstAudioProcessor::kMatrixCols;
        for (int r = 0; r < R; ++r)
            for (int c = 0; c < C; ++c)
            {
                auto s = std::make_unique<JackSlider> (*proc.apvts, TapeDeckVstAudioProcessor::mxId (r, c));
                cells.add (s.get());
                addAndMakeVisible (*s);
                owned.push_back (std::move (s));
            }
    }

    static constexpr int labelW = 40, headerH = 46, cell = 52;

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto r = getLocalBounds();
        g.setColour (panel);
        g.fillRect (r);
        g.setColour (line);
        g.drawRect (r, 2);
        theme::drawScrews (g, r, line);

        g.setFont (monoFont (11.0f, true));
        g.setColour (amber);
        g.drawText ("ROUTING MATRIX", 8, 4, labelW + 200, 14, juce::Justification::centredLeft);
        g.setFont (monoFont (8.0f));
        g.setColour (textDim);
        g.drawText ("rows = sources, columns = destinations - click a jack to connect/disconnect",
                    8, 18, r.getWidth() - 16, 9, juce::Justification::centredLeft);

        constexpr int R = TapeDeckVstAudioProcessor::kMatrixRows;
        constexpr int C = TapeDeckVstAudioProcessor::kMatrixCols;

        // kolonne-headere
        g.setFont (monoFont (8.0f, true));
        for (int c = 0; c < C; ++c)
        {
            auto hr = juce::Rectangle<int> (labelW + c * cell + 4, 28, cell - 4, headerH - 30);
            g.setColour (amber);
            g.drawText (TapeDeckVstAudioProcessor::colName (c), hr, juce::Justification::centredBottom);
            g.setColour (line);
            g.drawLine ((float) (labelW + c * cell + cell / 2), (float) (headerH - 4),
                        (float) (labelW + c * cell + cell / 2), (float) headerH, 1.0f);
        }

        // rad-etiketter + rutenett
        g.setColour (line.withAlpha (0.35f));
        for (int c = 0; c <= C; ++c)
            g.drawLine ((float) (labelW + c * cell), (float) headerH,
                        (float) (labelW + c * cell), (float) getHeight(), 0.5f);
        for (int rw = 0; rw <= R; ++rw)
            g.drawLine ((float) labelW, (float) (headerH + rw * cell),
                        (float) getWidth(), (float) (headerH + rw * cell), 0.5f);

        for (int rw = 0; rw < R; ++rw)
        {
            g.setFont (monoFont (9.0f, true));
            g.setColour (rw == 0 ? amberHot : text);
            g.drawText (TapeDeckVstAudioProcessor::rowName (rw), 4, headerH + rw * cell + 2,
                        labelW - 8, cell - 4, juce::Justification::centredRight);
        }
    }

    void resized() override
    {
        constexpr int R = TapeDeckVstAudioProcessor::kMatrixRows;
        constexpr int C = TapeDeckVstAudioProcessor::kMatrixCols;
        for (int r = 0; r < R; ++r)
            for (int c = 0; c < C; ++c)
                cells[r * C + c]->setBounds (labelW + c * cell + 3, headerH + r * cell + 3, cell - 6, cell - 6);
    }

private:
    TapeDeckVstAudioProcessor& proc;
    juce::Array<JackSlider*> cells;
    std::vector<std::unique_ptr<JackSlider>> owned;
};

//==============================================================================
// MeterPanel — master OUT-nivåmåler (LED-segmenter, som på decket) + GR-måler
// for kompressor/limiter. ligger i venstre kolonne under POLY.
//==============================================================================
class TapeDeckVstEditor::MeterPanel : public juce::Component
{
public:
    explicit MeterPanel (TapeDeckVstAudioProcessor& p) : proc (p) {}

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto r = getLocalBounds();
        g.setColour (panel);
        g.fillRect (r);
        g.setColour (line);
        g.drawRect (r, 1);

        g.setFont (monoFont (8.0f, true));
        g.setColour (amber);
        g.drawText ("OUT", 8, 3, 40, 10, juce::Justification::centredLeft);
        g.setColour (textDim);
        g.drawText ("GR", 52, 3, 30, 10, juce::Justification::centredLeft);

        const int top = 16, bot = r.getHeight() - 6;
        const int h = bot - top;

        // OUT-meter: 12 segmenter, -60..0 dBFS
        drawMeter (g, juce::Rectangle<int> (10, top, 22, h), proc.masterPeakDb.load(), -60.0f, 0.0f, 12);
        // GR-meter: 8 segmenter, 0..-24 dB (comp + lim)
        const float gr = juce::jlimit (0.0f, 24.0f, proc.compGrDb.load() + proc.limGrDb.load());
        drawMeter (g, juce::Rectangle<int> (52, top, 14, h), -gr, -24.0f, 0.0f, 8);

        // dB-skala ved OUT-meter
        g.setFont (monoFont (7.0f));
        g.setColour (textDim);
        for (int i = 0; i <= 4; ++i)
        {
            const float db = -60.0f + i * 15.0f;
            const int y = bot - (int) ((db + 60.0f) / 60.0f * h);
            g.drawText (juce::String ((int) db), 36, y - 3, 26, 7, juce::Justification::centredLeft);
            g.drawLine (34.0f, (float) y, 38.0f, (float) y, 1.0f);
        }
    }

private:
    static void drawMeter (juce::Graphics& g, juce::Rectangle<int> r, float db, float lo, float hi, int segs)
    {
        using namespace theme;
        g.setColour (bgDeep);
        g.fillRect (r);
        g.setColour (line);
        g.drawRect (r, 1.0f);
        const float norm = juce::jlimit (0.0f, 1.0f, (db - lo) / (hi - lo));
        const int lit = (int) (norm * segs);
        const auto inner = r.reduced (2);
        for (int i = 0; i < segs; ++i)
        {
            const auto seg = inner.withY (inner.getBottom() - (i + 1) * (inner.getHeight() / segs))
                                 .withHeight (inner.getHeight() / segs - 1);
            const float frac = (float) i / segs;
            g.setColour (i < lit ? (frac > 0.83f ? juce::Colour (0xffff3b30)
                                                 : frac > 0.66f ? amberHot
                                                                : juce::Colour (0xff6fbf5a))
                                 : line.withAlpha (0.5f));
            g.fillRect (seg);
        }
    }

    TapeDeckVstAudioProcessor& proc;
};

//==============================================================================
TapeDeckVstEditor::TapeDeckVstEditor (TapeDeckVstAudioProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p)
{
    laf = std::make_unique<PluginLookAndFeel>();
    setLookAndFeel (laf.get()); // arves av alle barn

    addAndMakeVisible (polyB);
    polyB.setClickingTogglesState (true);
    buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (
        *dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter ("poly")), polyB));
    polyB.setTooltip ("POLY - up to 4 held MIDI notes spread over the 4 decks");

    addAndMakeVisible (mgainS);
    sliderAttachments.push_back (std::make_unique<juce::SliderParameterAttachment> (
        *dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter ("mgain")), mgainS));
    mgainL.setColour (juce::Label::textColourId, theme::text);
    mgainL.setFont (monoFont (8.5f, true));
    mgainL.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (mgainL);

    masterHead.setColour (juce::Label::textColourId, theme::amber);
    masterHead.setFont (monoFont (9.0f, true));
    addAndMakeVisible (masterHead);

    midiStatusL.setColour (juce::Label::textColourId, theme::textDim);
    midiStatusL.setFont (monoFont (9.0f));
    midiStatusL.setJustificationType (juce::Justification::topLeft);
    addAndMakeVisible (midiStatusL);

    addAndMakeVisible (limB);
    limB.setClickingTogglesState (true);
    buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (
        *dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter ("lim_on")), limB));

    addAndMakeVisible (limThrS);
    sliderAttachments.push_back (std::make_unique<juce::SliderParameterAttachment> (
        *dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter ("lim_thr")), limThrS));
    limL.setColour (juce::Label::textColourId, theme::text);
    limL.setFont (monoFont (8.5f, true));
    limL.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (limL);

    // LIM tilleggs-kontroller: release + lookahead som små rotaries
    addRotary (*this, "lim_rel", "REL");
    addRotary (*this, "lim_la", "LA");

    // Master-kompressor
    compHead.setColour (juce::Label::textColourId, theme::amber);
    compHead.setFont (monoFont (9.0f, true));
    addAndMakeVisible (compHead);
    addAndMakeVisible (mcB);
    mcB.setClickingTogglesState (true);
    buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (
        *dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter ("mc_on")), mcB));
    addAndMakeVisible (mcThrS);
    sliderAttachments.push_back (std::make_unique<juce::SliderParameterAttachment> (
        *dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter ("mc_thr")), mcThrS));
    mcThrL.setColour (juce::Label::textColourId, theme::text);
    mcThrL.setFont (monoFont (8.5f, true));
    mcThrL.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (mcThrL);
    addRotary (*this, "mc_ratio", "RATIO");
    addRotary (*this, "mc_knee", "KNEE");

    matrix = std::make_unique<MatrixPanel> (proc);
    matrix->build();
    addAndMakeVisible (*matrix);

    meterPanel = std::make_unique<MeterPanel> (proc);
    addAndMakeVisible (*meterPanel);

    for (int i = 0; i < TapeDeckVstAudioProcessor::kNumDecks; ++i)
    {
        strips[(size_t) i] = std::make_unique<DeckStrip> (*this, proc, i);
        addAndMakeVisible (*strips[(size_t) i]);
    }

    setSize (1040, 30 + 2 * DeckStrip::totalH + 32); // 2x2-rutenett av decks
    startTimerHz (30);
}

TapeDeckVstEditor::~TapeDeckVstEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

juce::Slider& TapeDeckVstEditor::addRotary (juce::Component& parent, const juce::String& id,
                                            const juce::String& label)
{
    auto k = std::make_unique<Knob> (*proc.apvts, id, label);
    auto& slider = k->slider;
    parent.addAndMakeVisible (*k);
    ownedKnobs.push_back (std::move (k));
    return slider;
}

juce::Button& TapeDeckVstEditor::addToggle (juce::Component& parent, const juce::String& id,
                                            const juce::String& text, juce::Colour onCol)
{
    auto b = std::make_unique<juce::ToggleButton> (text);
    auto& raw = *b;
    raw.setClickingTogglesState (true);
    raw.setColour (juce::TextButton::buttonOnColourId, onCol);
    raw.setColour (juce::TextButton::textColourOnId, theme::bgDeep);
    parent.addAndMakeVisible (raw);
    ownedButtons.push_back (std::move (b));
    buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (
        *dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (id)), raw));
    return raw;
}

juce::Button& TapeDeckVstEditor::addSymbol (juce::Component& parent, int sym, const juce::String& text,
                                            const juce::String& paramId, const juce::String& tooltip)
{
    auto b = std::make_unique<SymbolButton> (static_cast<SymbolButton::Sym> (sym), text);
    b->setTooltip (tooltip);
    auto& raw = *b;
    parent.addAndMakeVisible (raw);
    ownedButtons.push_back (std::move (b));
    if (paramId.isNotEmpty())
        buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (
            *dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (paramId)), raw));
    return raw;
}

juce::Slider& TapeDeckVstEditor::addFader (juce::Component& parent, const juce::String& id)
{
    auto s = std::make_unique<juce::Slider> (juce::Slider::LinearVertical, juce::Slider::NoTextBox);
    s->setTooltip (id);
    auto& raw = *s;
    parent.addAndMakeVisible (raw);
    ownedFaders.push_back (std::move (s));
    sliderAttachments.push_back (std::make_unique<juce::SliderParameterAttachment> (
        *dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (id)), raw));
    return raw;
}

void TapeDeckVstEditor::paint (juce::Graphics& g)
{
    using namespace theme;
    g.fillAll (bgDeep);

    // toppbjælke: transformator-symbol + tittel
    auto top = getLocalBounds().removeFromTop (34);
    theme::drawTransformerSymbol (g, top.removeFromLeft (30).toFloat().reduced (3.0f), amber);
    g.setFont (monoFont (13.0f, true));
    g.setColour (amber);
    g.drawText ("TRANSFORMATOR TAPE DECK - VST", top.removeFromLeft (280), juce::Justification::centredLeft);
    g.setFont (monoFont (9.0f));
    g.setColour (textDim);
    g.drawText ("4 decks | routing matrix | Neve 1073 per channel | master limiter | MIDI pitch",
               top, juce::Justification::centredLeft);
}

void TapeDeckVstEditor::resized()
{
    auto r = getLocalBounds().reduced (8);

    auto top = r.removeFromTop (30); // tittel-rad (tegnes i paint)

    auto body = r;
    const int matrixW = MatrixPanel::labelW + TapeDeckVstAudioProcessor::kMatrixCols * MatrixPanel::cell + 20;
    auto left = body.removeFromLeft (matrixW);

    // matrisen øverst i venstre kolonne
    matrix->setBounds (left.removeFromTop (MatrixPanel::headerH
                                             + TapeDeckVstAudioProcessor::kMatrixRows * MatrixPanel::cell + 10));

    // tomrommet under matrisen: master-seksjon (konsoll-stil, vertikale fadere) + MIDI-status
    auto sect = left;
    masterHead.setBounds (sect.removeFromTop (14));
    auto frow = sect.removeFromTop (112);
    auto f1 = frow.removeFromLeft (80);
    mgainS.setBounds (f1.removeFromTop (94).reduced (12, 0));
    mgainL.setBounds (f1);
    auto f2 = frow.removeFromLeft (80);
    limThrS.setBounds (f2.removeFromTop (94).reduced (12, 0));
    limL.setBounds (f2);
    auto right = frow;
    limB.setBounds (right.removeFromTop (24).removeFromLeft (56).reduced (2));
    {
        int kx = right.getX();
        for (auto& k : ownedKnobs)
            if (auto* kn = dynamic_cast<Knob*> (k.get()))
            {
                const auto id = kn->slider.getTooltip();
                if (id == "lim_rel" || id == "lim_la")
                {
                    kn->setBounds (kx, right.getY() + 2, 76, 64);
                    kx += 78;
                }
            }
    }
    // COMP-seksjon (master-kompressor): toggle + THR-fader + RATIO/KNEE-knobs
    compHead.setBounds (sect.removeFromTop (14));
    auto crow = sect.removeFromTop (112);
    mcB.setBounds (crow.removeFromTop (24).removeFromLeft (64).reduced (2));
    auto f3 = crow.removeFromLeft (80);
    mcThrS.setBounds (f3.removeFromTop (94).reduced (12, 0));
    mcThrL.setBounds (f3);
    {
        int kx = crow.getX();
        for (auto& k : ownedKnobs)
            if (auto* kn = dynamic_cast<Knob*> (k.get()))
            {
                const auto id = kn->slider.getTooltip();
                if (id == "mc_ratio" || id == "mc_knee")
                {
                    kn->setBounds (kx, crow.getY() + 2, 76, 64);
                    kx += 78;
                }
            }
    }

    polyB.setBounds (sect.removeFromTop (26).removeFromLeft (120).reduced (2));
    meterPanel->setBounds (sect.removeFromTop (130));
    midiStatusL.setBounds (sect.reduced (2, 4));

    // 2x2-rutenett: deck 1-2 øverst, 3-4 nederst
    const int sw = body.getWidth() / 2;
    const int sh = DeckStrip::totalH;
    for (int i = 0; i < TapeDeckVstAudioProcessor::kNumDecks; ++i)
    {
        const int col = i % 2, row = i / 2;
        strips[(size_t) i]->setBounds (body.getX() + col * sw + 4, body.getY() + row * (sh + 4),
                                       sw - 8, sh);
    }
}

void TapeDeckVstEditor::timerCallback()
{
    for (auto& s : strips)
        s->tick();
    meterPanel->repaint(); // master-måler

    // MIDI-status under matrisen: holdte noter + hva hver deck følger
    juce::StringArray held;
    for (int n : proc.heldNotes)
        held.add (noteName (n));
    juce::String t = "MIDI held: " + (held.isEmpty() ? juce::String ("-") : held.joinIntoString (" "));
    if (proc.lastNote >= 0)
        t += "  (last " + noteName (proc.lastNote) + ")";
    if (proc.paramBool ("poly"))
    {
        juce::StringArray per;
        for (int i = 0; i < TapeDeckVstAudioProcessor::kNumDecks; ++i)
            if (proc.paramBool (TapeDeckVstAudioProcessor::deckPrefix (i) + "midi")
                && proc.deckLastNote[(size_t) i] >= 0)
                per.add ("T" + juce::String (i + 1) + "=" + noteName (proc.deckLastNote[(size_t) i]));
        if (! per.isEmpty())
            t += "\nPOLY: " + per.joinIntoString (" ");
    }
    if (t != lastMidiText)
    {
        lastMidiText = t;
        midiStatusL.setText (t, juce::dontSendNotification);
    }
}

} // namespace tr
