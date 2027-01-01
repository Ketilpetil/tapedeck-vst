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
    s0sm_ = s1sm_ = 0.0;
    rpPrev_ = 0.0;
    xf_ = 0;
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
    s0sm_ *= scale;
    s1sm_ *= scale;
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
            overdub_ = true;
        }
        else if (tape_.load() && spanLen > 0.0 && ! loop.empty())
        {
            // andre REC = overdub: behold båndet, loopen starter med én gang,
            // skriv fra nåværende avspillingsposisjon
            writePos = readPos;
            overdub_ = true;
        }
        else
        {
            tape_ = false;   // nytt opptak — båndet "viskes" etter hvert som det skrives
            writePos = 0.0;
            readPos = 0.0;
            spanLen = 0.0;
            overdub_ = false;
        }
    }
    else
    {
        if (liveSync_.load() && ! loop.empty())
        {
            spanLen = (double) loop.size(); // fortsett å loope hele båndet
            s0sm_ = 0.0;
            s1sm_ = spanLen;
            rpPrev_ = 0.0;
            xf_ = 0;
        }
        else if (overdub_)
        {
            // overdub ferdig: behold spanLen og readPos — loopen fortsetter sømløst
            overdub_ = false;
        }
        else
        {
            readPos = 0.0;   // avspilling starter fra begynnelsen av båndet
            // loop kun det som faktisk ble tatt opp (ikke hele båndet med stillhet rundt)
            spanLen = jmin (writePos, (double) loop.size());
            s0sm_ = 0.0;
            s1sm_ = spanLen;
            rpPrev_ = 0.0;
            xf_ = 0;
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
    s0sm_ = s1sm_ = 0.0;
    rpPrev_ = 0.0;
    xf_ = 0;
    overdub_ = false;
    aa1_ = aa2_ = bump_ = 0.0;
    satLp_ = hys_ = satPrev_ = dcX_ = dcY_ = 0.0;
    jaM_ = jaH_ = satLpPrev_ = 0.0;
    scrapeF_ = 120.0;
    scrapeAmp_ = 0.0;
}

double TapeDeck::tapePosition() const noexcept
{
    const juce::ScopedLock sl (lock);
    return loop.empty() ? 0.0 : readPos / (double) loop.size();
}

int TapeDeck::copyLoopRegion (std::vector<float>& out) noexcept
{
    const juce::ScopedLock sl (lock);
    if (loop.empty() || spanLen < 1.0)
        return 0;
    const double base = spanLen;
    double s0 = startFrac_.load() * base;
    double s1 = stopFrac_.load() * base;
    if (s1 - s0 < 1.0)
        s1 = s0 + 1.0;
    const int n = (int) (s1 - s0);
    if (n < 1)
        return 0;
    out.resize ((size_t) n);
    const int len = (int) loop.size();
    for (int i = 0; i < n; ++i)
    {
        const double pos = s0 + i;
        const int ri = ((int) pos) % len;
        const int ri1 = (ri + 1) % len;
        const double fr = pos - (double) (int) pos;
        out[(size_t) i] = loop[(size_t) ri] * (float) (1.0 - fr) + loop[(size_t) ri1] * (float) fr;
    }
    return n;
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
    if (! playing_.load() && ! rec) // STOP: båndet står stille, output = stillhet
    {
        buf.clear (startSample, numSamples);
        outPeakDb.store (-200.0f);
        return;
    }
    // "tapeLive" = eksisterende bånd som looper (også under overdub-REC)
    const bool tapeLive = tape_.load() && spanLen > 0.0;
    float peak = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        const int idx = startSample + i;
        const float in = buf.getSample (0, idx);

        // "spiser båndet": tilfeldige bursts — lengre (20–170 ms), dybde skalerer med eat
        if (! rec && eat > 0.0)
        {
            if (eatLeft > 0)
                --eatLeft;
            else if (rnd.nextDouble() < eat * 0.0005)
            {
                eatLeft = (int) ((0.02 + rnd.nextDouble() * 0.15) * sampleRate); // 20–170 ms
                eatDepth_ = (0.02 + rnd.nextDouble() * 0.12) * (0.3 + 0.7 * eat); // lav eat = grunnere dropp
                eatGlideT_ = 0.25 + rnd.nextDouble() * 1.8; // pitch-glitch-mål for denne bursten
            }
        }
        // myk inn/ut av dropout (~10 ms) og slew på pitch-glitch — ingen harde klikk
        const double eatTarget = (! rec && eatLeft > 0) ? eatDepth_ : 1.0;
        eatGain_ += (eatTarget - eatGain_) * 0.002;
        const double glideTarget = (! rec && eatLeft > 0) ? eatGlideT_ : 1.0;
        eatGlide_ += (glideTarget - eatGlide_) * 0.01;

        // wow + flutter modulerer båndhastigheten — mer organisk enn én fast LFO:
        // hovedsvingning 0.8 Hz + sakte driv 0.15 Hz + 30 Hz flutter + tilfeldig
        // "scrape flutter" (høyfrekvent, skiftende frekvens/amplitude). Alt skaleres
        // med fl, så fl=0 gir eksakt 1.0 (bit-true ved av).
        lfoT += 1.0 / sampleRate;
        if (rnd.nextDouble() < 0.001) // ny scrape-burst
        {
            scrapeF_ = 90.0 + rnd.nextDouble() * 160.0;
            scrapeAmp_ = 0.003 + rnd.nextDouble() * 0.005;
        }
        const double scrape = scrapeAmp_ * std::sin (2.0 * M_PI * scrapeF_ * lfoT);
        const double mod = 1.0 + fl * (0.030 * std::sin (2.0 * M_PI * 0.8 * lfoT)
                                       + 0.012 * std::sin (2.0 * M_PI * 0.15 * lfoT + 1.7)
                                       + 0.008 * std::sin (2.0 * M_PI * 30.0 * lfoT)
                                       + scrape);
        double adv = sp * mod;
        if (reverse_.load() && ! rec)
            adv = -adv; // REVERSE: båndet løper baklengs ved avspilling
        if (! rec && eatLeft > 0)
            adv *= eatGlide_; // lesehastighet hopper — nå slew'et, ikke per-sample-tilfeldig

        const int wi = (int) writePos % len;
        if (rec)
        {
            // Båndmodell ved REC-metning:
            //  1) HF self-erasure — lavpass før metning som strammes med drive
            //  2) Jiles-Atherton hysterese (samme modell som ChowTapeModel bruker,
            //     normaliserte parametre) — båndet får ekte "minne"/hysterese
            //  3) lett bias (asymmetri → 2./3.-harmoniske)
            //  4) DC-block etter bias
            //  5) valgfritt HQ: 2x oversamplet ulineæritet (halverer aliasing)
            if (sat > 0.0)
            {
                const double cut = jmax (4000.0, 20000.0 - sat * 16000.0);
                const double a = 1.0 - std::exp (-2.0 * M_PI * cut / sampleRate);
                satLp_ += a * ((double) in - satLp_);
                const double drive = 1.0 + sat * 14.0;
                const double bias  = sat * 0.30;

                // Jiles-Atherton, ett steg: H -> M (tilstand i jaM_/jaH_)
                auto jaStep = [this] (double H)
                {
                    constexpr double ms = 1.0, a = 1.5, alpha = 0.4, k = 0.3, c = 0.2;
                    auto langevin = [] (double x) // L(x) = coth(x) - 1/x
                    {
                        return std::fabs (x) < 1e-4 ? x / 3.0
                                                    : 1.0 / std::tanh (x) - 1.0 / x;
                    };
                    const double dH = H - jaH_;
                    const double delta = dH >= 0.0 ? 1.0 : -1.0;
                    const double x = (H + alpha * jaM_) / a;
                    const double man = ms * langevin (x); // anhysteretisk magnetisering
                    // dMan/dH (for den reversible komponenten, faktor c)
                    const double lprime = std::fabs (x) < 1e-3
                        ? 1.0 / 3.0 - x * x / 15.0
                        : 1.0 / (x * x) - 1.0 / (std::sinh (x) * std::sinh (x));
                    const double dMan = ms * lprime / a;
                    double denom = k * delta - alpha * (man - jaM_);
                    if (std::fabs (denom) < 1e-6)
                        denom = denom >= 0.0 ? 1e-6 : -1e-6;
                    const double dMirr = (man - jaM_) / denom;
                    const double dMdH = c * dMan + (1.0 - c) * dMirr;
                    double m = jaM_ + dMdH * dH;
                    m = jlimit (-ms * 1.02, ms * 1.02, m);
                    jaM_ = m;
                    jaH_ = H;
                    return m;
                };

                const double H = drive * satLp_ + bias;
                double w;
                if (hq_.load())
                {
                    // 2x oversampling: evaluer ulineæriteten også på midtpunktet
                    // mellom forrige og nåværende sample, gjennomsnitt resultatet
                    const double savedM = jaM_, savedH = jaH_;
                    const double w1 = jaStep (H);
                    jaM_ = savedM; jaH_ = savedH;      // rewind
                    const double w2 = jaStep (0.5 * (H + drive * satLpPrev_ + bias));
                    w = 0.5 * (w1 + w2);                   // state nå = etter siste subsample
                }
                else
                    w = jaStep (H);

                satLpPrev_ = satLp_;
                dcY_ = w - dcX_ + 0.995 * dcY_;
                dcX_ = w;
                loop[(size_t) wi] = (float) (dcY_ / (1.0 + sat * 0.55));
            }
            else
                loop[(size_t) wi] = in;
            tape_ = true;
        }

        // avspilling fra loopen med lineær interpolasjon (readPos normaliseres —
        // REVERSE gir negativ pos)
        double rp;
        if (! tapeLive)
        {
            rp = std::fmod (readPos, (double) len);
            if (rp < 0.0)
                rp += (double) len;
        }
        else
        {
            // loop-region [s0sm, s1sm) med slewede grenser. readPos holdes nå alltid
            // INNENFOR regionen (wrap nederst i løkken), så rp = readPos er en
            // kontinuerlig posisjon: når start/stopp dras, flyttes grensene UTEN at
            // leseposisjonen sklir over båndet — ingen scrub-lyd, ingen knepp.
            const double base = spanLen;
            const double s0t = startFrac_.load() * base;
            const double s1t = stopFrac_.load() * base;
            s0sm_ += (s0t - s0sm_) * 0.001; // ~23 ms slew ved 44.1k
            s1sm_ += (s1t - s1sm_) * 0.001;
            if (s1sm_ - s0sm_ < 1.0)
                s1sm_ = s0sm_ + 1.0;
            const double region = s1sm_ - s0sm_;
            rp = readPos;
            // detekter loop-wrap (naturlig passering ELLER grense flyttet forbi rp) -> crossfade
            if (std::fabs (rp - rpPrev_) > region * 0.5)
            {
                xf_ = xfLen_;
                rpCont_ = rp + (adv >= 0.0 ? region : -region); // pos uten wrap
            }
            rpPrev_ = rp;
        }
        const int ri = (int) rp;
        const int ri1 = (ri + 1) % len;
        const double frac = rp - (double) ri;
        double y = loop[(size_t) ri] * (1.0 - frac) + loop[(size_t) ri1] * frac;

        if (xf_ > 0) // også under overdub-REC (monitor)
        {
            // crossfade (~6 ms) mellom "videre uten wrap" og loop-start — fjerner knepp i loop-punktet
            double pc = std::fmod (rpCont_, (double) len);
            if (pc < 0.0)
                pc += (double) len;
            const int ci = (int) pc;
            const int ci1 = (ci + 1) % len;
            const double cf = pc - (double) ci;
            const double yc = loop[(size_t) ci] * (1.0 - cf) + loop[(size_t) ci1] * cf;
            const double t = (double) xf_ / (double) xfLen_;
            y = t * yc + (1.0 - t) * y;
            rpCont_ += adv;
            --xf_;
        }

        if (tapeLive)
        {
            // head bump: ekte båndløper har lett LF-boost (~70 Hz) fra lesehodet
            const double ab = 1.0 - std::exp (-2.0 * M_PI * 70.0 / sampleRate);
            bump_ += ab * (y - bump_);
            y += 0.08 * bump_;
            // anti-aliasing ved varispeed: når båndet går RASKERE enn 1x strekkes
            // spekteret — alt over Nyquist/speed folder tilbake. 2-polet lavpass
            // følger speed, så pitch ned får ikke aliasing heller.
            const double cut = jlimit (1500.0, 20000.0, 0.45 * sampleRate / jmax (0.25, sp));
            const double aa = 1.0 - std::exp (-2.0 * M_PI * cut / sampleRate);
            aa1_ += aa * (y - aa1_);
            aa2_ += aa * (aa1_ - aa2_);
            y = aa2_;
        }

        // slitt bånd: metning + støy + dropouts
        if (worn > 0.0 && ! rec)
        {
            y = std::tanh (y * (1.0 + worn * 6.0)) / (1.0 + worn * 0.6);
            y += (rnd.nextDouble() * 2.0 - 1.0) * worn * 0.05;
            if (rnd.nextDouble() < worn * 0.0006)
                y *= 0.1; // dropout
        }

        // spiser båndet: dropout med myk rampe (eatGain_) mens burst varer
        if (! rec)
            y *= (float) eatGain_;

        // ved overdub (REC på eksisterende bånd) monitoreres båndet sammen med input
        const float add = (rec && tapeLive) ? (float) y : 0.0f;
        buf.setSample (0, idx, rec ? in + add : (float) y);
        for (int c = 1; c < buf.getNumChannels(); ++c)
            buf.setSample (c, idx, rec ? buf.getSample (c, idx) + add : (float) y);
        peak = jmax (peak, std::fabs (buf.getSample (0, idx)));

        writePos += adv;
        if (writePos >= len) writePos -= len;
        else if (writePos < 0.0) writePos += len;
        readPos += adv;
        if (! tapeLive)
        {
            if (readPos >= len) readPos -= len;
            else if (readPos < 0.0) readPos += len;
        }
        else
        {
            // hold readPos innenfor loop-regionen — wrap skjer HER, så rp over alltid er
            // kontinuerlig (ingen scrub når start/stopp endres mens båndet spiller)
            const double region = s1sm_ - s0sm_;
            if (region > 0.0)
            {
                while (readPos >= s1sm_) readPos -= region;
                while (readPos < s0sm_)  readPos += region;
            }
        }
    }

    outPeakDb.store (peak > 0.0f ? 20.0f * std::log10 (peak) : -200.0f);
}

