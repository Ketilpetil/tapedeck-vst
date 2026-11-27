#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <cmath>
#include <vector>

namespace tr {

//==============================================================================
// MIDI-pitch-modus: båndet ANTAS å spille `root` ved speed 1 (default C1 = MIDI 24).
// En midinote gir speed slik at avstanden note->root blir pitch-skiftet:
//   speed = 2^((note - root) / 12)
// Ingen pitch-deteksjon — hvis båndet faktisk spiller root, hører man alltid
// nøyaktig den sendte noten; spiller båndet noe annet, skifter det like mye.
// Eksempel: bånd spiller D1, man sender D1 -> speed 2^(2/12), båndet ender på E1.
inline double midiNoteToSpeed (int note, int root = 24) noexcept
{
    return std::pow (2.0, (double) (note - root) / 12.0);
}

//==============================================================================
// TapeDeck — båndsløyfe ("tape loop") som i WDR-studioet:
//  - REC tar opp inn-signal til loopen og looper det ved avspilling
//  - hastighet (speed) endrer pitch (read/write går raskere/saktere)
//  - flutter: wow+flutter LFO-modulasjon av hastigheten
//  - slitt bånd: båndstøy, myk metning (tanh) og dropouts
// process() er in-place på bufferet.
//==============================================================================
class TapeDeck
{
public:
    TapeDeck() = default;

    void setSampleRate (double sr);
    void setLoopSeconds (double s);   // lengde på båndsløyfen (kutter nytt bånd)
    // Som setLoopSeconds, men bevarer eksisterende bånd (kutter ikke/visker ikke):
    // brukes når LIVE-loop følger prosjektets loop-område og lengden endres lett.
    void setLoopSecondsKeep (double s);
    double loopSeconds() const noexcept;
    double recordedSpanSeconds() const noexcept; // lengde på siste opptak — det er dette som looper

    // LIVE-loop (liveSync): båndet er nøyaktig ett prosjekt-loop langt og REC blir
    // overdub — writePos justeres til nåværende loop-fase ved REC, ellers viskes båndet.
    void setLiveSync (bool on) noexcept { liveSync_ = on; }
    bool liveSync() const noexcept { return liveSync_.load(); }
    // Fase (0..1) inne i prosjektets loop-område — settes per blokk av engine.
    // <0 = loop av. Brukes til å justere writePos ved REC i liveSync-modus.
    void setLoopPhase (double phase) noexcept { loopPhase_ = phase; }

    void setSpeed (double s) noexcept { speed_ = s; }      // 0.25..4, 1 = normal
    double speed() const noexcept { return speed_.load(); }
    void setFlutter (double f) noexcept { flutter_ = f; }  // 0..1
    void setWorn (double w) noexcept { worn_ = w; }        // 0..1
    void setSaturation (double s) noexcept { sat_ = s; }   // 0..1 — båndmetning ved REC (drive + bias)
    void setEat (double e) noexcept { eat_ = e; }          // 0..1 — "spiser båndet": brå dropouts + pitch-glitch
    void setReverse (bool on) noexcept { reverse_ = on; }  // båndet spilles BAKLENGS (reversal)
    bool reverse() const noexcept { return reverse_.load(); }
    void setRecording (bool on) noexcept;
    bool isRecording() const noexcept { return recording_.load(); }
    bool hasTape() const noexcept { return tape_.load(); }
    void clear();

    std::atomic<float> outPeakDb { -200.0f }; // peak på utgangen — for nivåmåler i GUI

    // in-place: ved opptak skrives input til loopen og monitor ut;
    // ellers spilles loopen av med nåværende speed/flutter/worn.
    void process (juce::AudioBuffer<float>& buf, int startSample, int numSamples);

    double tapePosition() const noexcept; // 0..1 — for GUI (spolehjul)

private:
    double sampleRate = 44100.0;
    juce::CriticalSection lock; // beskytter loop-bufferet
    std::vector<float> loop;
    double writePos = 0.0, readPos = 0.0;
    double spanLen = 0.0; // lengde på siste opptak i samples (0 = hele båndet) — avspilling looper dette
    double lfoT = 0.0;
    std::atomic<double> speed_ { 1.0 }, flutter_ { 0.0 }, worn_ { 0.0 }, eat_ { 0.0 }, sat_ { 0.0 };
    std::atomic<bool> reverse_ { false };
    std::atomic<bool> recording_ { false };
    std::atomic<bool> tape_ { false };
    std::atomic<bool> liveSync_ { false };
    std::atomic<double> loopPhase_ { -1.0 };
    juce::Random rnd;
    int eatLeft = 0; // gjenstående samples av en "spiser båndet"-burst

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TapeDeck)
};

} // namespace tr
