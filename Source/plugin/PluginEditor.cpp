#include "PluginEditor.h"
#include "../app/SovietTheme.h"
#include <cmath>
#include <functional>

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
// MenuSlider — slider med høyrelikk-meny ("Reset to default"). Pro-UI-forventning.
//==============================================================================
class MenuSlider : public juce::Slider
{
public:
    using juce::Slider::Slider;
    juce::RangedAudioParameter* param = nullptr;

    void showParamMenu()
    {
        if (param == nullptr)
            return;
        juce::PopupMenu m;
        m.addItem (1, "Reset to default (" + juce::String (param->getDefaultValue(), 2) + ")");
        m.showMenuAsync (juce::PopupMenu::Options()
                             .withTargetComponent (this)
                             .withMinimumWidth (200),
                         [this] (int r) {
                             if (r == 1)
                                 setValue (param->getDefaultValue(), juce::sendNotificationSync);
                         });
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
        {
            showParamMenu();
            return;
        }
        juce::Slider::mouseDown (e);
    }
};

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
        slider.param = p;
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
        slider.onValueChange = [this] { updateVal(); };
    }

    // Vis verdi under knottens navn (f.eks. "-24.0 dB", "4.0:1", "100%")
    void setValueDisplay (std::function<juce::String (double)> f)
    {
        fmtVal = std::move (f);
        showVal = true;
        valL.setJustificationType (juce::Justification::centred);
        valL.setColour (juce::Label::textColourId, theme::textDim);
        valL.setFont (monoFont (7.5f));
        addAndMakeVisible (valL);
        resized();
        updateVal();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        if (showVal)
            valL.setBounds (r.removeFromBottom (9));
        if (lbl.getText().isNotEmpty())
            lbl.setBounds (r.removeFromBottom (11));
        slider.setBounds (r.reduced (1));
    }

    MenuSlider slider;

private:
    void updateVal()
    {
        if (showVal && fmtVal)
            valL.setText (fmtVal (slider.getValue()), juce::dontSendNotification);
    }

    juce::Label lbl;
    juce::Label valL;
    bool showVal = false;
    std::function<juce::String (double)> fmtVal;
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
        param = p;
        attachment = std::make_unique<juce::SliderParameterAttachment> (*p, *this);
        setTooltip (id + " - click to connect/disconnect (full level)");
    }

    // Av/på i GUI: klikk toggler mellom 0 og 1 (ikke drag-nivå). Verts-automatisering
    // kan fortsatt skrive vilkårlige gain-verdier 0..1; da vises jacken som på ved > 0.5.
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) // høyrelikk = reset-meny, ikke toggle
        {
            if (param != nullptr)
            {
                juce::PopupMenu m;
                m.addItem (1, "Disconnect (reset to 0)");
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                                 [this] (int r) { if (r == 1) setValue (0.0, juce::sendNotificationSync); });
            }
            return;
        }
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
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
};

//==============================================================================
// FaderSlider — vertikal fader med finjustering:
//  - vanlig drag: 1:1 piksler (hele range over fader-høyden)
//  - Shift under drag: 0.25x, Ctrl/Cmd under drag: 0.1x — modifikator-state leses
//    per mouse-move, så den kan trykkes/slippes mens draget pågår
//  - dobbeltklikk: reset til defaultverdi
//  - mouse wheel beholdes (ikke overridet)
//==============================================================================
class FaderSlider : public juce::Slider
{
public:
    explicit FaderSlider (juce::Slider::SliderStyle s = juce::Slider::LinearVertical)
        : juce::Slider (s, juce::Slider::NoTextBox), horizontal (s == juce::Slider::LinearHorizontal) {}

    void setDefaultValue (double d) noexcept { defaultValue = d; }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) // høyrelikk = reset-meny
        {
            if (param != nullptr)
            {
                juce::PopupMenu m;
                m.addItem (1, "Reset to default (" + juce::String (param->getDefaultValue(), 2) + ")");
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (200),
                                 [this] (int r) { if (r == 1) setValue (param->getDefaultValue(), juce::sendNotificationSync); });
            }
            return;
        }
        dragStartX = (double) e.getPosition().getX();
        dragStartY = (double) e.getPosition().getY();
        dragStartValue = getValue();
        juce::Slider::mouseDown (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        float speed = 1.0f;
        if (e.mods.isShiftDown()) speed = 0.25f;
        if (e.mods.isCtrlDown() || e.mods.isCommandDown()) speed = 0.1f;
        const double range = getMaximum() - getMinimum();
        const double perPixel = range / (double) juce::jmax (1, horizontal ? getWidth() : getHeight());
        // vertikal: opp = mer; horisontal: høyre = mer
        const double delta = horizontal ? ((double) e.getPosition().getX() - dragStartX)
                                        : (dragStartY - (double) e.getPosition().getY());
        const double v = dragStartValue + delta * perPixel * (double) speed;
        setValue (juce::jlimit (getMinimum(), getMaximum(), v), juce::sendNotificationSync);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            juce::Slider::mouseDoubleClick (e);
        else
            setValue (defaultValue, juce::sendNotificationSync); // dobbeltklikk = reset
    }

    juce::RangedAudioParameter* param = nullptr; // for høyrelikk-meny
public:
private:
    bool horizontal;
    double dragStartX = 0.0, dragStartY = 0.0, dragStartValue = 0.0, defaultValue = 0.0;
};

//==============================================================================
// DeckFader — vertikal fader med label over (9 px) og aktiv verdi under (9 px).
// Verdi-format per parameter: OUT i dB, tape-fx (0..1) med 2 desimaler.
//==============================================================================
class DeckFader : public juce::Component
{
public:
    DeckFader (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, const juce::String& label,
               bool horiz = false)
        : pid (id), horizontal (horiz), slider (horiz ? juce::Slider::LinearHorizontal
                                                      : juce::Slider::LinearVertical)
    {
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
        {
            slider.setDefaultValue (p->getDefaultValue());
            slider.param = p;
            attachment = std::make_unique<juce::SliderParameterAttachment> (*p, slider);
        }
        slider.setTooltip (id);
        slider.onValueChange = [this] { updateValue(); };
        addAndMakeVisible (slider);

        topL.setText (label, juce::dontSendNotification);
        topL.setJustificationType (juce::Justification::centred);
        topL.setColour (juce::Label::textColourId, theme::textDim); // nedtonet: skiller seg fra knott-etiketter over
        topL.setFont (monoFont (9.0f, true));
        addAndMakeVisible (topL);

        botL.setJustificationType (juce::Justification::centred);
        botL.setColour (juce::Label::textColourId, theme::textDim);
        botL.setFont (monoFont (9.0f));
        addAndMakeVisible (botL);

        updateValue();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        topL.setBounds (r.removeFromTop (12));
        botL.setBounds (r.removeFromBottom (12));
        if (horizontal)
        {
            const int sh = juce::jmin (26, r.getHeight());
            slider.setBounds (r.getX(), r.getCentreY() - sh / 2, r.getWidth(), sh);
        }
        else
        {
            const int sw = juce::jmin (24, r.getWidth()); // 24 px spor -> cap (18 px) får ~3 px luft hver side
            slider.setBounds (r.getCentreX() - sw / 2, r.getY(), sw, r.getHeight());
        }
    }

    void updateValue()
    {
        const double v = slider.getValue();
        juce::String t;
        if (pid.endsWith ("outfader") || pid.endsWith ("_vol")) // dB-taperede fader-posisjoner
            t = v <= 0.001 ? juce::String ("-inf")
                           : juce::String (-60.0 + 60.0 * v, 1) + " dB";
        else
            t = juce::String (v, 2);
        if (botL.getText() != t)
            botL.setText (t, juce::dontSendNotification);
    }

    FaderSlider slider;

private:
    juce::String pid;
    bool horizontal;
    juce::Label topL { {}, "" };
    juce::Label botL { {}, "" };
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
};

//==============================================================================
// DeckStrip — ett tape deck, samme layout som DeckView i DAW-en.
//==============================================================================
class TapeDeckVstEditor::DeckStrip : public juce::Component
{
public:
    // Komprimert slik at hele editor (2x2 decks + mikser) får plass på laptop-skjermer (~728 px total).
    // Rekkefølge: kontrollrad (knapper+PITCH+START/STOP) over preamp-rad, fadere nederst.
    static constexpr int topH = 22, reelH = 58, lcdH = 15, ioH = 10, neveH = 46;
    static constexpr int btnRowH = 40, gapH = 10, fadRowH = 72;
    static constexpr int ctrlH = btnRowH + gapH + neveH + fadRowH;
    static constexpr int totalH = topH + reelH + lcdH + ioH + neveH + ctrlH + 12; // + reduced(6) x2

