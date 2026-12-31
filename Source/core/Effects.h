#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>

namespace tr {

//==============================================================================
// Biquad (RBJ cookbook) med per-kanal tilstand.
//==============================================================================
struct BiquadState
{
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
};

class Biquad
{
public:
    void setLowShelf  (double freq, double sampleRate, double gainDb);
    void setPeak      (double freq, double sampleRate, double gainDb, double q);
    void setHighShelf (double freq, double sampleRate, double gainDb);
    void setHighPass  (double freq, double sampleRate, double q = 0.707); // v2.30: FLT (Mixbus)
    void setLowPass   (double freq, double sampleRate, double q = 0.707); // v2.30: FLT (Mixbus)
    void setBypass();
    float process (float x, BiquadState& s) const noexcept;
    // prosesser med eksterne koeffisienter (for glidende koeff-overgang uten klikk)
    static float processC (float x, BiquadState& s,
                    float b0, float b1, float b2, float a1, float a2) noexcept
    {
        const float y = b0 * x + b1 * s.x1 + b2 * s.x2 - a1 * s.y1 - a2 * s.y2;
        s.x2 = s.x1; s.x1 = x; s.y2 = s.y1; s.y1 = y;
        return y;
    }
    void getCoeffs (float& b0_, float& b1_, float& b2_, float& a1_, float& a2_) const noexcept
    { b0_ = (float) b0; b1_ = (float) b1; b2_ = (float) b2; a1_ = (float) a1; a2_ = (float) a2; }

private:
    void setCoeffs (double b0, double b1, double b2, double a0, double a1, double a2);
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; // a0 normalisert til 1
};

//==============================================================================
// Summing-glue (tanh softclip) — samme mekanisme som masterGlue, nå også per
// mixbus (v2.33). amount 0..1: drive = 1+4*amount, makeup = 1/tanh(drive) slik at
// 0 dBFS holder 0 dBFS — mengden endrer kun KARAKTER, ikke volum. Ved amount<=0
// returneres x uendret (bit-identisk med å hoppe over leddet).
// Kneet sitter på fast lavt referansenivå (1/drive), makeup tilbake etterpå.
//==============================================================================
inline float glueSample (float x, float amount) noexcept
{
    if (amount <= 0.001f)
        return x;
    const float drive = 1.0f + 4.0f * juce::jlimit (0.0f, 1.0f, amount);
    return std::tanh (x * drive) / std::tanh (drive);
}

//==============================================================================
// ThreeBandEQ — low shelf, mid peak (Q), high shelf. v2.33: frekvensene er
// sweepbare (low 60–400 Hz, mid 200 Hz–5 kHz med Q, high 2–12 kHz).
//==============================================================================
class ThreeBandEQ
{
public:
    void setSampleRate (double sr);
    void setGains (float lowDb, float midDb, float highDb); // leses av audio-tråden
    void setFreqs (float lowHz, float midHz, float midQ, float highHz); // v2.33: sweepbart
    void setPresence (float presDb, float presHz, bool punch); // v3.06: presence-bånd + Pultec-punch
    void processBuffer (juce::AudioBuffer<float>& buf);

private:
    struct Coeffs { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    double sampleRate = 44100.0;
    std::atomic<float> lowDb { 0.0f }, midDb { 0.0f }, highDb { 0.0f };
    std::atomic<float> lowHz { 120.0f }, midHz { 1000.0f }, midQ { 0.9f }, highHz { 8000.0f }; // v2.33
    std::atomic<float> presDb { 0.0f }, presHz { 4000.0f }; // v3.06
    std::atomic<bool>  punch { false };                      // v3.06: Pultec-stil kutt+boost samme frekvens
    float lastLow = 9999.0f, lastMid = 9999.0f, lastHigh = 9999.0f;
    float lastLowHz = -1.0f, lastMidHz = -1.0f, lastMidQ = -1.0f, lastHighHz = -1.0f; // v2.33
    float lastPresDb = 9999.0f, lastPresHz = -1.0f; bool lastPunch = false; // v3.06
    BiquadState st[2][4];
    // koeffisienter glides per sample fra prev til targ ved endring (anti-zipper)
    Coeffs prev[2][4], targ[2][4];
    bool haveTarg = false;
};

//==============================================================================
// Compressor — peak-envelope, threshold/ratio, attack/release, myk gain.
//==============================================================================
class Compressor
{
public:
    void setSampleRate (double sr);
    void setParams (float thresholdDb, float ratio, bool on);
    void setKnee (float kneeDb); // 0 = hard knee, >0 = myk kne (dB)
    void setAttackRelease (float attackMs, float releaseMs); // v2.33: justerbart (0.1..500 ms)
    void setAutoMakeup (bool on); // v2.33: auto-makeup holder RMS rundt terskelen
    void setMachine (int m); // v3.06: 0=FET, 1=opto, 2=vari-mu, 3=VCA — faste kurver/tidskonstanter
    void setSidechainHp (float hz); // v3.06: HP-filter på sidekjeden (0 = av, detektor leser hele båndet)
    void processBuffer (juce::AudioBuffer<float>& buf);
    float currentGainDb() const noexcept { return gainDbSm; } // GR-meter (GUI)

private:
    double sampleRate = 44100.0;
    std::atomic<float> thr { -24.0f }, ratio { 4.0f }, knee { 0.0f };
    std::atomic<float> attMs { 10.0f }, relMs { 150.0f }; // v2.33
    std::atomic<int>  machine { 3 }; // v3.06 — default VCA (ren) = legacy-oppførsel
    std::atomic<float> scHpHz { 0.0f }; // v3.06: sidekjede HP
    Biquad scB; BiquadState scSt[2]; float lastScHp = -1.0f; // v3.06
    std::atomic<bool> enabled { false };
    std::atomic<bool> autoMakeup { false }; // v2.33
    float env = 0.0f, gainDbSm = 0.0f;
    float envSlow = 0.0f; // v3.06: ekstra treg release for opto/vari-mu (programavhengig)
    double attackCoef = 0.0, releaseCoef = 0.0;
    float lastAttMs = -1.0f, lastRelMs = -1.0f; // v2.33: coef-cache
};

//==============================================================================
// TiltEQ — to-bånds tilt (v2.33, på mixbusser): lav bånd +t ved 250 Hz,
// diskant −t ved 4 kHz. Én knott, ±6 dB. Koeffisienter glides (anti-zipper).
//==============================================================================
class TiltEQ
{
public:
    void setSampleRate (double sr);
    void setTiltDb (float t); // -6..+6
    void processBuffer (juce::AudioBuffer<float>& buf);

private:
    struct Coeffs { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    double sampleRate = 44100.0;
    std::atomic<float> tiltDb { 0.0f };
    float lastTilt = 9999.0f;
    BiquadState st[2][2];
    Coeffs prev[2][2], targ[2][2];
    bool haveTarg = false;
};

//==============================================================================
// ProgCompressor — programkompressor for mixbusser (v2.33): RMS-detektor,
// alltid myk kne (12 dB), attack/release/terskel/ratio. GR via currentGainDb().
//==============================================================================
class ProgCompressor
{
public:
    void setSampleRate (double sr);
    void setParams (float thresholdDb, float ratio, float attackMs, float releaseMs, bool on);
    void processBuffer (juce::AudioBuffer<float>& buf);
    float currentGainDb() const noexcept { return gainDbSm; }

private:
    double sampleRate = 44100.0;
    std::atomic<float> thr { -18.0f }, ratio { 3.0f }, attMs { 10.0f }, relMs { 200.0f };
    std::atomic<bool> enabled { false };
    float rmsEnv = 0.0f, gainDbSm = 0.0f;
    double attackCoef = 0.0, releaseCoef = 0.0, rmsCoef = 0.0;
    float lastAttMs = -1.0f, lastRelMs = -1.0f;
};

//==============================================================================
// Reverb — Schroeder: 4 kamfiltre + 2 allpass per kanal (stereo).
// process() erstatter bufferet med wet-signal (send-return).
//==============================================================================
class Reverb
{
public:
    void setSampleRate (double sr);
    void setSize (double s);    // 0..1
    void setDamping (double d); // 0..1
    void setType (int t);       // 0 = plate, 1 = spring (fjær)
    void setPreDelayMs (double ms);
    void setModulation (double rateHz, double depth); // LFO i comb-tanken (chorus-aktig rom)
    void process (juce::AudioBuffer<float>& buf);
    void reset();

private:
    struct Comb { std::vector<float> line; int idx = 0; float lp = 0.0f; };
    struct Allpass { std::vector<float> line; int idx = 0; };
    double sampleRate = 44100.0;
    std::atomic<float> size { 0.7f }, damping { 0.4f };
    std::atomic<int>   type { 0 };            // 0 plate, 1 spring
    std::atomic<float> preDelayMs { 0.0f };
    std::atomic<float> modRate { 0.0f }, modDepth { 0.0f }; // Hz, andel av 1
    double modPh = 0.0;
    std::vector<float> pdL, pdR;              // predelay-linjer
    int pdIdx = 0;
    Comb combL[4], combR[4];
    Allpass apL[2], apR[2];
    void alloc();
};

//==============================================================================
// Delay — stereo ping-pong med feedback. process() erstatter bufferet med wet.
//==============================================================================
class Delay
{
public:
    void setSampleRate (double sr);
    void setTimeSec (double t);
    void setFeedback (double fb); // 0..0.95
    void setWet (double w);       // 0..1
    void setFilterHz (double hz); // båndbegrensning i feedback-loop (tape echo)
    void setWow (double w);       // 0..1, sakte tidsvariasjon (wow på båndet)
    void process (juce::AudioBuffer<float>& buf);
    void reset();

private:
    double sampleRate = 44100.0;
    std::atomic<float> timeSec { 0.35f }, feedback { 0.35f }, wet { 1.0f };
    std::atomic<float> filterHz { 3500.0f }, wow { 0.0f };
    std::vector<float> lineL, lineR;
    int idx = 0;
    BiquadState lpStL {}, lpStR {}; // state for one-pole båndfilter i feedback
    double wowT = 0.0;
    void alloc();
};

} // namespace tr