bool TapeDeck::getWaveform (float* dst, int numPoints, double& playhead)
{
    if (! lock.tryEnter()) // audio-tråden holder låsen under process() — ikke blokker GUI
        return false;
    const bool ok = tape_.load() && ! loop.empty() && numPoints > 0;
    if (ok)
    {
        const int len = (int) loop.size();
        // det som faktisk looper; under REC vis kun det som er skrevet så langt (ikke gammelt bånd)
        const double base = spanLen > 0.0 ? spanLen
                          : (recording_.load() && ! overdub_ ? juce::jmax (writePos, 1.0) : (double) len);
        // tegn hele spanet; GUI tegner start/stopp-markører fra loopStartFrac/loopStopFrac.
        // playhead posisjoneres INNI [s0, s1) — transport-linjen går kun mellom start og stopp
        const double s0 = startFrac_.load() * base;
        double s1 = stopFrac_.load() * base;
        if (s1 - s0 < 1.0)
            s1 = s0 + 1.0;
        double rp = std::fmod (readPos - s0, s1 - s0);
        if (rp < 0.0) rp += (s1 - s0);
        playhead = base > 1e-9 ? (s0 + rp) / base : 0.0;
        for (int i = 0; i < numPoints; ++i)
        {
            const double pos = base * (double) i / (double) numPoints;
            const int ri = ((int) pos) % len;
            const int ri1 = (ri + 1) % len;
            const double frac = pos - std::floor (pos);
            dst[i] = (float) (loop[(size_t) ri] * (1.0 - frac) + loop[(size_t) ri1] * frac);
        }
    }
    lock.exit();
    return ok;
}

} // namespace tr
