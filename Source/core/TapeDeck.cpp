#include "TapeDeck.h"
#include <cmath>

using juce::jmax;
using juce::jmin;
using juce::jlimit;

namespace tr {

void TapeDeck::setSampleRate (double sr)
{
    const juce::ScopedLock sl (lock);
    sampleRate = sr;
}

void TapeDeck::setLoopSeconds (double s)
{
    const juce::ScopedLock sl (lock);
    loop.assign ((size_t) jmax (1, (int) (s * sampleRate)), 0.0f);
    writePos = readPos = 0.0;
    spanLen = 0.0;
    tape_ = false;
}

void TapeDeck::setLoopSecondsKeep (double s)
{
    const juce::ScopedLock sl (lock);
    const int newLen = jmax (1, (int) (s * sampleRate));
    if ((int) loop.size() == newLen)
        return;
    // behold båndet: kopier overlapp, skaler posisjoner — tape_ og spanLen lever videre
    std::vector<float> nl ((size_t) newLen, 0.0f);
    const int n = jmin (newLen, (int) loop.size());
    if (n > 0)
        std::copy_n (loop.begin(), (size_t) n, nl.begin());
    const double scale = loop.empty() ? 1.0 : (double) newLen / (double) loop.size();
    loop = std::move (nl);
    writePos *= scale;
    readPos *= scale;
    if (writePos >= newLen) writePos -= newLen;
    if (readPos >= newLen) readPos -= newLen;
    if (spanLen > 0.0)
    {
        spanLen *= scale;
        if (spanLen > newLen) spanLen = (double) newLen;
    }
}

double TapeDeck::loopSeconds() const noexcept
{
    const juce::ScopedLock sl (lock);
    return sampleRate > 0.0 ? (double) loop.size() / sampleRate : 0.0;
}

double TapeDeck::recordedSpanSeconds() const noexcept
{
    const juce::ScopedLock sl (lock);
    const double span = spanLen > 0.0 ? spanLen : (double) loop.size();
    return sampleRate > 0.0 ? span / sampleRate : 0.0;
}

void TapeDeck::setRecording (bool on) noexcept
{
    const juce::ScopedLock sl (lock);
    recording_ = on;
    if (on)
    {
        if (liveSync_.load() && ! loop.empty())
        {
            // LIVE-loop: overdub — ikke visk båndet; juster writePos til nåværende
            // loop-fase slik at opptaket følger prosjektets loop-syklus sømløst.
            const double phase = loopPhase_.load();
            const double len = (double) loop.size();
            if (phase >= 0.0)
            {
                writePos = phase * len;
                readPos = writePos;
            }
            spanLen = len; // hele båndet looper når REC går av
        }
        else
        {
            tape_ = false;   // nytt opptak — båndet "viskes" etter hvert som det skrives
            writePos = 0.0;
            readPos = 0.0;
            spanLen = 0.0;
        }
    }
    else
    {
        if (liveSync_.load() && ! loop.empty())
        {
            spanLen = (double) loop.size(); // fortsett å loope hele båndet
        }
        else
        {
            readPos = 0.0;   // avspilling starter fra begynnelsen av båndet
            // loop kun det som faktisk ble tatt opp (ikke hele båndet med stillhet rundt)
            spanLen = jmin (writePos, (double) loop.size());
        }
    }
}

void TapeDeck::clear()
{
    const juce::ScopedLock sl (lock);
    std::fill (loop.begin(), loop.end(), 0.0f);
    tape_ = false;
    writePos = readPos = 0.0;
    spanLen = 0.0;
}

double TapeDeck::tapePosition() const noexcept
{
    const juce::ScopedLock sl (lock);
    return loop.empty() ? 0.0 : readPos / (double) loop.size();
}

void TapeDeck::process (juce::AudioBuffer<float>& buf, int startSample, int numSamples)
{
    const juce::ScopedLock sl (lock);
    const int len = (int) loop.size();
    if (len == 0)
        return;

    const double sp = jlimit (0.25, 4.0, speed_.load());
    const double fl = jlimit (0.0, 1.0, flutter_.load());
    const double worn = jlimit (0.0, 1.0, worn_.load());
    const double eat = jlimit (0.0, 1.0, eat_.load());
    const double sat = jlimit (0.0, 1.0, sat_.load());
    const bool rec = recording_.load();
    float peak = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const int idx = startSample + i;
        const float in = buf.getSample (0, idx);

        // "spiser båndet": tilfeldige brå bursts der båndet kliker — dødt + pitch-glitch
        if (! rec && eat > 0.0)
        {
            if (eatLeft > 0)
                --eatLeft;
            else if (rnd.nextDouble() < eat * 0.0005)
                eatLeft = (int) ((0.01 + rnd.nextDouble() * 0.12) * sampleRate); // 10–130 ms
        }

        // wow (0.8 Hz) + flutter (30 Hz) modulerer båndhastigheten
        lfoT += 1.0 / sampleRate;
        const double mod = 1.0 + fl * (0.03 * std::sin (2.0 * M_PI * 0.8 * lfoT)
                                       + 0.008 * std::sin (2.0 * M_PI * 30.0 * lfoT));
        double adv = sp * mod;
        if (reverse_.load() && ! rec)
            adv = -adv; // REVERSE: båndet løper baklengs ved avspilling
        if (! rec && eatLeft > 0)
            adv *= 0.25 + rnd.nextDouble() * 1.8; // lesehastighet hopper (pitch-glitch)

        const int wi = (int) writePos % len;
        if (rec)
        {
            // båndmetning ved opptak: drive inn i tanh + litt bias (gir myke
            // 2./3.-harmoniske — "tape compression"/glue, eksperimenterbart)
            if (sat > 0.0)
            {
                const float drive = 1.0f + (float) sat * 14.0f;
                const float bias = (float) sat * 0.35f;
                loop[(size_t) wi] = std::tanh (in * drive + bias) / (1.0f + (float) sat * 0.55f);
            }
            else
                loop[(size_t) wi] = in;
            tape_ = true;
        }

        // avspilling fra loopen med lineær interpolasjon (readPos normaliseres —
        // REVERSE gir negativ pos)
        double rp = std::fmod (readPos, (double) len);
        if (rp < 0.0)
            rp += (double) len;
        const int ri = (int) rp;
        const int ri1 = (ri + 1) % len;
        const double frac = rp - (double) ri;
        double y = loop[(size_t) ri] * (1.0 - frac) + loop[(size_t) ri1] * frac;

        // slitt bånd: metning + støy + dropouts
        if (worn > 0.0 && ! rec)
        {
            y = std::tanh (y * (1.0 + worn * 6.0)) / (1.0 + worn * 0.6);
            y += (rnd.nextDouble() * 2.0 - 1.0) * worn * 0.05;
            if (rnd.nextDouble() < worn * 0.0006)
                y *= 0.1; // dropout
        }

        // spiser båndet: hard dropout mens burst varer
        if (! rec && eatLeft > 0)
            y *= 0.03;

        buf.setSample (0, idx, rec ? in : (float) y);
        for (int c = 1; c < buf.getNumChannels(); ++c)
            buf.setSample (c, idx, rec ? buf.getSample (c, idx) : (float) y);
        peak = jmax (peak, std::fabs (buf.getSample (0, idx)));

        writePos += adv;
        if (writePos >= len) writePos -= len;
        else if (writePos < 0.0) writePos += len;
        readPos += adv;
        if (rec)
        {
            if (readPos >= len) readPos -= len;
            else if (readPos < 0.0) readPos += len;
        }
        else
        {
            // avspilling looper kun siste opptak (spanLen), ikke hele båndet
            const double span = spanLen > 0.0 ? spanLen : (double) len;
            readPos = std::fmod (readPos, span);
            if (readPos < 0.0)
                readPos += span;
        }
    }

    outPeakDb.store (peak > 0.0f ? 20.0f * std::log10 (peak) : -200.0f);
}

} // namespace tr
