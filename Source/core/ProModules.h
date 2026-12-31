#pragma once
//==============================================================================
// ProModules — pro-lyd-moduler med eksplisitte ikke-lineære elementer og
// referansemodeller (årstall i kommentar og GUI):
//
//   Comp1176    — UREI 1176LN "Universal Audio" (1967), FET-kompressor.
//                 Rask attack (20–800 µs), release 50 ms–1,1 s, faste
//                 ratioer 4/8/12/20:1 + "all-buttons"-modus, programavhengig
//                 release, input/output-transformatorforvrengning, sidechain HPF.
//   CompModern  — moderne algoritmisk studio-kompressor i retning
//                 FabFilter Pro-C 2 / DMG Compassion: peak/RMS/2-trinns
//                 deteksjon, lookahead, kontinuerlig ratio/knee, program-
//                 avhengig release, sidechain HP/LP/bell + ekstern SC, M/S.
//   Neve1073    — Neve 1073/1081 kanalstripe (1970/71) med 33609/2254-
//                 dynamikk: klasse-A mic-pre med stegvis gain, Marinair-
//                 utgangstransformator, HPF, 3-bånds EQ, Silk, VU.
//   DigitalDelay— Lexicon PCM42 (1978) / TC Electronic 2290 (1985):
//                 fri tid med glidende modulasjon, MPG (pitch-glide), hold,
//                 feedback-filter, reverse, ducking.
//   TapeEcho    — Roland RE-201 Space Echo (1974) / Watkins Copicat MkII
//                 (1959) / Binson Echorec (1959): flere hoder, wow&flutter,
//                 båndmetning, "swelling delay", fart→pitch.
//   ReverbFDN   — én FDN-kjerne (8 linjer, Householder-matrise) med
//                 algoritmevalg: PLATE (EMT 140, 1957), HALL (Lexicon 224,
//                 1978, sinusmodulerte linjer), ECM (plate‖hall parallell
//                 med send-EQ og valgfri trykk på hall-retur — Rainbow Studio).
//
// Felles: ProcBase med A/B (ekte bypass — prosessoren kjøres ikke),
// GR-historie for visualisering, og parameterkart som lagres i prosjektet.
//==============================================================================
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace tr {

//==============================================================================
// Felles ikke-lineære elementer — hver modul har minst ett identifiserbart
// slikt element modellert eksplisitt (ikke bare waveshaper på hele signalet).
//==============================================================================

// Utgangsinngangstransformator (Marinair/Carnhill-typisk): asymmetrisk
// metning med odde harmoniske + myk DC-blokk. drive 0..1.
struct XfmrSat
{
    float z = 0.0f; // DC-block state
    // y = tanh-aktig asymmetrisk: positiv halvbølge klippes hardere
    static float sat (float x, float drive)
    {
        const float g = 1.0f + drive * 6.0f;
        const float y = x * g;
        // asymmetri: negativ side mykere
        const float s = y >= 0.0f ? std::tanh (y) : 1.4f * std::tanh (y * 0.7f);
        return s / g; // småsignal-gain = 1
    }
    float process (float x, float drive)
    {
        const float s = sat (x, drive);
        z += 0.001f * (s - z); // DC-block
        return s - z * 0.5f;
    }
    void reset() { z = 0.0f; }
};

// FET-celle (1176): FET som variabel motstand styrt av kontrollspenning.
// Eksplisitt ikke-linearitet: motstand R = R0 / (1 + k*Vc^2), gain = R/(R+Rfixed).
struct FetCell
{
    // vc 0..1 (mengde gain reduction), returderer lineær gain 0..1
    static float gainFor (float vc)
    {
        const float k = 40.0f;
        const float r = 1.0f / (1.0f + k * vc * vc);
        return r / (r + 0.05f); // spenningsdeler mot fast motstand
    }
};

// Optisk celle (LA-2A / 33609): lys → LDR-motstand, med treghet (attack/release).
struct OpticalCell
{
    float light = 0.0f;
    float attackC = 0.0f, releaseC = 0.0f;
    void setTimes (double sr, float attMs, float relMs)
    {
        attackC = 1.0f - std::exp (-1.0f / (float) (attMs * 0.001 * sr));
        releaseC = 1.0f - std::exp (-1.0f / (float) (relMs * 0.001 * sr));
    }
    // nivå (lineær) inn → gain ut; programavhengig release ligger i eier-klassen
    float gainFor (float level, float amount)
    {
        const float target = 1.0f / (1.0f + amount * 3.0f * level * level);
        if (target < light) light += (target - light) * attackC;
        else light += (target - light) * releaseC;
        return light;
    }
    void reset() { light = 0.0f; }
};

// Båndmetning (tape): myk kompresjon + 3. harmonisk + HF-tap proporsjonalt
// med nivå. Enkel hysterese-lite via tilstand.
struct TapeSat
{
    float hp = 0.0f; // HF-loss state
    static float sat (float x, float drive)
    {
        const float g = 1.0f + drive * 5.0f;
        const float y = x * g;
        return (std::tanh (y) + 0.25f * y * y * y * std::exp (-std::fabs (y))) / g; // småsignal-gain = 1
    }
    float process (float x, float drive)
    {
        const float s = sat (x, drive);
        // HF dempes mer ved høy drive (tape "spiser" toppen)
        hp += 0.02f * (s - hp);
        return s - hp * 0.3f * drive;
    }
    void reset() { hp = 0.0f; }
};

//==============================================================================
// ProcBase — felles base: sampleRate, A/B-bypass, GR-historie (ringbuffer for
// GUI), parameterglatting. Prosessorer kjøres IKKE i det hele tatt når
// bypassed (ekte bypass, ikke bare wet=0).
//==============================================================================
class ProcBase
{
public:
    virtual ~ProcBase() = default;
    virtual void prepare (double sr, int maxBlock) = 0;
    virtual void reset() = 0;
    // in-place på buf[start..start+n); returnerer wet-signal i scratch hvis effekt er wet-only
    virtual void process (juce::AudioBuffer<float>& buf, int start, int n) = 0;

    void setBypass (bool b) { bypassed.store (b); }
    bool isBypassed() const { return bypassed.load(); }

    // v2.95: ekstern sidechain key — når satt brukes denne bufferen i detektoren i stedet for buf
    const juce::AudioBuffer<float>* extKey = nullptr;
    float detSample (const juce::AudioBuffer<float>& buf, int c, int absIdx) const
    {
        if (extKey != nullptr && absIdx >= 0 && absIdx < extKey->getNumSamples())
        {
            const int kc = juce::jmin (c, extKey->getNumChannels() - 1);
            return kc >= 0 ? extKey->getSample (kc, absIdx) : 0.0f;
        }
        return buf.getSample (juce::jmin (c, buf.getNumChannels() - 1), absIdx);
    }

    // GR-historie (dB, positiv = reduksjon) for visualisering — skriv én verdi per blokk
    void pushGR (float grDb)
    {
        grHist[(size_t) grIdx] = grDb;
        grIdx = (grIdx + 1) % grHist.size();
    }
    const std::array<float, 512>& grHistory() const { return grHist; }
    int grIndex() const { return grIdx; }
    float currentGR() const { return grDb.load(); }

    // overføringsfunksjon for GUI: inDb -> utDb gitt nåværende terskel/ratio/knee
    virtual float transfer (float inDb) const { (void) inDb; return 0.0f; }

protected:
    double sampleRate = 44100.0;
    std::atomic<bool> bypassed { false };
    std::atomic<float> grDb { 0.0f };
    std::array<float, 512> grHist {};
    int grIdx = 0;

    // enkel param-glatting (per blokk er nok for kontroller)
    static float smooth (float& state, float target, float coef)
    {
        state += (target - state) * coef;
        return state;
    }
};

//==============================================================================
// Comp1176 — UREI 1176LN (1967). FET-basert.
// Param-rekkefølge (tilsvarer FxRack ParamDefs):
//  0 input dB (-20..20), 1 ratio (0..4: 4/8/12/20/ALL), 2 attack (0..1 → 800..20 µs),
//  3 release (0..1 → 50 ms..1,1 s), 4 output dB (-20..20), 5 sidechain (0..2: av/80/150 Hz),
//  6 mix (0..1), 7 A/B (0 = effekt, 1 = bypass)
//==============================================================================
class Comp1176 : public ProcBase
{
public:
    void prepare (double sr, int maxBlock) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buf, int start, int n) override;
    void setParams (const double* p); // p[0..7]
    float transfer (float inDb) const override;

private:
    float env = 0.0f;          // peak-detektor
    float gainSm = 1.0f;       // jevnet gain (programavhengig release ligger her)
    float scZ = 0.0f;          // sidechain HPF state
    XfmrSat inXfmr, outXfmr;
    double p_[8] {};
    static float ratioFor (int r, bool& allButtons)
    {
        allButtons = (r >= 4);
        switch (juce::jlimit (0, 3, r)) { case 0: return 4.0f; case 1: return 8.0f; case 2: return 12.0f; default: return 20.0f; }
    }
};