    DeckStrip (TapeDeckVstEditor& ed, TapeDeckVstAudioProcessor& p, int deckIndex)
        : editor (ed), proc (p), idx (deckIndex)
    {
        const auto pf = TapeDeckVstAudioProcessor::deckPrefix (idx);

        auto& recB = static_cast<SymbolButton&> (editor.addSymbol (*this, SymbolButton::Sym::Rec, "REC", pf + "rec",
            "REC - record from matrix input. Press REC again to OVERDUB: the loop starts playing immediately while you record over it"));
        recB.setClickingTogglesState (true);
        editor.addToggle (*this, pf + "play", "PLAY", theme::amberHot)
              .setTooltip ("PLAY - tape running (av = STOP: båndet står stille, lydløst)");
        auto& viskB = static_cast<SymbolButton&> (editor.addSymbol (*this, SymbolButton::Sym::Erase, "ERASE", "", "Erase tape (clear the loop)"));
        viskB.onClick = [this] { proc.eraseDeck (idx); };
        auto& liveB = static_cast<SymbolButton&> (editor.addSymbol (*this, SymbolButton::Sym::Live, "LIVE", pf + "live", "LIVE LOOP - tape length follows the host loop; REC = overdub"));
        liveB.setClickingTogglesState (true);

        editor.addToggle (*this, pf + "rev",  "REV",  theme::amber)
              .setTooltip ("REV - play the tape backwards");

        // BOUNCE: lagre loop-regionen [START, STOP) til WAV-fil (bor i topp-raden, ved TAPE s)
        auto wavB = std::make_unique<juce::TextButton> ("WAV");
        wavB->setWantsKeyboardFocus (false);
        wavB->setColour (juce::TextButton::buttonColourId, theme::panelAlt);
        wavB->setColour (juce::TextButton::textColourOffId, theme::text);
        wavB->setTooltip ("BOUNCE - save this deck's loop (the START..STOP region) to a WAV file");
        wavB->onClick = [this] {
            auto* fc = new juce::FileChooser ("Bounce loop to WAV",
                                              juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                              "*.wav");
            fc->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                             [this, fc] (const juce::FileChooser& c) {
                                 const auto f = c.getResult().withFileExtension ("wav");
                                 delete fc;
                                 if (f == juce::File())
                                     return; // avbrutt
                                 if (proc.bounceDeck (idx, f))
                                     juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Bounce",
                                                                             "WAV written:\n" + f.getFullPathName());
                                 else
                                     juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Bounce",
                                                                             "No tape on this deck yet - record a loop first.");
                             });
        };
        addAndMakeVisible (*wavB);
        ownedBtns.push_back (std::move (wavB));
        // NB: MIDI-pitch-knapp (pf+"midi") og ROOT-knott er fjernet fra GUI, men
        // paramene ligger fortsatt i koden (se PluginProcessor) — fikses senere.

        // båndlengde øverst høyre (liten rotary)
        editor.addRotary (*this, pf + "loop", "TAPE s")
              .setTooltip (pf + "loop - tape length (s); LIVE follows the host loop");

        // pitch/hastighet — stor rotary med DAW-ens vinkel (1.00x rett opp)
        auto& speedS = editor.addRotary (*this, pf + "speed", "PITCH");
        juce::Slider::RotaryParameters rp;
        rp.startAngleRadians = juce::MathConstants<float>::pi * 1.2f;
        rp.endAngleRadians   = juce::MathConstants<float>::pi * 2.7f;
        speedS.setRotaryParameters (rp);
        speedS.setTooltip (pf + "speed - PITCH/varispeed: 1.00x = normal tape speed");
        // PAN bor i MIXER-stripen nederst (én kontroll per parameter)

        // START/STOP som knotter etter PITCH (loop-punkter, 0..1 av loopen).
        // De kan IKKE krysse hverandre (REV håndterer revers): hver knott nekter å gå
        // forbi den andre — DSP har tilsvarende clamp som sikkerhet ved host-automatisering.
        auto& startS = editor.addRotary (*this, pf + "lstart", "START");
        auto& stopS  = editor.addRotary (*this, pf + "lstop", "STOP");
        startS.setTooltip (pf + "lstart - loop START point (0..1 of the loop)");
        stopS.setTooltip (pf + "lstop - loop STOP point (0..1 of the loop)");
        juce::Slider* ps = &startS;
        juce::Slider* pe = &stopS;
        startS.onValueChange = [ps, pe] {
            const double v = juce::jmin (pe->getValue() - 0.01, ps->getValue());
            if (v != ps->getValue())
                ps->setValue (v, juce::sendNotificationSync); // start kan ikke forbi stopp
        };
        stopS.onValueChange = [ps, pe] {
            const double v = juce::jmax (ps->getValue() + 0.01, pe->getValue());
            if (v != pe->getValue())
                pe->setValue (v, juce::sendNotificationSync); // stopp kan ikke forbi start
        };

        // fem vertikale fadere: flutter / slitt / spiser / sat / OUT
        // (DeckFader = label over + verdi under + finjustering/dobbeltklikk-reset)
        const char* faderIds[5]  = { "flutter", "worn", "eat", "sat", "outfader" };
        const char* faderLbl[5]  = { "FLUT", "WORN", "EAT", "SAT", "OUT" };
        const char* faderTip[5]  = { "Flutter (wow/flutter) 0..1 - drag, Shift=fin, Ctrl/Cmd=finere, dobbeltklikk=reset",
                                     "Worn tape (noise, soft saturation, dropouts) 0..1 - Shift=fin, Ctrl/Cmd=finere, dobbeltklikk=reset",
                                     "Tape eat (dropouts + pitch glitches) 0..1 - Shift=fin, Ctrl/Cmd=finere, dobbeltklikk=reset",
                                     "Tape saturation at REC 0..1 - Shift=fin, Ctrl/Cmd=finere, dobbeltklikk=reset",
                                     "OUT = deck output gain (post-preamp, PRE-matrix) in dB - also sets level sent to OTHER decks | Shift=fin, Ctrl/Cmd=finer, dbl-click=reset" };
        for (int q = 0; q < 5; ++q)
        {
            auto f = std::make_unique<DeckFader> (*proc.apvts, pf + faderIds[q], faderLbl[q]);
            f->slider.setTooltip (faderTip[q]);
            editor.registerDrag (f->slider, pf + faderIds[q]);
            deckFaders.push_back (f.get());
            addAndMakeVisible (*f);
            ownedDeckFaders.push_back (std::move (f));
        }

        // Preamp-rad (Neve 1073/1081): GAIN(NEVE) DRIVE LO MID HI + tooltips
        editor.addRotary (*this, pf + "outg",   "NEVE").setTooltip ("Preamp (Neve 1073/1081) output gain (dB)");
        editor.addRotary (*this, pf + "drive",  "DRIVE").setTooltip ("Preamp trafo-drive 0..1 (distortion)");
        editor.addRotary (*this, pf + "lowg",   "LO").setTooltip ("Preamp low EQ gain (dB)");
        editor.addRotary (*this, pf + "midg",   "MID").setTooltip ("Preamp mid EQ gain (dB)");
        editor.addRotary (*this, pf + "hig",    "HI").setTooltip ("Preamp high EQ gain (dB)");
        // ROOT-knott (MIDI root) fjernet fra GUI — param d{i}_root ligger i koden
    }

    void tick() // kalles fra editor-timer
    {
        auto& d = proc.decks[(size_t) idx];
        if ((d.isRecording() || d.hasTape()) && d.playing()) // reels følger speed, står ved STOP
            reelAngle += d.speed() * 0.12;
        double ph = 0.0;
        waveOk = d.getWaveform (wave, 256, ph); // read-only bølgeform av loopen
        wavePh = ph;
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
            const double norm = juce::jlimit (0.0, 1.0, (juce::jmax (proc.deckPeakDbL[(size_t) idx].load(),
                                                                      proc.deckPeakDbR[(size_t) idx].load()) + 60.0) / 63.0);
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

        // LCD/display under spolehjulene: pitch-tekst, og når bånd finnes også
        // read-only bølgeform av loopen + playhead (hvit strek)
        {
            auto pr = juce::Rectangle<int> (r.getX() + 8, topH + reelH - 2, r.getWidth() - 16, lcdH);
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
            juce::String txt;
            if (midi && note >= 0)
            {
                const double mst = 12.0 * std::log2 (midiNoteToSpeed (note, root));
                txt = noteName (note) + "  " + (mst >= 0 ? "+" : "") + juce::String (mst, 1) + " st";
            }
            else
                txt = juce::String (sp, 2) + "x  " + (st >= 0 ? "+" : "") + juce::String (st, 1) + " st";

            if (waveOk)
            {
                // bølgeform av loopen (mono bånd)
                constexpr int n = 256;
                const float cy = pr.getCentreY();
                const float amp = (pr.getHeight() - 4.0f) * 0.5f;
                juce::Path p;
                for (int i = 0; i < n; ++i)
                {
                    const float x = pr.getX() + 3.0f + (pr.getWidth() - 6.0f) * (float) i / (float) (n - 1);
                    const float y = cy - juce::jlimit (-1.0f, 1.0f, wave[(size_t) i]) * amp;
                    if (i == 0) p.startNewSubPath (x, y);
                    else        p.lineTo (x, y);
                }
                g.setColour (theme::amber.withAlpha (0.85f));
                g.strokePath (p, juce::PathStrokeType (1.0f));
                // playhead
                const float px = pr.getX() + 3.0f + (pr.getWidth() - 6.0f) * (float) wavePh;
                g.setColour (juce::Colours::white.withAlpha (0.8f));
                g.drawLine (px, (float) pr.getY() + 1.0f, px, (float) pr.getBottom() - 1.0f, 1.2f);
                // start/stopp-markører på bølgeformen: grønn = START, rød = STOP
                const float f0 = (float) proc.param (pf + "lstart");
                const float f1 = (float) proc.param (pf + "lstop");
                auto mx = [&] (float f) { return pr.getX() + 3.0f + (pr.getWidth() - 6.0f) * f; };
                g.setColour (juce::Colour (0xff6fbf5a));
                g.drawLine (mx (f0), (float) pr.getY() + 1.0f, mx (f0), (float) pr.getBottom() - 1.0f, 1.5f);
                g.setColour (juce::Colour (0xffff3b30));
                g.drawLine (mx (f1), (float) pr.getY() + 1.0f, mx (f1), (float) pr.getBottom() - 1.0f, 1.5f);
                // pitch-tekst på høyre side, over bølgeformen
                const auto tr = juce::Rectangle<int> (pr.getRight() - 76, pr.getY(), 74, pr.getHeight());
                g.setColour (bgDeep);
                g.fillRect (tr);
                g.setFont (monoFont (8.0f, true));
                g.setColour (detuned || midi ? amberHot : theme::text);
                g.drawText (txt, tr, juce::Justification::centred);
            }
            else
            {
                g.setFont (monoFont (12.0f, true));
                g.setColour (detuned || midi ? amberHot : text);
                g.drawText (txt, pr, juce::Justification::centred);
            }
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

        // tittel på preamp-raden — i tomrommet mellom kontroll-rad og preamp-rad
        const int gapY = topH + reelH + lcdH + ioH + 6 + btnRowH; // +6 = reduced(6) i resized
        g.setFont (monoFont (7.5f, true));
        g.setColour (textDim);
        g.drawText ("PREAMP 1073/1081", r.getX() + 8, gapY, 120, gapH, juce::Justification::centredLeft);

        // skillelinje mellom preamp-rad og fader-rad, så de to etikett-radene ikke kolliderer
        const int divY = gapY + gapH + neveH - 3;
        g.setColour (line.withAlpha (0.5f));
        g.drawLine ((float) r.getX() + 6, (float) divY, (float) r.getRight() - 6, (float) divY, 1.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6);

        auto top = r.removeFromTop (topH);
        // båndlengde-knott øverst høyre — samme størrelse som kontroll-knottene
        for (auto& c : getChildren())
            if (auto* k = dynamic_cast<Knob*> (c))
                if (k->slider.getTooltip().startsWith (TapeDeckVstAudioProcessor::deckPrefix (idx) + "loop"))
                    k->setBounds (top.removeFromRight (58).reduced (0, 2));
        // WAV (bounce)-knapp i topp-raden, rett før båndlengde-knotten
        for (auto& c : getChildren())
            if (auto* b = dynamic_cast<juce::TextButton*> (c))
                b->setBounds (top.getRight() - 46, top.getY() + 2, 42, topH - 4);

        r.removeFromTop (reelH + lcdH + ioH); // spolehjul/LCD/INN-UT tegnes i paint

        // rad 1: kontroll — knapper (REC ERASE LIVE REV) + PITCH + START/STOP-knotter
        auto btnRow = r.removeFromTop (btnRowH);
        r.removeFromTop (gapH); // tom rad (PREAMP-tittel tegnes i paint)
        const int bw = 30;
        const int bh = juce::jmin (42, btnRow.getHeight() - 4);
        const int by = btnRow.getY() + (btnRow.getHeight() - bh) / 2;
        int btnX = btnRow.getX();
        for (auto& c : getChildren())
            if (auto* b = dynamic_cast<juce::Button*> (c))
            {
                if (dynamic_cast<juce::TextButton*> (b) != nullptr)
                    continue; // WAV-knappen bor i topp-raden, ikke i kontroll-raden
                b->setBounds (btnX, by, bw, bh);
                btnX += bw + 3;
            }
        // PITCH + START + STOP — alle like store (konsekvent visuelt vokabular)
        const int kw = 58;
        const char* ctlIds[3] = { "speed", "lstart", "lstop" };
        for (int q = 0; q < 3; ++q)
            for (auto& c : getChildren())
                if (auto* k = dynamic_cast<Knob*> (c))
                    if (k->slider.getTooltip().startsWith (TapeDeckVstAudioProcessor::deckPrefix (idx) + ctlIds[q]))
                        k->setBounds (btnX + q * (kw + 4), btnRow.getY(), kw, btnRow.getHeight());

        // rad 2: preamp (5 knobs — ROOT er ute av GUI)
        auto neve = r.removeFromTop (neveH);
        int n = 0;
        constexpr int neveCount = 5;
        const int nw = neve.getWidth() / neveCount;
        for (auto& c : getChildren())
            if (auto* k = dynamic_cast<Knob*> (c))
            {
                const auto id = k->slider.getTooltip();
                if (id.startsWith (TapeDeckVstAudioProcessor::deckPrefix (idx) + "loop")
                    || id.startsWith (TapeDeckVstAudioProcessor::deckPrefix (idx) + "speed")
                    || id.startsWith (TapeDeckVstAudioProcessor::deckPrefix (idx) + "lstart")
                    || id.startsWith (TapeDeckVstAudioProcessor::deckPrefix (idx) + "lstop"))
                    continue; // båndlengde i topp-raden, pitch/start/stop i kontroll-raden
                // etiketten i knotten løftes 8 px opp slik at den ikke kolliderer med fader-etiketten under
                k->setBounds (neve.getX() + (n % neveCount) * nw, neve.getY(), nw, neve.getHeight() - 8);
                ++n;
            }

        // rad 3: fem vertikale fadere nederst, hver i eget spor (label over + verdi under i DeckFader)
        auto fadRow = r;
        constexpr int nF = 5;
        const int fw = fadRow.getWidth() / nF; // ~66 px per fader -> mye mer enn 8 px mellomrom
        for (int q = 0; q < nF && q < (int) deckFaders.size(); ++q)
            deckFaders[(size_t) q]->setBounds (fadRow.getX() + q * fw, fadRow.getY(), fw, fadRow.getHeight());
    }

private:
    TapeDeckVstEditor& editor;
    TapeDeckVstAudioProcessor& proc;
    int idx;
    double reelAngle = 0.0;
    float wave[256] {};   // ned-samplet bølgeform av loopen (GUI)
    bool waveOk = false;
    double wavePh = 0.0;    // playhead 0..1
    std::vector<DeckFader*> deckFaders;
    std::vector<std::unique_ptr<DeckFader>> ownedDeckFaders;
    std::vector<std::unique_ptr<juce::Button>> ownedBtns;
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

    static constexpr int labelW = 36, headerH = 40, cell = 48; // celle 48 px, jack 40 px -> 8 px gap

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto r = getLocalBounds();
        // eget panel: mørkere nyanse enn tape-seksjonene + tydelig ramme
        g.setColour (panel.darker (0.12f));
        g.fillRect (r);
        g.setColour (line.brighter (0.4f));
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

        // aktive ruter: tynn orange linje fra kilderad -> jack -> opp til målkolonnen
        for (int rr = 0; rr < R; ++rr)
            for (int cc = 0; cc < C; ++cc)
            {
                if (proc.param (TapeDeckVstAudioProcessor::mxId (rr, cc)) > 0.5f)
                {
                    const float jx = (float) (labelW + cc * cell) + cell * 0.5f;
                    const float jy = (float) (headerH + rr * cell) + cell * 0.5f;
                    g.setColour (amber.withAlpha (0.85f));
                    g.drawLine ((float) labelW - 4.0f, jy, jx, jy, 1.5f);       // kilderad -> jack
                    g.drawLine (jx, jy, jx, (float) headerH - 2.0f, 1.5f);     // jack -> kolonnehode
                    g.fillEllipse (jx - 2.0f, jy - 2.0f, 4.0f, 4.0f);
                }
            }
    }

    void resized() override
    {
        constexpr int R = TapeDeckVstAudioProcessor::kMatrixRows;
        constexpr int C = TapeDeckVstAudioProcessor::kMatrixCols;
        for (int r = 0; r < R; ++r)
            for (int c = 0; c < C; ++c)
                cells[r * C + c]->setBounds (labelW + c * cell + 4, headerH + r * cell + 4, cell - 8, cell - 8);
    }

