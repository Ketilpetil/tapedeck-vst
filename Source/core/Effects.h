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
// ThreeBandEQ — low shelf (120 Hz), mid peak (1 kHz, Q 0.9), high shelf (8 kHz).
//==============================================================================
class ThreeBandEQ
{
public:
    void setSampleRate (double sr);
    void setGains (float lowDb, float midDb, float highDb); // leses av audio-tråden
    void processBuffer (juce::AudioBuffer<float>& buf);

private:
    void updateCoeffs();
    struct Coeffs { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    double sampleRate = 44100.0;
    std::atomic<float> lowDb { 0.0f }, midDb { 0.0f }, highDb { 0.0f };
    float lastLow = 9999.0f, lastMid = 9999.0f, lastHigh = 9999.0f;
    Biquad low[2], mid[2], high[2];
    BiquadState st[2][3];
    // koeffisienter glides per sample fra prev til targ ved gain-endring (anti-zipper)
    Coeffs prev[2][3], targ[2][3];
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
    void processBuffer (juce::AudioBuffer<float>& buf);
    float currentGainDb() const noexcept { return gainDbSm; }

private:
    double sampleRate = 44100.0;
    std::atomic<float> thr { -24.0f }, ratio { 4.0f }, knee { 0.0f };
    std::atomic<bool> enabled { false };
    float env = 0.0f, gainDbSm = 0.0f;
    double attackCoef = 0.0, releaseCoef = 0.0;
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