//==============================================================================
// CompModern — algoritmisk studio-kompressor (Pro-C 2 / Compassion-stil).
// Param-rekkefølge:
//  0 thr dB, 1 ratio 1..20, 2 knee dB 0..24, 3 attack ms, 4 lookahead ms (0..10),
//  5 release ms, 6 release-program 0..1, 7 detektor (0 peak / 1 RMS / 2 2-trinns),
//  8 sidechain (0 av / 1 HP / 2 LP / 3 bell), 9 sc freq Hz, 10 M/S (0 av / 1 mid / 2 side),
//  11 ext SC (0 intern / 1 annen kanal), 12 mix 0..1, 13 A/B
// Detektor kjører på 2x overdimensjonert signal (enkel polyfase-lite) for
// glatte gain-steg uten zipper-støy.
//==============================================================================
class CompModern : public ProcBase
{
public:
    void prepare (double sr, int maxBlock) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buf, int start, int n) override;
    void setParams (const double* p); // p[0..13]
    float transfer (float inDb) const override;

private:
    // 2x overampling for detektor: lineær interp opp, enkel LP, detekter, ned igjen
    std::vector<float> osBuf;
    float envPeak = 0.0f, envRms = 0.0f, gainSm = 1.0f;
    float lookL[1024] {}; float lookR[1024] {}; int lookIdx = 0; // lookahead delay per kanal
    float scLp = 0.0f, scHpZ = 0.0f, scBell = 0.0f;
    double p_[14] {};
    float kneeGain (float over, float ratio, float kneeDb) const; // eksplisitt kne-funksjon
};