private:
    TapeDeckVstAudioProcessor& proc;
    juce::Array<JackSlider*> cells;
    std::vector<std::unique_ptr<JackSlider>> owned;
};

//==============================================================================
// MeterPanel — master-målere i venstre kolonne:
//  - OUT: to LED-målere (L/R, etter limiter) med peak-hold-strek + numerisk dB
//  - GR: to smale målere — C = kompressor, L = limiter (0..-24 dB GR)
//  - Goniometer (X/Y stereofelt) + korrelasjonsverdi — nyttig ved eksperimentell
//    lyddesign (mono/ut-av-fase synlig med en gang)
//  - CLIP: latch-LED ved >= 0 dBFS post-limiter (klikk panelet for å resette)
//==============================================================================
class TapeDeckVstEditor::MeterPanel : public juce::Component
{
public:
    explicit MeterPanel (TapeDeckVstAudioProcessor& p) : proc (p) {}

    void latchClip() { clipLatch = true; }

    void mouseDown (const juce::MouseEvent&) override
    {
        clipLatch = false;
        repaint();
    }

    // kalles fra editor-timer: hent L/R-ringbuffer fra prosessoren + beregn korrelasjon
    void updateScope()
    {
        float l[512], r[512];
        int w = 0;
        if (proc.copyScope (l, r, w))
        {
            std::copy (l, l + 512, scL.begin());
            std::copy (r, r + 512, scR.begin());
            scW = w;
            double sxy = 0.0, sxx = 0.0, syy = 0.0;
            for (int i = 0; i < 512; ++i)
            {
                sxy += (double) scL[(size_t) i] * scR[(size_t) i];
                sxx += (double) scL[(size_t) i] * scL[(size_t) i];
                syy += (double) scR[(size_t) i] * scR[(size_t) i];
            }
            corr = (sxx > 1e-9 && syy > 1e-9) ? sxy / std::sqrt (sxx * syy) : 0.0;
            // auto-zoom for goniometeret: sakte decay, så små signaler også får utslag
            float m = 1e-3f;
            for (int i = 0; i < 512; ++i)
                m = juce::jmax (m, juce::jmax (std::abs (scL[(size_t) i]), std::abs (scR[(size_t) i])));
            scopeScale = juce::jmax (m, scopeScale * 0.99f);
        }
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto r = getLocalBounds();
        g.setColour (panel);
        g.fillRect (r);
        g.setColour (line);
        g.drawRect (r, 1);

        const float dbL = proc.masterPeakDbL.load();
        const float dbR = proc.masterPeakDbR.load();
        const float db = juce::jmax (dbL, dbR);

        // peak-hold med tregt decay (~15 dB/s ved 30 Hz repaint)
        holdDb = juce::jmax (db, holdDb - 0.5f);
        if (db <= -199.0f)
            holdDb = -200.0f;

        const int top = 16, bot = r.getHeight() - 16;
        const int h = bot - top;

        // header: OUT | GR | numerisk peak | CLIP-latch
        g.setFont (monoFont (8.0f, true));
        g.setColour (amber);
        g.drawText ("OUT", 8, 3, 24, 10, juce::Justification::centredLeft);
        g.setColour (textDim);
        g.drawText ("GR", 84, 3, 24, 10, juce::Justification::centredLeft);
        g.setFont (monoFont (9.0f, true));
        g.setColour (db >= -5.0f ? juce::Colour (0xffff3b30) : (db >= -15.0f ? amberHot : text));
        g.drawText (juce::String (db, 1) + " dB", 112, 3, 70, 10, juce::Justification::centredLeft);
        const bool clip = clipLatch || proc.masterClip.load();
        g.setFont (monoFont (8.0f, true));
        g.setColour (clip ? juce::Colour (0xffff3b30) : textDim);
        g.drawText ("CLIP", r.getRight() - 46, 3, 28, 10, juce::Justification::centredRight);
        if (clip)
            g.setColour (juce::Colour (0xffff3b30));
        else
            g.setColour (line);
        g.fillEllipse ((float) r.getRight() - 14.0f, 5.0f, 9.0f, 9.0f);
        if (! clip)
            g.drawEllipse ((float) r.getRight() - 14.0f, 5.0f, 9.0f, 9.0f, 1.0f);

        // LUFS (K-veid BS.1770, 400 ms vindu) nederst til høyre
        const float lufs = proc.lufsOut.load();
        g.setFont (monoFont (8.0f, true));
        g.setColour (lufs <= -199.0f ? textDim : text);
        g.drawText (lufs <= -199.0f ? "-inf LUFS" : juce::String (lufs, 1) + " LUFS",
                    r.getRight() - 92, r.getBottom() - 12, 88, 10, juce::Justification::centredRight);

        // OUT L/R (12 segmenter, -60..0 dBFS)
        drawMeter (g, juce::Rectangle<int> (10, top, 16, h), dbL, -60.0f, 0.0f, 12);
        drawMeter (g, juce::Rectangle<int> (28, top, 16, h), dbR, -60.0f, 0.0f, 12);
        // peak-hold-strek over L/R
        if (holdDb > -199.0f)
        {
            const int hy = bot - (int) (juce::jlimit (0.0f, 1.0f, (holdDb + 60.0f) / 60.0f) * h);
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            g.drawLine (9.0f, (float) hy, 45.0f, (float) hy, 1.5f);
        }
        g.setFont (monoFont (7.5f, true));
        g.setColour (textDim);
        g.drawText ("L", 10, bot + 3, 16, 9, juce::Justification::centred);
        g.drawText ("R", 28, bot + 3, 16, 9, juce::Justification::centred);

        // dB-skala ved OUT
        g.setFont (monoFont (7.0f));
        for (int i = 0; i <= 4; ++i)
        {
            const float sdb = -60.0f + i * 15.0f;
            const int y = bot - (int) ((sdb + 60.0f) / 60.0f * h);
            g.setColour (textDim);
            g.drawText (juce::String ((int) sdb), 48, y - 3, 24, 7, juce::Justification::centredLeft);
            g.drawLine (46.0f, (float) y, 50.0f, (float) y, 1.0f);
        }

        // GR: C = kompressor, L = limiter — mengde gain-reduksjon 0..24 dB
        // (0 dB GR = tom måler, mer GR = flere segmenter; grønt -> amber -> rødt)
        drawMeter (g, juce::Rectangle<int> (84, top, 10, h),
                   juce::jlimit (0.0f, 24.0f, proc.compGrDb.load()), 0.0f, 24.0f, 8);
        drawMeter (g, juce::Rectangle<int> (98, top, 10, h),
                   juce::jlimit (0.0f, 24.0f, proc.limGrDb.load()), 0.0f, 24.0f, 8);
        g.setFont (monoFont (7.5f, true));
        g.setColour (textDim);
        g.drawText ("C", 84, bot + 3, 10, 9, juce::Justification::centred);
        g.drawText ("L", 98, bot + 3, 10, 9, juce::Justification::centred);

        // goniometer: X/Y-plott av stereofeltet (L horisontalt, R vertikalt) — størrelse tilpasset panelet
        const int gonioX = 116;
        const int gonioS = juce::jmax (20, juce::jmin (h, r.getWidth() - gonioX - 44));
        const auto gr = juce::Rectangle<float> ((float) gonioX, (float) top, (float) gonioS, (float) gonioS);
        g.setColour (bgDeep);
        g.fillRect (gr);
        g.setColour (line);
        g.drawRect (gr, 1.0f);
        g.setColour (line.withAlpha (0.5f));
        g.drawLine (gr.getCentreX(), gr.getY(), gr.getCentreX(), gr.getBottom(), 0.5f);
        g.drawLine (gr.getX(), gr.getCentreY(), gr.getRight(), gr.getCentreY(), 0.5f);
        const float hx = gr.getWidth() * 0.45f / juce::jmax (scopeScale, 1e-3f);
        const float hy = gr.getHeight() * 0.45f / juce::jmax (scopeScale, 1e-3f);
        for (int k = 0; k < 512; ++k) // k=0 er eldst (mørk), nyest sterkest
        {
            const int idx = (scW + k) & 511;
            const float a = 0.07f + 0.55f * (float) k / 512.0f;
            g.setColour (theme::amberHot.withAlpha (a));
            g.fillRect (gr.getCentreX() + scL[(size_t) idx] * hx - 0.75f,
                        gr.getCentreY() - scR[(size_t) idx] * hy - 0.75f, 1.5f, 1.5f);
        }

        // korrelasjon L/R (-1..+1): +1 = mono/identisk, 0 = bred stereo, negativ = ute av fase
        const int corrX = gonioX + gonioS + 6;
        g.setFont (monoFont (8.0f, true));
        g.setColour (textDim);
        g.drawText ("CORR", corrX, top, 40, 9, juce::Justification::centredLeft);
        g.setFont (monoFont (11.0f, true));
        g.setColour (corr > 0.95f ? juce::Colour (0xff6fbf5a)
                                  : corr < -0.5f ? juce::Colour (0xffff3b30) : amberHot);
        g.drawText (juce::String (corr, 2), corrX, top + 10, r.getWidth() - corrX - 4, 14,
                    juce::Justification::centredLeft);
    }

private:
    // Rød sone kun øverste segment (-5..0 dB) — rødt skal bety "nær full skala"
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
            g.setColour (i < lit ? (frac > 0.91f ? juce::Colour (0xffff3b30)
                                                 : frac > 0.75f ? amberHot
                                                                : juce::Colour (0xff6fbf5a))
                                 : line.withAlpha (0.5f));
            g.fillRect (seg);
        }
    }

    TapeDeckVstAudioProcessor& proc;
    float holdDb = -200.0f;
    bool clipLatch = false;
    std::array<float, 512> scL {}, scR {};
    int scW = 0;
    double corr = 0.0;
    float scopeScale = 1e-3f; // auto-zoom (running peak med treg decay)
};

