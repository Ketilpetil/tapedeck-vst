#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../core/TapeDeck.h"
#include "../core/ProModules.h"
#include "../core/Effects.h"
#include <array>
#include <vector>

namespace tr {

//==============================================================================
// TapeDeckVstAudioProcessor — VST3/AU-plugin av Transformators tape deck.
//  - 4 decks, hver er samme tr::TapeDeck-klasse som i DAW-en (identisk DSP).
//  - Intern rute-matrise (alltid synlig i editor): rad 0 = plugin-inngang,
//    rad 1..4 = deck-utganger (post-Neve); kol 0..3 = deck-REC, kol 4 = utgang.
//    Deck-til-deck går via forrige blokk (samme løsning som MixerEngine — trygt
//    mot rundgang). Hver celle er en gain 0..1 (automaterbar).
//  - Alle parametre er VST3-parametre (automaterbare fra host), inkl. REC,
//    REV, LIVE, modus og varispeed-hastighet (speed) — pitch følger hastighet
//    på samme måte som i DAW-en.
//  - MIDI-pitch-modus per deck: speed = midiNoteToSpeed(note, root) — båndet
//    antas å spille root (default C1 = MIDI 24). Ingen pitch-deteksjon.
//    Monofon (siste tone latches); med POLY på fordeles inntil 4 holdte noter
//    på de 4 decks. I MIDI-modus overstyrer noten speed-knappen.
//  - Neve 1073/1081-kanalstripe per deck (ProModules) + limiter på master.
//  - Mikser per deck på master-bussen: volum (d{i}_vol) + constant-power pan
//    (d{i}_pan). Plugin støtter mono OG stereo bus; pan brukes kun ved stereo
//    utgang — i mono er L==R og pan ville svekket hard-panorert signal.
//  - Master-kompressor med manuell makeup gain (mc_gain) før limiter.
//==============================================================================
class TapeDeckVstAudioProcessor : public juce::AudioProcessor
{
public:
    static constexpr int kNumDecks = 4;
    static constexpr int kMatrixRows = kNumDecks + 1; // 0 = IN, 1..4 = deck 0..3
    static constexpr int kMatrixCols = kNumDecks + 1; // 0..3 = REC deck 0..3, 4 = OUT

    TapeDeckVstAudioProcessor();
    ~TapeDeckVstAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "TapeDeck"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- parameter-id-er og -hjelpere ---
    static juce::String deckPrefix (int deck) { return "d" + juce::String (deck) + "_"; }
    static juce::String mxId (int row, int col) { return "mx_" + juce::String (row) + "_" + juce::String (col); }
    static juce::String rowName (int row);
    static juce::String colName (int col);
    float param (const juce::String& id) const noexcept;
    bool paramBool (const juce::String& id) const noexcept { return param (id) > 0.5f; }
    // dB-taper for fader-parametre (0..1 posisjon -> gain): 0 = -inf, 1.0 = 0 dB (unity)
    static float faderGainDb (float pos) noexcept
    {
        return pos <= 0.0001f ? 0.0f
                               : juce::Decibels::decibelsToGain (-60.0f + 60.0f * juce::jlimit (0.0f, 1.0f, pos));
    }

    void eraseDeck (int deck); // VISK-knapp
    // BOUNCE: skriv loop-regionen [start, stopp) av decket til en WAV-fil (mono, 16-bit).
    // Returnerer false hvis decket ikke har tape. Kjøres fra GUI-tråden.
    bool bounceDeck (int deck, const juce::File& file);

    // NB latency: ekstern latency er 0 (default — IN -> deck -> OUT går samme blokk).
    // Deck-til-deck-ruting går internt via prevDeckCh med én blokk forsinkelse,
    // bevisst for feedback-sikkerhet; det påvirker ikke ekstern timing.

    std::unique_ptr<juce::AudioProcessorValueTreeState> apvts;
    juce::ValueTree factoryState; // tatt rett etter parameter-oppsett = "Init"-preset