//==============================================================================
// Neve1073 — Neve 1073 (1970) / 1081 (1971) kanalstripe med 33609/2254-dynamikk.
// Param-rekkefølge:
//  0 micGain (0..16 → 0..80 dB i 5 dB-steg), 1 HPF (0 av / 1:50 / 2:80 / 3:100 / 4:300 Hz),
//  2 lowFreq (0..3: 35/60/100/220), 3 lowGain dB, 4 midFreq (0..5: 360/700/1k6/3k2/4k8/7k2),
//  5 midGain dB, 6 highMode (0 = 1073: 5/10/12/16k, 1 = 1081: 4k5/7/10/12/15k),
//  7 highFreq (0..4), 8 highGain dB, 9 Silk 0..1, 10 drive 0..1 (utgangstransformator),
//  11 outGain dB, 12 dynOn 0..1 (33609 optisk), 13 dynThr dB, 14 dynRatio 1,5..3,
//  15 stereoLink 0..1
//==============================================================================
class Neve1073 : public ProcBase
{
public:
    void prepare (double sr, int maxBlock) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buf, int start, int n) override;
    void setParams (const double* p); // p[0..15]
    float vuLevel() const { return vu.load(); } // for VU-instrument i GUI

private:
    XfmrSat inXfmr, outXfmr;
    OpticalCell opto;
    // EQ-state (RBJ biquads, oppdateres når frekvensparametre endres)
    struct Biquad { double b0=1,b1=0,b2=0,a1=0,a2=0, z1=0,z2=0, z3=0,z4=0; };
    Biquad lowL, lowR, midL, midR, hiL, hiR;
    float hpfZ[2][2] = { { 0, 0 }, { 0, 0 } }; // to one-poles per kanal = 12 dB/okt
    std::atomic<float> vu { 0.0f };
    double lastF[8] = { -1,-1,-1,-1,-1,-1,-1,-1 };
    double p_[16] {};
    void updateEq (double sr);
    static void setShelf (Biquad& bq, double sr, double f, double gainDb, bool low);
    static void setBell (Biquad& bq, double sr, double f, double gainDb, double q);
};

