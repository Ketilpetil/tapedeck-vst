#pragma once
#include "PluginProcessor.h"
#include "PluginLookAndFeel.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <vector>

namespace tr {

class CompGraph; // definert i PluginEditor.cpp — grafisk overføringskurve for kompressoren

//==============================================================================
// TapeDeckVstEditor — samme "Soviet wave"-look som tape-decket i Transformator-DAW-en:
// 4 deck-paneler med spolehjul, båndløype, LED-måler, LCD-pitchboks og symbolknapper
// (REC/VISK/LIVE/REV), Neve-rad per deck, rute-matrisen ALLTID synlig som patch-bay
// med messing-jacks, mikser nederst (volum + pan per deck), master gain + kompressor
// med makeup. MIDI-pitch og limiter ligger i koden men ikke i GUI (pr. nå).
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

    // innholdet ligger i `content` med fast design-størrelse (designW x designH);
    // editoren er resizable og skalerer content med en transform (zoom, aspect-låst)
    void paintContent (juce::Graphics&, juce::Rectangle<int> area);
    void layoutContent (juce::Rectangle<int> area);

    juce::Slider& addRotary (juce::Component& parent, const juce::String& id,
                             const juce::String& label);
    juce::Button& addToggle (juce::Component& parent, const juce::String& id,
                             const juce::String& text, juce::Colour onCol);
    juce::Slider& addFader (juce::Component& parent, const juce::String& id);
    juce::Button& addSymbol (juce::Component& parent, int sym, const juce::String& text,
                             const juce::String& paramId, const juce::String& tooltip);

    void registerDrag (juce::Slider& s, const juce::String& id); // verdi-boble mens man drar

    TapeDeckVstAudioProcessor& proc;

    static constexpr int designW = 1040;
    int designH = 728;

private:
    // presets
    juce::File presetDir() const;
    void refreshPresetList();
    void loadPresetId (int id);
    void savePreset();
    void deletePreset();
    juce::ComboBox presetBox;
    juce::TextButton presetSaveB { "SAVE" }, presetDelB { "DEL" };
    juce::Label presetL { {}, "PRESET" };
    juce::ValueTree defaultState;
    std::vector<juce::File> presetFiles;

    // verdi-boble mens man drar en slider
    void updateBubble();
    juce::Label dragBubble { {}, "" };
    std::vector<std::pair<juce::Slider*, juce::String>> dragSliders;
    juce::Slider* dragging = nullptr;

    std::unique_ptr<juce::Component> content; // wrapper som skaleres ved zoom
    bool constraining = false;

    class DeckStrip;
    class MatrixPanel;
    class MeterPanel;
    class MixerPanel;
    class SettingsPanel;

    std::unique_ptr<PluginLookAndFeel> laf;
    std::unique_ptr<MatrixPanel> matrix;
    std::unique_ptr<MeterPanel> meterPanel;
    std::unique_ptr<MixerPanel> mixerPanel;
    std::unique_ptr<SettingsPanel> settingsPanel;
    juce::TextButton settingsB { "SET" };
    std::unique_ptr<CompGraph> compGraph;
    std::array<std::unique_ptr<DeckStrip>, (size_t) TapeDeckVstAudioProcessor::kNumDecks> strips;

    // NB: MIDI-pitch (d{i}_midi/root/poly) og limiter (lim_*) kjører fortsatt i DSP
    // og ligger fortsatt som parametre — de er bare fjernet fra GUI (fikses senere).
    juce::Slider mgainS { juce::Slider::LinearVertical, juce::Slider::NoTextBox };  // står ved siden av OUT-målerne nederst
    juce::Label mgainL { {}, "dB" };
    juce::Label masterHead { {}, "MASTER" };
    juce::Label compHead { {}, "COMP" };
    juce::ToggleButton mcB { "COMP" };
    juce::Label infoL { {}, "" }; // kort hjelpetekst nederst i venstre kolonne

    std::vector<std::unique_ptr<juce::Component>> ownedKnobs; // Knob-komponenter (slider + etikett)
    std::vector<std::unique_ptr<juce::Button>> ownedButtons;
    std::vector<std::unique_ptr<juce::Slider>> ownedFaders;
    std::vector<std::unique_ptr<juce::SliderParameterAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<juce::ButtonParameterAttachment>> buttonAttachments;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeDeckVstEditor)
};

} // namespace tr