//==============================================================================
// PhaseButton — Ø-knapp som tegner symbolet selv (sirkel + skråstrek), så det
// ikke blir font-avhengig (tekst-"Ø" kan se ut som Å i små størrelser).
//==============================================================================
class PhaseButton : public juce::ToggleButton
{
public:
    PhaseButton() : juce::ToggleButton (juce::String()) { setClickingTogglesState (true); }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        using namespace theme;
        auto r = getLocalBounds().toFloat().reduced (1.5f);
        g.setColour (down ? bgDeep : (highlighted ? panel.brighter (0.12f) : panelAlt));
        g.fillRoundedRectangle (r, 3.0f);
        const bool on = getToggleState();
        g.setColour (on ? amberHot : line);
        g.drawRoundedRectangle (r, 3.0f, on ? 2.0f : 1.0f);
        const float cx = r.getCentreX(), cy = r.getCentreY();
        const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.30f;
        g.setColour (on ? amberHot : theme::text);
        g.drawEllipse (cx - rad, cy - rad, rad * 2.0f, rad * 2.0f, 1.8f);
        g.drawLine (cx - rad * 0.75f, cy + rad * 0.75f, cx + rad * 0.75f, cy - rad * 0.75f, 1.8f);
    }
};

//==============================================================================
// MixerPanel — mikser for de 4 dekkene (nedre stripe): horisontal nivåmåler over
// en horisontal VOL-fader, samt PAN-knott og Ø (fasevending) per kanal.
// Alt summeres på master-bussen (post-matrise). Én kontroll per parameter.
//==============================================================================
class TapeDeckVstEditor::MixerPanel : public juce::Component
{
public:
    static constexpr int headerH = 18, height = 92;