//==============================================================================
// DigitalDelay — Lexicon PCM42 (1978) / TC 2290 (1985).
// Param-rekkefølge:
//  0 time ms (20..2000), 1 feedback 0..0.95, 2 modRate Hz 0..5, 3 modDepth 0..1,
//  4 MPG 0..1 (fart på tidsendring gir pitch-glide), 5 hold 0..1 (uendelig sustain),
//  6 reverse 0..1, 7 ducking 0..1, 8 fbFilter Hz (LP i feedback) 200..18000, 9 mix
// Glidende tidsendring: lesepeker med lineær interpolasjon — aldri samplevise hopp.
//==============================================================================
class DigitalDelay : public ProcBase
{
public:
    void prepare (double sr, int maxBlock) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buf, int start, int n) override; // wet skrives til buf
    void setParams (const double* p); // p[0..9]
    double currentTimeMs() const { return timeMsSm.load(); }

private:
    std::vector<float> lineL, lineR;
    int wIdx = 0;
    float readPos = 0.0f;      // flytende leseposisjon (samples bak skrivepeker)
    float timeSm = 300.0f;     // glattet tid (lydtråd)
    float modPh = 0.0f, fbLpL = 0.0f, fbLpR = 0.0f;
    std::atomic<float> timeMsSm { 300.0f }; // for GUI
    double p_[10] {};
};

//==============================================================================
// TapeEcho — Roland RE-201 (1974) / Watkins Copicat MkII (1959) / Binson Echorec.
// Param-rekkefølge:
//  0 model (0 Copicat / 1 RE-201 / 2 Echorec), 1 time ms (50..900), 2 feedback 0..0.95,
//  3 intensity 0..1 (RE-201 trinn 1-8), 4 wow 0..1, 5 flutter 0..1, 6 tapeSat 0..1,
//  7 swell 0..1, 8 speed 0.5..1.5 (fart → tid OG pitch), 9 mix
//==============================================================================
class TapeEcho : public ProcBase
{
public:
    void prepare (double sr, int maxBlock) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buf, int start, int n) override;
    void setParams (const double* p); // p[0..9]

private:
    std::vector<float> lineL, lineR;
    int wIdx = 0;
    float readPos = 0.0f, wowPh = 0.0f, flutPh = 0.0f;
    float fbL = 0.0f, fbR = 0.0f;
    TapeSat tape;
    double p_[10] {};
    int headOffsets (int model, int head, int baseSamples, double sr) const; // flere avspillingshoder
};

//==============================================================================
// ReverbFDN — én FDN-kjerne, algoritmevalg parametriserer kjernen.
//  algo: 0 PLATE (EMT 140, 1957), 1 HALL (Lexicon 224, 1978 — sinusmodulerte
//        linjer), 2 ECM (plate ‖ hall parallell + send-EQ + valgfri trykk på hall).
// Param-rekkefølge:
//  0 algo 0..2, 1 size 0..1, 2 decay 0..1 (T60-ish), 3 damping 0..1,
//  4 predelay ms 0..200, 5 density 0..1, 6 dispersion 0..1, 7 mod 0..1 (hall),
//  8 ecmMix 0..1 (plate/hall), 9 sendHP 0..1, 10 sendLP 0..1, 11 hallComp 0..1, 12 wet
//==============================================================================
class ReverbFDN : public ProcBase
{
public:
    void prepare (double sr, int maxBlock) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buf, int start, int n) override; // wet til buf
    void setParams (const double* p); // p[0..12]

private:
    static constexpr int N = 8; // FDN-linjer per "rom"
    struct Core
    {
        std::array<std::vector<float>, N> line;
        std::array<int, N> len {};
        int wIdx = 0;
        std::array<float, N> lp {};       // demping i loop
        std::array<float, N> apZ {};      // dispersjon (allpass i loop)
        std::array<float, N> modPh {};
        float fbC = 0.5f;       // cachet feedback-koeffisient (pow er dyr per sample)
        double fbKey = -1.0;    // scale+decay som fbC ble beregnet for
        void prepare (double sr, int maxSamples);
        void reset();
    };
    Core plate, hall; // ECM = parallell
    std::vector<float> pdL, pdR;
    int pdIdx = 0, pdLen = 0;
    float inHpL = 0.0f, inHpR = 0.0f, inLpL = 0.0f, inLpR = 0.0f;
    float hallCompEnv = 0.0f, hallCompGain = 1.0f;
    double p_[13] {};
    double sr = 44100.0;
    void runCore (Core& c, float inL, float inR, float& outL, float& outR,
                  double size, double decay, double damping, double density, double dispersion,
                  double mod, bool hallMod);
};