    std::array<TapeDeck, (size_t) kNumDecks> decks;
    std::array<Neve1073, (size_t) kNumDecks> neve;
    Limiter limiter;
    Compressor mcomp; // master-kompressor (før limiter)

    // målere for GUI (dBFS / gain-reduksjon)
    std::array<std::atomic<float>, (size_t) kNumDecks> deckPeakDbL { -200.0f, -200.0f, -200.0f, -200.0f };
    std::array<std::atomic<float>, (size_t) kNumDecks> deckPeakDbR { -200.0f, -200.0f, -200.0f, -200.0f }; // post-Neve+OUT, per kanal — deck-LED
    // post-mikser (matrise-OUT x VOL x fase x PAN), per kanal — mikser-meteret viser dette
    std::array<std::atomic<float>, (size_t) kNumDecks> mixerPeakDbL { -200.0f, -200.0f, -200.0f, -200.0f };
    std::array<std::atomic<float>, (size_t) kNumDecks> mixerPeakDbR { -200.0f, -200.0f, -200.0f, -200.0f };
    std::atomic<float> masterPeakDb { -200.0f };
    std::atomic<float> masterPeakDbL { -200.0f }; // per kanal (etter limiter)
    std::atomic<float> masterPeakDbR { -200.0f };
    std::atomic<bool> masterClip { false };        // latches ved >= 0 dBFS; GUI leser+clearer
    std::atomic<float> compGrDb { 0.0f };
    std::atomic<float> limGrDb { 0.0f };
    std::atomic<float> lufsOut { -200.0f }; // K-veid LUFS (BS.1770) på master-ut, 400 ms vindu

    // K-veinings-state (audio-tråd) — to biquads per kanal, koeffisienter fra analog prototype ved fs
    struct KBiquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
                     double process (double x) noexcept
                     {
                         const double y = b0 * x + z1;
                         z1 = b1 * x - a1 * y + z2;
                         z2 = b2 * x - a2 * y;
                         return y;
                     } };
    KBiquad kSt1[2], kSt2[2]; // [ch] — stage 1 (high shelf) + stage 2 (RLB highpass)
    double lufsAcc = 0.0, lufsWin = 0.0; // sum av K-veide kvadrater + vindusstørrelse (samples)
    double procSampleRate = 48000.0;
    // master-karakter-state (audio-tråd): TONE lavpass + HUM oscillator
    double toneLp1_[2] { 0.0, 0.0 }, toneLp2_[2] { 0.0, 0.0 };
    double humPh_ = 0.0;
    void designKWeight (double fs);    // beregner biquad-koeffisienter (kalles fra prepareToPlay)
    void updateLufs (const juce::AudioBuffer<float>& buf, int n); // kalles etter limiter

    // MIDI-tilstand
    std::vector<int> heldNotes; // sortert stigende
    int lastNote = -1;          // siste note-on (latch)
    std::array<int, (size_t) kNumDecks> deckLastNote { -1, -1, -1, -1 };

    // scratch (audio-tråd)
    juce::AudioBuffer<float> inBuf;
    std::array<juce::AudioBuffer<float>, (size_t) kNumDecks> deckIn, deckCh, prevDeckCh;
    juce::AudioBuffer<float> masterBuf;
    juce::AudioBuffer<float> dryBuf; // tørr kopi av master før kompressor (wet/dry, mc_wet)

    // goniometer: dekimert ringbuffer av L/R — audio-tråd skriver, GUI leser via copyScope
    juce::CriticalSection scopeLock;
    std::array<float, 512> scopeL {}, scopeR {};
    int scopeW = 0;
    bool copyScope (float* dstL, float* dstR, int& w); // true hvis buffer ble kopiert

    // cache for endringsdeteksjon (REC / båndlengde kaller ikke settere hver blokk)
    std::array<bool, (size_t) kNumDecks> recCache { false, false, false, false };
    std::array<double, (size_t) kNumDecks> loopCache { 8.0, 8.0, 8.0, 8.0 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();
    void applyDeckParams (int i, double hostLoopSec, double hostLoopPhase);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeDeckVstAudioProcessor)
};

} // namespace tr