    MixerPanel (TapeDeckVstEditor& ed, TapeDeckVstAudioProcessor& p) : editor (ed), proc (p) {}

    void build()
    {
        for (int i = 0; i < TapeDeckVstAudioProcessor::kNumDecks; ++i)
        {
            const auto pf = TapeDeckVstAudioProcessor::deckPrefix (i);
            const auto tn = "T" + juce::String (i + 1);
            // fasevending (Ø) per spor — tegnet symbol, ikke font-glyph
            auto b = std::make_unique<PhaseButton>();
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (pf + "phase")))
                phaseAtts.push_back (std::make_unique<juce::ButtonParameterAttachment> (*p, *b));
            b->setTooltip (pf + "phase - phase invert " + tn + " (polarity flip on the master bus)");
            phaseButtons.push_back (b.get());
            addAndMakeVisible (*b);
            ownedButtons.push_back (std::move (b));
            // PAN per spor (needs stereo out)
            auto& panS = editor.addRotary (*this, pf + "pan", "PAN");
            panS.setTooltip (pf + "pan - pan " + tn + " L/R in the stereo field (needs stereo output)");
            panKnobs.push_back (dynamic_cast<Knob*> (panS.getParentComponent()));
            // horisontal VOL-fader per spor (label over, verdi under, meter over der igjen)
            auto f = std::make_unique<DeckFader> (*proc.apvts, pf + "vol", tn, true);
            f->slider.setTooltip ("Mixer VOL " + tn + " (post-matrix, MASTER bus only - does not affect deck-to-deck) - drag, Shift=fin, Ctrl/Cmd=finer, dbl-click=reset");
            editor.registerDrag (f->slider, pf + "vol");
            volFaders.push_back (f.get());
            addAndMakeVisible (*f);
            ownedFaders.push_back (std::move (f));
        }
    }

    juce::Rectangle<int> chanArea() const
    {
        auto r = getLocalBounds().reduced (4);
        r.removeFromTop (headerH);
        return r;
    }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto r = getLocalBounds();
        g.setColour (panel);
        g.fillRect (r);
        g.setColour (line);
        g.drawRect (r, 2);
        theme::drawScrews (g, r, line);

        g.setFont (monoFont (9.0f, true));
        g.setColour (amber);
        g.drawText ("MIXER", 8, 3, 60, headerH - 4, juce::Justification::centredLeft);
        g.setFont (monoFont (8.0f));
        g.setColour (textDim);
        g.drawText ("deck VOL + PAN -> master bus | Ø = phase invert (PAN needs stereo out)",
                    72, 4, r.getWidth() - 80, headerH - 6, juce::Justification::centredLeft);

        // horisontal nivåmåler per kanal (like lang som faderen, over den) —
        // to tynne bars: L over, R under (i mono er de like). Med peak-hold (hvit strek).
        const auto area = chanArea();
        const int cw = area.getWidth() / TapeDeckVstAudioProcessor::kNumDecks;
        for (int i = 0; i < TapeDeckVstAudioProcessor::kNumDecks; ++i)
        {
            const int fx = area.getX() + i * cw + 94;
            const int fw = cw - 98;
            // post-mikser nivå (etter matrise-OUT x VOL x Ø x PAN) — pan-resultatet syns på L/R-barene
            drawChanMeter (g, fx, area.getY(), fw, 5, proc.mixerPeakDbL[(size_t) i].load(), holdL[(size_t) i]);
            drawChanMeter (g, fx, area.getY() + 6, fw, 5, proc.mixerPeakDbR[(size_t) i].load(), holdR[(size_t) i]);
        }
    }

private:
    // hjelper: horisontal måler med peak-hold
    static void drawChanMeter (juce::Graphics& g, int x, int y, int w, int h, float db, float& hold)
    {
        using namespace theme;
        hold = juce::jmax (db, hold - 0.5f); // peak-hold decay ~15 dB/s ved 30 Hz repaint
        if (db <= -199.0f)
            hold = -200.0f;
        const auto r = juce::Rectangle<int> (x, y, w, h);
        g.setColour (bgDeep);
        g.fillRect (r);
        g.setColour (line);
        g.drawRect (r, 1);
        const float norm = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setColour (db >= -5.0f ? juce::Colour (0xffff3b30)
                                 : db >= -15.0f ? amberHot
                                                : juce::Colour (0xff6fbf5a));
        g.fillRect (r.getX() + 1, r.getY() + 1,
                    juce::jmax (0, (int) ((r.getWidth() - 2) * norm)), r.getHeight() - 2);
        if (hold > -199.0f)
        {
            const int hx = r.getX() + 1 + (int) ((r.getWidth() - 2)
                                * juce::jlimit (0.0f, 1.0f, (hold + 60.0f) / 60.0f));
            g.setColour (juce::Colours::white.withAlpha (0.75f));
            g.drawLine ((float) hx, (float) r.getY(), (float) hx, (float) r.getBottom(), 1.2f);
        }
    }

public:

    void resized() override
    {
        const auto area = chanArea();
        const int cw = area.getWidth() / TapeDeckVstAudioProcessor::kNumDecks;
        for (int i = 0; i < TapeDeckVstAudioProcessor::kNumDecks; ++i)
        {
            const auto ch = juce::Rectangle<int> (area.getX() + i * cw, area.getY(), cw, area.getHeight());
            if (i < (int) phaseButtons.size())
                phaseButtons[(size_t) i]->setBounds (ch.getX() + 2, ch.getCentreY() - 12, 30, 24);
            if (i < (int) panKnobs.size() && panKnobs[(size_t) i] != nullptr)
                panKnobs[(size_t) i]->setBounds (ch.getX() + 36, ch.getY(), 54, ch.getHeight());
            // horisontal VOL-fader (meter over er tegnet i paint) — label over, verdi under
            if (i < (int) volFaders.size())
                volFaders[(size_t) i]->setBounds (ch.getX() + 94, ch.getY() + 13, cw - 98,
                                                  ch.getHeight() - 13);
        }
    }

private:
    TapeDeckVstEditor& editor;
    TapeDeckVstAudioProcessor& proc;
    std::vector<PhaseButton*> phaseButtons;
    std::vector<Knob*> panKnobs;
    std::vector<DeckFader*> volFaders;
    std::vector<std::unique_ptr<PhaseButton>> ownedButtons;
    std::vector<std::unique_ptr<DeckFader>> ownedFaders;
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> phaseAtts;
    float holdL[4] = { -200.0f, -200.0f, -200.0f, -200.0f };
    float holdR[4] = { -200.0f, -200.0f, -200.0f, -200.0f };
};

//==============================================================================
// CompGraph — grafisk fremstilling av kompressorens overføringskurve
// (inn dB -> ut dB, -60..0, med terskel, knee og ratio). Oppdateres via timer.
//==============================================================================
class CompGraph : public juce::Component
{
public:
    explicit CompGraph (TapeDeckVstAudioProcessor& p) : proc (p) {}

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto r = getLocalBounds().toFloat().reduced (3.0f);
        g.setColour (bgDeep);
        g.fillRect (r);
        g.setColour (line);
        g.drawRect (r, 1.0f);

        const double thr = proc.param ("mc_thr");                    // dB
        const double ratio = juce::jmax (1.0, (double) proc.param ("mc_ratio"));
        const double knee = juce::jmax (0.0, (double) proc.param ("mc_knee"));
        auto px = [&] (double db) { return r.getX() + (float) ((db + 60.0) / 60.0) * r.getWidth(); };
        auto py = [&] (double db) { return r.getBottom() - (float) ((db + 60.0) / 60.0) * r.getHeight(); };

        // referanse y=x
        g.setColour (line.withAlpha (0.6f));
        g.drawLine (px (-60.0f), py (-60.0f), px (0.0f), py (0.0f), 1.0f);
        // terskel-linje
        g.setColour (textDim.withAlpha (0.7f));
        g.drawLine (px ((float) thr), r.getY(), px ((float) thr), r.getBottom(), 0.5f);