//==============================================================================
// ModernEQ — moderne grafisk/parametrisk EQ i retning FabFilter Pro-Q 3.
// 5 bånd, hver med type (bell / low shelf / high shelf / LP / HP / notch),
// frekvens, gain, Q og dynamisk reduksjon (per-bånd dynamisk EQ — Pro-Q-signatur).
// LP/HP kaskaderes til 24 dB/okt. M/S-modus. FFT-analyzer for GUI.
// Param-rekkefølge (28 parametre):
//  bånd i (0..4):  5i+0 type (0 bell 1 lowS 2 highS 3 LP 4 HP 5 notch),
//                  5i+1 freq Hz 20..20000, 5i+2 gain dB -24..24,
//                  5i+3 Q 0.1..18, 5i+4 dyn 0..1
//  25 ms (0 av / 1 mid / 2 side), 26 dynThr dB, 27 A/B
//==============================================================================
class ModernEQ : public ProcBase
{
public:
    static constexpr int kBands = 5;
    static constexpr int kSpecBins = 128;

    void prepare (double sr, int maxBlock) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buf, int start, int n) override;
    void setParams (const double* p); // p[0..27]

    // GUI: total frekvensrespons (lineær magnitude) ved gitt frekvens
    double responseAt (double freqHz) const;
    // GUI: spektrumanalyzer — sist beregnede magnituder i dB per log-bin
    const std::array<float, kSpecBins>& spectrum() const { return spec; }

    struct BiquadD
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1 = 0, z2 = 0, z3 = 0, z4 = 0;
        float run (float x)
        {
            const double y = b0 * x + b1 * z1 + b2 * z2 - a1 * z3 - a2 * z4;
            z2 = z1; z1 = x; z4 = z3; z3 = y;
            return (float) y;
        }
        void clear() { z1 = z2 = z3 = z4 = 0; }
        // magnitude ved frekvens f (for GUI-kurve)
        double magAt (double f, double sr) const
        {
            const double w = 2.0 * 3.14159265358979 * juce::jmin (f, sr * 0.49) / sr;
            const double cw = std::cos (w), sw = std::sin (w);
            const double cw2 = std::cos (2 * w), sw2 = std::sin (2 * w);
            const double nr = b0 + b1 * cw + b2 * cw2, ni = -(b1 * sw + b2 * sw2);
            const double dr = 1.0 + a1 * cw + a2 * cw2, di = -(a1 * sw + a2 * sw2);
            const double d2 = dr * dr + di * di;
            return std::sqrt ((nr * nr + ni * ni) / juce::jmax (1e-12, d2));
        }
    };
    struct Band
    {
        BiquadD main[2];   // 2 kaskader for LP/HP (24 dB/okt), ellers brukes main[0]
        BiquadD det;       // detektor-biquad (bell ved båndfrekvensen)
        int type = 0;
        double freq = 1000.0, gainDb = 0.0, q = 1.0, dyn = 0.0;
        float env = 0.0f, grSm = 0.0f; // dynamikk-state
        void set (double sr, int t, double f, double gDb, double qq);
        float run (float x) { float y = main[0].run (x); if (type == 3 || type == 4) y = main[1].run (y); return y; }
        void clear() { main[0].clear(); main[1].clear(); det.clear(); env = 0; grSm = 0; }
        double magAt (double f, double sr) const
        {
            double m = main[0].magAt (f, sr);
            if (type == 3 || type == 4) m *= main[1].magAt (f, sr);
            return m;
        }
    };
private:
    std::array<Band, kBands> bands[2]; // per kanal
    double p_[28] {};
    double lastKey[2][kBands] = {};    // cache så set() bare kalles ved endring
    std::array<float, kSpecBins> spec {}; // analyzer (dB)
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> fftBuf;
    float analyzeAcc = 0.0f;
    int analyzeHop = 0;

    void updateBands();
    float processChannel (float x, int ch, float dynThr);
    void analyze (const juce::AudioBuffer<float>& buf, int start, int n);
};

