#pragma once
#include "PluginProcessor.h"
#include "PluginLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <vector>

namespace tr {

//==============================================================================
// TapeDeckVstEditor — samme "Soviet wave"-look som tape-decket i Transformator-DAW-en:
// 4 deck-paneler med spolehjul, båndløype, LED-måler, LCD-pitchboks og symbolknapper
// (REC/VISK/LIVE), Neve-rad per deck, og rute-matrisen ALLTID synlig som patch-bay
// med messing-jacks.
//==============================================================================
class TapeDeckVstEditor : public juce::AudioProcessorEditor,
                         private juce::Timer
{
public:
    explicit TapeDeckVstEditor (TapeDeckVstAudioProcessor&);
    ~TapeDeckVstEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;

    juce::Slider& addRotary (juce::Component& parent, const juce::String& id,
                             const juce::String& label);
    juce::Button& addToggle (juce::Component& parent, const juce::String& id,
                             const juce::String& text, juce::Colour onCol);
    juce::Slider& addFader (juce::Component& parent, const juce::String& id);
    juce::Button& addSymbol (juce::Component& parent, int sym, const juce::String& text,
                             const juce::String& paramId, const juce::String& tooltip);

    TapeDeckVstAudioProcessor& proc;

private:
    class DeckStrip;
    class MatrixPanel;
    class MeterPanel;

    std::unique_ptr<PluginLookAndFeel> laf;
    std::unique_ptr<MatrixPanel> matrix;
    std::unique_ptr<MeterPanel> meterPanel;
    std::array<std::unique_ptr<DeckStrip>, (size_t) TapeDeckVstAudioProcessor::kNumDecks> strips;

    juce::ToggleButton polyB { "POLY" };
    juce::Slider mgainS { juce::Slider::LinearVertical, juce::Slider::NoTextBox };  // vertikal fader som på deckene
    juce::ToggleButton limB { "LIM" };
    juce::Slider limThrS { juce::Slider::LinearVertical, juce::Slider::NoTextBox }; // vertikal fader
    juce::Label mgainL { {}, "MASTER" };
    juce::Label limL { {}, "LIM THR" };
    juce::Label masterHead { {}, "MASTER" };
    juce::Label compHead { {}, "COMP" };
    juce::ToggleButton mcB { "COMP" };
    juce::Slider mcThrS { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
    juce::Label mcThrL { {}, "THR" };
    juce::Label midiStatusL { {}, "" }; // MIDI-status: holdte noter + hva hver deck følger
    juce::String lastMidiText;

    std::vector<std::unique_ptr<juce::Component>> ownedKnobs; // Knob-komponenter (slider + etikett)
    std::vector<std::unique_ptr<juce::Button>> ownedButtons;
    std::vector<std::unique_ptr<juce::Slider>> ownedFaders;
    std::vector<std::unique_ptr<juce::SliderParameterAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> buttonAttachments;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeDeckVstEditor)
};

} // namespace tr