        // overføringskurve med myk knee
        juce::Path curve;
        const double t0 = thr - knee * 0.5, t1 = thr + knee * 0.5;
        for (int i = 0; i <= 100; ++i)
        {
            const double in = -60.0 + 60.0 * i / 100.0;
            double out;
            if (in <= t0) out = in;
            else if (in >= t1) out = thr + (in - thr) / ratio;
            else out = in + (1.0 / ratio - 1.0) * (in - t0) * (in - t0) / (2.0 * juce::jmax (0.001, knee));
            if (i == 0) curve.startNewSubPath (px (in), py (out));
            else curve.lineTo (px (in), py (out));
        }
        g.setColour (amberHot);
        g.strokePath (curve, juce::PathStrokeType (1.5f));
    }

private:
    TapeDeckVstAudioProcessor& proc;
};

//==============================================================================
// SettingsPanel — innstillinger (vises/skjules med SET-knappen i tittel-raden):
// MIDI pitch per deck (root-note), POLY, HQ-metning. Parametrene ligger i DSP.
//==============================================================================
class TapeDeckVstEditor::SettingsPanel : public juce::Component
{
public:
    explicit SettingsPanel (TapeDeckVstAudioProcessor& p) : proc (p) {}

    void build()
    {
        title.setText ("SETTINGS", juce::dontSendNotification);
        title.setColour (juce::Label::textColourId, theme::amber);
        title.setFont (monoFont (10.0f, true));
        addAndMakeVisible (title);

        hint.setText ("MIDI pitch per deck: speed = 2^((note-root)/12) | root = note the tape is assumed to play at 1.00x",
                      juce::dontSendNotification);
        hint.setColour (juce::Label::textColourId, theme::textDim);
        hint.setFont (monoFont (7.5f));
        hint.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (hint);

        auto mkToggle = [this] (const juce::String& id, const juce::String& text)
        {
            auto b = std::make_unique<juce::ToggleButton> (text);
            b->setClickingTogglesState (true);
            b->setTooltip (id + " - " + text);
            b->setWantsKeyboardFocus (false);
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (id)))
                btnAtts.push_back (std::make_unique<juce::ButtonParameterAttachment> (*p, *b));
            addAndMakeVisible (*b);
            toggles.push_back (b.get());
            owned.push_back (std::move (b));
        };
        mkToggle ("poly", "POLY");
        mkToggle ("hq_sat", "HQ SAT 2x");

        for (int i = 0; i < TapeDeckVstAudioProcessor::kNumDecks; ++i)
        {
            const auto pf = TapeDeckVstAudioProcessor::deckPrefix (i);
            auto lbl = std::make_unique<juce::Label> (juce::String(), "DECK " + juce::String (i + 1));
            lbl->setColour (juce::Label::textColourId, theme::text);
            lbl->setFont (monoFont (8.5f, true));
            lbl->setJustificationType (juce::Justification::centredLeft);
            addAndMakeVisible (*lbl);
            labels.push_back (lbl.get());
            owned.push_back (std::move (lbl));

            mkToggle (pf + "midi", "MIDI");

            auto cb = std::make_unique<juce::ComboBox>();
            for (int n = 12; n <= 108; n += 12)
                cb->addItem ("C" + juce::String (n / 12 - 1) + " (" + juce::String (n) + ")", n); // C1=24 osv.
            cb->setTooltip (pf + "root - MIDI root note the tape is assumed to play at speed 1.00x");
            auto* rp = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter (pf + "root"));
            rootParams.push_back (rp);
            cb->onChange = [cbp = cb.get(), rp] {
                if (rp != nullptr && cbp->getSelectedId() > 0)
                {
                    rp->beginChangeGesture();
                    rp->setValueNotifyingHost (rp->convertTo0to1 ((float) cbp->getSelectedId()));
                    rp->endChangeGesture();
                }
            };
            addAndMakeVisible (*cb);
            rootCombos.push_back (cb.get());
            owned.push_back (std::move (cb));
            syncRootCombo ((int) rootCombos.size() - 1);
        }
    }

    void syncRootCombo (int i)
    {
        if (rootParams[(size_t) i] == nullptr)
            return;
        const int want = (int) std::lround (rootParams[(size_t) i]->convertFrom0to1 (
            rootParams[(size_t) i]->getValue())); // MIDI-notenummer (24 = C1)
        int best = 0, bestD = 1000;
        for (int k = 0; k < rootCombos[(size_t) i]->getNumItems(); ++k)
        {
            const int d = std::abs (rootCombos[(size_t) i]->getItemId (k) - want);
            if (d < bestD) { bestD = d; best = k; }
        }
        rootCombos[(size_t) i]->setSelectedItemIndex (best, juce::dontSendNotification);
    }

    void syncAll() { for (int i = 0; i < (int) rootCombos.size(); ++i) syncRootCombo (i); }

    void paint (juce::Graphics& g) override
    {
        using namespace theme;
        const auto r = getLocalBounds();
        g.setColour (panel.darker (0.06f));
        g.fillRect (r);
        g.setColour (amber.withAlpha (0.7f));
        g.drawRect (r, 2);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        title.setBounds (r.removeFromTop (18));
        auto g = r.removeFromTop (24);
        if (toggles.size() >= 2)
        {
            toggles[0]->setBounds (g.getX(), g.getY(), 60, 20);        // POLY
            toggles[1]->setBounds (g.getX() + 66, g.getY(), 90, 20);    // HQ SAT 2x
        }
        for (int i = 0; i < TapeDeckVstAudioProcessor::kNumDecks; ++i)
        {
            auto row = r.removeFromTop (26);
            if (i < (int) labels.size())
                labels[(size_t) i]->setBounds (row.getX(), row.getY(), 52, 22);
            if (2 + i < (int) toggles.size())
                toggles[(size_t) (2 + i)]->setBounds (row.getX() + 56, row.getY(), 56, 22); // MIDI
            if (i < (int) rootCombos.size())
                rootCombos[(size_t) i]->setBounds (row.getX() + 118, row.getY(), 100, 22);   // ROOT
        }
        hint.setBounds (r);
    }

private:
    TapeDeckVstAudioProcessor& proc;
    juce::Label title { {}, "SETTINGS" }, hint { {}, "" };
    std::vector<juce::ToggleButton*> toggles;
    std::vector<juce::Label*> labels;
    std::vector<juce::ComboBox*> rootCombos;
    std::vector<juce::RangedAudioParameter*> rootParams;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> btnAtts;
};

//==============================================================================
// EditorContent — wrapper som alltid ligger på design-størrelse (designW x designH);
// editoren skalerer denne med en transform når brukeren resizer (zoom).
//==============================================================================
class EditorContent : public juce::Component
{
public:
    explicit EditorContent (TapeDeckVstEditor& e) : ed (e) {}
    void paint (juce::Graphics& g) override { ed.paintContent (g, getLocalBounds()); }
    void resized() override { ed.layoutContent (getLocalBounds()); }
private:
    TapeDeckVstEditor& ed;
};