//==============================================================================
// RadioFX — radiostudio/Stockhausen-klassikere i én modul:
//   mode 0 = ringmodulator (bærebølge × signal, begge sidebånd)
//   mode 1 = frekvensskifter OPP (Bode/Hilbert, enkelt-sidebånd)
//   mode 2 = frekvensskifter NED
//   mode 3 = tremolo (AM på bærebølgen)
// Param-rekkefølge:
//  0 mode 0..3, 1 bærefrekvens Hz 1..8000, 2 mix 0..1, 3 dybde 0..1 (tremolo),
//  4 ustabil bærebølge 0..1 (drift), 5 A/B
//==============================================================================
class RadioFX : public ProcBase
{
public:
    void prepare (double sr, int maxBlock) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buf, int start, int n) override;
    void setParams (const double* p); // p[0..5]
    float carrierHzSm() const { return carrierSm.load(); } // for GUI

private:
    static constexpr int kH = 511; // Hilbert-FIR (oddetall) — 511 gir brukbar SSB også ved lave skift
    std::array<float, kH> taps {};
    std::array<float, kH> ringL {}, ringR {};
    int hIdxL = 0, hIdxR = 0;
    float ph = 0.0f, driftPh = 0.0f;
    std::atomic<float> carrierSm { 100.0f };
    double p_[7] {};
    float hilbert (std::array<float, kH>& ring, int& idx, float x); // skriver x i ring, returnerer H(x)
};

//==============================================================================
// Rotator — Leslie 122-aktig roterende høyttaler: horn (HP) og tromme (LP)
// roterer med hver sin fase — doppler-pitch via modulert lesepeker + AM.
// Param-rekkefølge:
//  0 hastighet 0..1 (0 = stopp, log til ~7 Hz "fast"), 1 dybde (doppler) 0..1,
//  2 AM-dybde (horn) 0..1, 3 delefrekvens Hz 200..2000,
//  4 horn-nivå 0..1, 5 tromme-nivå 0..1, 6 mix 0..1, 7 A/B
//==============================================================================
class Rotator : public ProcBase
{
public:
    void prepare (double sr, int maxBlock) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buf, int start, int n) override;
    void setParams (const double* p); // p[0..8]
    float rotHz() const { return rotSm.load(); } // for GUI

private:
    static constexpr int kMaxDel = 96; // maks doppler-forsinkelse i samples
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0, z3 = 0, z4 = 0;
        float run (float x)
        {
            const double y = b0 * x + b1 * z1 + b2 * z2 - a1 * z3 - a2 * z4;
            z2 = z1; z1 = x; z4 = z3; z3 = y;
            return (float) y;
        }
        void clear() { z1 = z2 = z3 = z4 = 0; }
    };
    struct Ch
    {
        std::array<float, kMaxDel> line {};
        Biquad hp, lp; // horn = HP, tromme = LP
    };
    std::array<Ch, 2> chs_;
    int wIdx = 0;
    float ph = 0.0f; // horn-fase
    std::atomic<float> rotSm { 0.0f };
    Biquad coef; // koeffisienter for delefilter (deles av begge kanaler)
    double lastSplit = -1.0;
    double p_[9] {};
    void setSplit (double f);
};

//==============================================================================
// Formant — vokal/formant-filter à la Voder (WDR): 3 båndpass i parallell med
// faste formantfrekvenser per vokal + input-drive. Param-rekkefølge:
//  0 vokal 0..4 (a e i o u), 1 Q 0.5..12, 2 drive 0..1, 3 mix 0..1, 4 A/B
//==============================================================================
class Formant : public ProcBase
{
public:
    void prepare (double sr, int maxBlock) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buf, int start, int n) override;
    void setParams (const double* p); // p[0..4]
    static const char* vowelName (int v);

private:
    struct Bp
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0, z3 = 0, z4 = 0;
        float run (float x)
        {
            const double y = b0 * x + b1 * z1 + b2 * z2 - a1 * z3 - a2 * z4;
            z2 = z1; z1 = x; z4 = z3; z3 = y;
            return (float) y;
        }
        void clear() { z1 = z2 = z3 = z4 = 0; }
    };
    std::array<Bp, 3> bp[2];  // vokal 1
    std::array<Bp, 3> bp2[2]; // vokal 2 (for morf)
    double p_[7] {};
    double lastKey = -1.0;
    void setBands (int vowel, double q);
    void setBands2 (int vowel, double q);
};