//==============================================================================
TapeDeckVstEditor::TapeDeckVstEditor (TapeDeckVstAudioProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p)
{
    laf = std::make_unique<PluginLookAndFeel>();
    setLookAndFeel (laf.get()); // arves av alle barn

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

    // POLY / MIDI-status / LIM-seksjon (LIM, LIM THR, REL, LA) er fjernet fra GUI —
    // paramene ligger fortsatt i koden (limiter kjører i DSP med default-verdier).

    // kort hjelpetekst nederst i venstre kolonne
    infoL.setColour (juce::Label::textColourId, theme::textDim);
    infoL.setFont (monoFont (8.0f));
    infoL.setJustificationType (juce::Justification::topLeft);
    infoL.setText ("REC record | PLAY run/stop | ERASE clear | LIVE host-loop | REV reverse\n"
                   "FLUT/WORN/EAT/SAT tape char | OUT = deck out (also to other decks)\n"
                   "MIXER: VOL + PAN + phase per deck | COMP graph + THR/W-D/RATIO/KNEE/MAKE\n"
                   "faders: drag 1:1, Shift=0.25x, Ctrl/Cmd=0.1x, dbl-click=reset",
                   juce::dontSendNotification);
    addAndMakeVisible (infoL);

    // Master-kompressor: toggle + THR/W-D/RATIO/KNEE/MAKE som knotter med value readout
    compHead.setColour (juce::Label::textColourId, theme::amber);
    compHead.setFont (monoFont (9.0f, true));
    addAndMakeVisible (compHead);
    addAndMakeVisible (mcB);
    mcB.setClickingTogglesState (true);
    buttonAttachments.push_back (std::make_unique<juce::ButtonParameterAttachment> (
        *dynamic_cast<juce::RangedAudioParameter*> (proc.apvts->getParameter ("mc_on")), mcB));
    addRotary (*this, "mc_thr", "THR");
    addRotary (*this, "mc_wet", "W/D");   // wet/dry på kompressoren
    addRotary (*this, "mc_ratio", "RATIO");
    addRotary (*this, "mc_knee", "KNEE");
    addRotary (*this, "mc_gain", "MAKE"); // makeup gain etter kompressor
    // crosstalk mellom dekkene (0..2, 1.0 = normal bånd-bleed) — egen knott i venstre kolonne
    addRotary (*this, "xtalk", "X-TALK")
        .setTooltip ("xtalk - crosstalk: bleed between the 4 tape decks (record + playback). 1.0 = normal tape bleed, 2.0 = extreme");
    addRotary (*this, "tone", "TONE")
        .setTooltip ("tone - tape tone: HF rolloff on the master bus (0 = flat, 1 = dark tape)");
    addRotary (*this, "width", "WIDTH")
        .setTooltip ("width - master stereo width (0 = mono, 1 = normal, 1.5 = wide)");
    addRotary (*this, "hum", "HUM")
        .setTooltip ("hum - mains hum (50 Hz + harmonics) on the master bus, very low level");
    // value readouts på comp-knottene
    auto setKnobVal = [this] (const juce::String& id, std::function<juce::String (double)> f)
    {
        for (auto& k : ownedKnobs)
            if (auto* kn = dynamic_cast<Knob*> (k.get()))
                if (kn->slider.getTooltip().startsWith (id)) // "id" eller "id - ..." (tooltip kan overskrives)
                {
                    kn->setValueDisplay (std::move (f));
                    return;
                }
    };
    setKnobVal ("mc_thr",   [] (double v) { return juce::String (v, 1) + " dB"; });
    setKnobVal ("mc_ratio", [] (double v) { return juce::String (v, 1) + ":1"; });
    setKnobVal ("mc_knee",  [] (double v) { return juce::String (v, 1) + " dB"; });
    setKnobVal ("mc_gain",  [] (double v) { return juce::String (v >= 0.0 ? "+" : "") + juce::String (v, 1) + " dB"; });
    setKnobVal ("mc_wet",   [] (double v) { return juce::String (v * 100.0, 0) + "%"; });
    setKnobVal ("xtalk",    [] (double v) { return juce::String (v, 2) + "x"; });
    setKnobVal ("tone",     [] (double v) { return juce::String (v * 100.0, 0) + "%"; });
    setKnobVal ("width",    [] (double v) { return juce::String (v, 2) + "x"; });
    setKnobVal ("hum",      [] (double v) { return juce::String (v * 100.0, 0) + "%"; });

    // grafisk overføringskurve for kompressoren
    compGraph = std::make_unique<CompGraph> (proc);
    addAndMakeVisible (*compGraph);

    matrix = std::make_unique<MatrixPanel> (proc);
    matrix->build();
    addAndMakeVisible (*matrix);

    meterPanel = std::make_unique<MeterPanel> (proc);
    addAndMakeVisible (*meterPanel);

    mixerPanel = std::make_unique<MixerPanel> (*this, proc);
    mixerPanel->build();
    addAndMakeVisible (*mixerPanel);

    for (int i = 0; i < TapeDeckVstAudioProcessor::kNumDecks; ++i)
    {
        strips[(size_t) i] = std::make_unique<DeckStrip> (*this, proc, i);
        addAndMakeVisible (*strips[(size_t) i]);
    }

    // --- presets (Init + brukerspesifikke fra bruker-mappen) ---
    defaultState = proc.factoryState.isValid() ? proc.factoryState : proc.apvts->copyState();
    presetL.setColour (juce::Label::textColourId, theme::amber);
    presetL.setFont (monoFont (8.5f, true));
    presetL.setJustificationType (juce::Justification::centredRight);
    presetBox.setTextWhenNothingSelected ("Init");
    presetBox.setTooltip ("Presets - Init = factory default; SAVE stores the current state, DEL removes the selected user preset");
    presetSaveB.setTooltip ("Save current state as a user preset");
    presetDelB.setTooltip ("Delete the selected user preset");
    for (auto* b : { &presetSaveB, &presetDelB })
    {
        b->setColour (juce::TextButton::buttonColourId, theme::panelAlt);
        b->setColour (juce::TextButton::textColourOffId, theme::text);
        b->setColour (juce::TextButton::buttonOnColourId, theme::amber);
        b->setColour (juce::TextButton::textColourOnId, theme::bgDeep);
        b->setWantsKeyboardFocus (false);
    }
    presetBox.onChange = [this] { loadPresetId (presetBox.getSelectedId()); };
    presetSaveB.onClick = [this] { savePreset(); };
    presetDelB.onClick = [this] { deletePreset(); };
    refreshPresetList();
    addAndMakeVisible (presetL);
    addAndMakeVisible (presetBox);
    addAndMakeVisible (presetSaveB);
    addAndMakeVisible (presetDelB);

    // SET-knapp (innstillinger: MIDI root per deck, POLY, HQ-sat)
    settingsB.setTooltip ("Settings: MIDI pitch root per deck, POLY mode, HQ saturation (2x)");
    settingsB.setColour (juce::TextButton::buttonColourId, theme::panelAlt);
    settingsB.setColour (juce::TextButton::textColourOffId, theme::text);
    settingsB.setWantsKeyboardFocus (false);
    settingsB.onClick = [this] { settingsPanel->setVisible (! settingsPanel->isVisible()); };
    addAndMakeVisible (settingsB);

    // --- verdi-boble (vises mens man drar en slider) ---
    dragBubble.setColour (juce::Label::backgroundColourId, theme::panelAlt.withAlpha (0.95f));
    dragBubble.setColour (juce::Label::outlineColourId, theme::amber);
    dragBubble.setColour (juce::Label::textColourId, theme::text);
    dragBubble.setFont (monoFont (9.0f, true));
    dragBubble.setJustificationType (juce::Justification::centred);
    dragBubble.setVisible (false);
    dragBubble.setBorderSize (juce::BorderSize<int> (1));

    // --- content-wrapper: alle kontrollere flyttes inn, editor skalerer ved zoom ---
    designH = 30 + 2 * DeckStrip::totalH + 32 + MixerPanel::height + 4;
    content = std::make_unique<EditorContent> (*this);
    for (int i = getNumChildComponents() - 1; i >= 0; --i)
        content->addAndMakeVisible (*getChildComponent (i));
    addAndMakeVisible (*content);
    settingsPanel = std::make_unique<SettingsPanel> (proc);
    settingsPanel->build();
    content->addAndMakeVisible (*settingsPanel); // over resten, under boblen
    settingsPanel->setVisible (false);           // lukket som default — åpnes med SET
    content->addAndMakeVisible (dragBubble); // øverst
    content->setBounds (0, 0, designW, designH);

    setSize (designW, designH); // 2x2 decks + mikser nederst
    setResizable (true, true);    // brukeren kan endre størrelse -> zoom (aspect låst under)
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio ((double) designW / (double) designH);
        c->setMinimumSize (designW / 2, designH / 2);
        c->setMaximumSize (designW * 3, designH * 3);
    }
    // tilpass start-størrelse til skjermen, så hele GUI-en er synlig med én gang
    if (auto* disp = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const auto area = disp->userArea;
        const float sMax = juce::jmin ((area.getWidth() - 40.0f) / (float) designW,
                                       (area.getHeight() - 120.0f) / (float) designH);
        if (sMax < 1.0f)
            setSize (juce::jmax (designW / 2, (int) (designW * juce::jmax (0.5f, sMax))),
                     juce::jmax (designH / 2, (int) (designH * juce::jmax (0.5f, sMax))));
    }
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
    registerDrag (slider, id);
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
    registerDrag (raw, id);
    return raw;
}

//==============================================================================
// Verdi-boble mens man drar: viser gjeldende verdi over slideren
//==============================================================================
void TapeDeckVstEditor::registerDrag (juce::Slider& s, const juce::String& id)
{
    dragSliders.push_back ({ &s, id });
    s.onDragStart = [this, &s] { dragging = &s; dragBubble.setVisible (true); updateBubble(); };
    s.onDragEnd   = [this, &s] { if (dragging == &s) { dragging = nullptr; dragBubble.setVisible (false); } };
}

void TapeDeckVstEditor::updateBubble()
{
    if (dragging == nullptr || content == nullptr)
        return;
    juce::String id;
    for (auto& p : dragSliders)
        if (p.first == dragging) { id = p.second; break; }
    const double v = dragging->getValue();
    juce::String t;
    if (id.endsWith ("outfader") || id.endsWith ("_vol"))
        t = v <= 0.001 ? "-inf dB" : juce::String (-60.0 + 60.0 * v, 1) + " dB";
    else
        t = juce::String (v, 2);
    dragBubble.setText (t, juce::dontSendNotification);
    auto r = content->getLocalArea (dragging, dragging->getLocalBounds());
    dragBubble.setBounds (juce::jlimit (0, designW - 80, r.getCentreX() - 40),
                          juce::jmax (0, r.getY() - 22), 80, 18);
    dragBubble.toFront (false);
}

//==============================================================================
// Presets — "Init" (factory) + brukerspesifikke .tdpreset-filer i bruker-mappen
//==============================================================================
juce::File TapeDeckVstEditor::presetDir() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("TapeDeck").getChildFile ("Presets");
}

void TapeDeckVstEditor::refreshPresetList()
{
    presetFiles.clear();
    auto dir = presetDir();
    if (dir.isDirectory())
    {
        auto files = dir.findChildFiles (juce::File::findFiles, false, "*.tdpreset");
        files.sort();
        for (auto& f : files)
            presetFiles.push_back (f);
    }
    const int sel = presetBox.getSelectedId();
    presetBox.clear();
    presetBox.addItem ("Init", 1);
    for (size_t i = 0; i < presetFiles.size(); ++i)
        presetBox.addItem (presetFiles[i].getFileNameWithoutExtension(), (int) i + 2);
    presetBox.setSelectedId (sel >= 1 && sel <= (int) presetFiles.size() + 1 ? sel : 1,
                             juce::dontSendNotification);
}

void TapeDeckVstEditor::loadPresetId (int id)
{
    if (id == 1)
        proc.apvts->replaceState (defaultState);
    else if (id >= 2 && (size_t) (id - 2) < presetFiles.size())
        if (auto xml = juce::XmlDocument::parse (presetFiles[(size_t) (id - 2)]))
            proc.apvts->replaceState (juce::ValueTree::fromXml (*xml));
}

void TapeDeckVstEditor::savePreset()
{
    auto* w = new juce::AlertWindow ("Save preset", "Preset name:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", "", "Preset name", false);
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int result) {
        if (result != 1)
            return;
        const auto name = w->getTextEditorContents ("name").trim();
        if (name.isEmpty())
            return;
        auto state = proc.apvts->copyState();
        state.setProperty ("presetName", name, nullptr);
        auto f = presetDir().getChildFile (name + ".tdpreset");
        f.getParentDirectory().createDirectory();
        f.replaceWithText (state.toXmlString(), false, false);
        refreshPresetList();
        for (int i = 0; i < presetBox.getNumItems(); ++i)
            if (presetBox.getItemText (i) == name)
            {
                presetBox.setSelectedId (i + 1, juce::dontSendNotification);
                break;
            }
    }), true);
}

void TapeDeckVstEditor::deletePreset()
{
    const int id = presetBox.getSelectedId();
    if (id >= 2 && (size_t) (id - 2) < presetFiles.size())
    {
        presetFiles[(size_t) (id - 2)].deleteFile();
        refreshPresetList();
        presetBox.setSelectedId (1, juce::sendNotification);
    }
}

void TapeDeckVstEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::bgDeep);
}

// kalles av EditorContent — content har alltid design-størrelse, så tegning blir identisk ved alle zoom
void TapeDeckVstEditor::paintContent (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    using namespace theme;
    g.fillAll (bgDeep);

    // toppbjælke: transformator-symbol + tittel (+ presets helt høyre, layout i layoutContent)
    auto top = bounds.removeFromTop (34);
    theme::drawTransformerSymbol (g, top.removeFromLeft (30).toFloat().reduced (3.0f), amber);
    g.setFont (monoFont (13.0f, true));
    g.setColour (amber);
    g.drawText ("TRANSFORMATOR TAPE DECK - VST", top.removeFromLeft (280), juce::Justification::centredLeft);
    g.setFont (monoFont (9.0f));
    g.setColour (textDim);
    g.drawText ("4 decks | routing matrix | preamp 1073/1081 per deck | VOL mixer + master comp",
               top.withWidth (juce::jmax (0, top.getWidth() - 360)), juce::Justification::centredLeft);
}

void TapeDeckVstEditor::resized()
{
    if (constraining || content == nullptr)
        return;
    // aspect-låst zoom: skaler content slik at hele designet alltid er synlig
    const float s = juce::jmin (getWidth() / (float) designW, getHeight() / (float) designH);
    constraining = true;
    setSize (juce::jmax (80, (int) std::round (designW * s)),
             juce::jmax (80, (int) std::round (designH * s)));
    constraining = false;
    content->setBounds (0, 0, designW, designH);
    content->setTransform (juce::AffineTransform::scale (s));
}

void TapeDeckVstEditor::layoutContent (juce::Rectangle<int> area)
{
    auto r = area.reduced (8);

    auto top = r.removeFromTop (30); // tittel-rad (tegnes i paintContent)

    // mikser-stripe nederst (volum + pan per deck)
    mixerPanel->setBounds (r.removeFromBottom (MixerPanel::height + 4));

    auto body = r;
    const int matrixW = MatrixPanel::labelW + TapeDeckVstAudioProcessor::kMatrixCols * MatrixPanel::cell + 20;
    auto left = body.removeFromLeft (matrixW);

    // matrisen øverst i venstre kolonne
    matrix->setBounds (left.removeFromTop (MatrixPanel::headerH
                                             + TapeDeckVstAudioProcessor::kMatrixRows * MatrixPanel::cell + 10));

    // venstre kolonne under matrisen: MASTER (gain) + COMP (2 rader + graf) + målere + hjelp
    auto sect = left;
    auto placeKnob = [this] (const juce::String& id, juce::Rectangle<int> b)
    {
        for (auto& k : ownedKnobs)
            if (auto* kn = dynamic_cast<Knob*> (k.get()))
                if (kn->slider.getTooltip().startsWith (id))
                {
                    kn->setBounds (b);
                    return;
                }
    };

    // COMP-seksjon øverst i venstre kolonne: rad 1 = toggle + THR + W/D + kurve, rad 2 = RATIO/KNEE/MAKE
    compHead.setBounds (sect.removeFromTop (14));
    auto comp = sect.removeFromTop (146);
    auto cr1 = comp.removeFromTop (66);
    mcB.setBounds (cr1.getX() + 6, cr1.getY() + 4, 52, 22);
    placeKnob ("mc_thr",  { cr1.getX() + 62,  cr1.getY(), 64, 66 });
    placeKnob ("mc_wet",  { cr1.getX() + 130, cr1.getY(), 64, 66 });
    compGraph->setBounds (cr1.getX() + 198, cr1.getY(), cr1.getWidth() - 202, 66); // større graf
    auto cr2 = comp;
    placeKnob ("mc_ratio", { cr2.getX() + 6,   cr2.getY(), 76, cr2.getHeight() });
    placeKnob ("mc_knee",  { cr2.getX() + 86,  cr2.getY(), 76, cr2.getHeight() });
    placeKnob ("mc_gain",  { cr2.getX() + 166, cr2.getY(), 76, cr2.getHeight() });

    // hjelpetekst i midten
    infoL.setBounds (sect.removeFromTop (36).reduced (2, 2));

    // master-karakter-rad under hjelpeteksten: X-TALK + TONE + WIDTH + HUM
    auto xtRow = sect.removeFromTop (52);
    placeKnob ("xtalk", { xtRow.getX() + 4,   xtRow.getY(), 62, 52 });
    placeKnob ("tone",  { xtRow.getX() + 70,  xtRow.getY(), 62, 52 });
    placeKnob ("width", { xtRow.getX() + 136, xtRow.getY(), 62, 52 });
    placeKnob ("hum",   { xtRow.getX() + 202, xtRow.getY(), 62, 52 });

    // nederst: MASTER-fader rett ved siden av OUT-målerne — like høy som meteret
    auto bottom = sect;
    masterHead.setBounds (bottom.removeFromTop (14));
    mgainL.setBounds (bottom.removeFromBottom (12));
    mgainS.setBounds (bottom.getX() + 8, bottom.getY(), 36, bottom.getHeight());
    meterPanel->setBounds (bottom.getX() + 48, bottom.getY() - 14,
                           bottom.getWidth() - 48, bottom.getHeight() + 14);

    // 2x2-rutenett: deck 1-2 øverst, 3-4 nederst
    const int sw = body.getWidth() / 2;
    const int sh = DeckStrip::totalH;
    for (int i = 0; i < TapeDeckVstAudioProcessor::kNumDecks; ++i)
    {
        const int col = i % 2, row = i / 2;
        strips[(size_t) i]->setBounds (body.getX() + col * sw + 4, body.getY() + row * (sh + 4),
                                       sw - 8, sh);
    }

    // preset-rad øverst til høyre i tittel-raden (+ SET-knapp for innstillinger)
    const int rx = r.getRight();
    presetDelB.setBounds (rx - 38, top.getY() + 5, 34, 20);
    presetSaveB.setBounds (rx - 78, top.getY() + 5, 36, 20);
    presetBox.setBounds (rx - 212, top.getY() + 5, 130, 20);
    presetL.setBounds (rx - 262, top.getY() + 8, 46, 14);
    settingsB.setBounds (rx - 316, top.getY() + 5, 48, 20);

    // innstillings-panel: i venstre kolonne (over matrise/comp-området), dekker aldri dekkene
    if (settingsPanel != nullptr)
        settingsPanel->setBounds (left.getX(), left.getY(), matrixW - 8, 300);
}

void TapeDeckVstEditor::timerCallback()
{
    for (auto& s : strips)
        s->tick();
    meterPanel->updateScope(); // goniometer-data + korrelasjon
    meterPanel->repaint(); // master-måler
    if (proc.masterClip.exchange (false))
        meterPanel->latchClip();
    compGraph->repaint(); // overføringskurve følger THR/RATIO/KNEE
    mixerPanel->repaint(); // mikser-meter (L/R + peak-hold)
    matrix->repaint();     // aktive rute-linjer følger tilkoblinger
    if (settingsPanel != nullptr && settingsPanel->isVisible())
        settingsPanel->syncAll();
    // PAN-knottene på hvert deck er kun aktive ved stereo utgang (tooltip = d{i}_pan ...)
    const bool stereo = proc.getBusesLayout().getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    for (auto& k : ownedKnobs)
        if (auto* kn = dynamic_cast<Knob*> (k.get()))
            if (kn->slider.getTooltip().contains ("_pan"))
                kn->slider.setEnabled (stereo);
    // (MIDI-statusvisning fjernet fra GUI — MIDI-logikk ligger fortsatt i prosessoren)
    if (dragging != nullptr)
        updateBubble(); // verdi-boble følger mens man drar
}

} // namespace tr