//==============================================================================
// Gate — radiostudio-stutter: rytmisk amplitude-gate. Tempo-synk via bpm som
// settes fra engine (FxRack::setBpm), ellers fri løpende rate.
// Param-rekkefølge:
//  0 rate Hz 0.2..24 (fri), 1 sync 0/1 (bruk bpm × divisjon),
//  2 divisjon (0=1/1 1=1/2 2=1/4 3=1/8 4=1/8T 5=1/16), 3 gate 0.05..0.95,
//  4 mykning ms 0..50, 5 A/B
//==============================================================================
class Gate : public ProcBase
{
public:
    void prepare (double sr, int maxBlock) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buf, int start, int n) override;
    void setParams (const double* p); // p[0..5]
    void setBpm (double b) { bpm = b; }
    float envNow() const { return envSm.load(); } // for GUI

private:
    std::atomic<double> bpm { 120.0 };
    std::atomic<float> envSm { 1.0f };
    float ph = 0.0f, env = 1.0f;
    double p_[8] {};
};

//==============================================================================
// Vocoder — kanal-vocoder (Melochord 1940-tallet / Stockhausen / Kraftwerk).
// Modulator = sporets signal (input). Carrier = intern osc (sinus/sag/firkant,
// MIDI-tonehøyde). 8/16/32 log-fordelte bånd. Wet-only; FxRack mikser _wet.
// Param-rekkefølge (tilsvarer FxRack ParamDefs):
//  0 bånd (0=8, 1=16, 2=32), 1 carrier-tone (MIDI 0..127), 2 carrier-bølge (0 sin 1 sag 2 firkant),
//  3 bånd-LO (0..1 -> 70..1000 Hz), 4 bånd-HI (0..1 -> 1k..10k Hz),
//  5 attack (0..1 -> 1..100 ms), 6 release (0..1 -> 20..1000 ms), 7 tilt (0..1, diskant-vekt)
//==============================================================================
class Vocoder : public ProcBase
{
public:
    void prepare (double sr, int maxBlock) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buf, int start, int n) override;
    void setParams (const double* p); // p[0..8]

private:
    static constexpr int kMaxBands = 32;
    struct Biquad // RBJ bandpass, constant 0 dB peak
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        void setBPF (double fc, double q, double sr)
        {
            const double w = juce::jlimit (0.01, 3.0, 2.0 * 3.14159265358979 * fc / sr);
            const double alpha = std::sin (w) / (2.0 * juce::jmax (0.05, q));
            const double a0 = 1.0 + alpha;
            b0 = alpha / a0; b1 = 0.0; b2 = -alpha / a0;
            a1 = -2.0 * std::cos (w) / a0; a2 = (1.0 - alpha) / a0;
        }
        inline double tick (double x)
        {
            const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            return y;
        }
        void clear() { x1 = x2 = y1 = y2 = 0; }
    };
    struct Band
    {
        Biquad ana, syn;
        double env = 0.0;
    };
    Band bands[kMaxBands][2]; // [bånd][kanal]
    double phase = 0.0;
    double p_[9] {};
    uint32_t rngState = 0x2545F491u; // LCG for u-stemt støy (unvoiced)
    double attCoef = 0.01, relCoef = 0.001;
    int numBands = 16;
    double loHz = 80.0, hiHz = 8000.0;

    void rebuildBands();
};

//==============================================================================
// Limiter — lookahead brickwall (transparent master-buss limiter).
// Param-rekkefølge (tilsvarer FxRack ParamDefs):
//  0 terskel dB (-24..0), 1 release ms (1..500), 2 lookahead ms (0..10)
//==============================================================================
class Limiter : public ProcBase
{
public:
    void prepare (double sr, int maxBlock) override;
    void reset() override;
    void process (juce::AudioBuffer<float>& buf, int start, int n) override;
    void setParams (const double* p); // p[0..3]
    float grNow() const { return grDb.load(); }

private:
    static constexpr int kMaxLa = 1024; // ~23 ms ved 44.1k
    std::array<float, kMaxLa> delayL {}, delayR {};
    int w = 0;
    double gainSm = 1.0;
    double p_[4] {};
    int laSamples = 128;
    double relCoef = 0.001;
};

} // namespace tr
