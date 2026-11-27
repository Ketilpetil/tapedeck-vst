#include "Effects.h"
#include <cmath>
#include <vector>

using juce::jmax;
using juce::jmin;
using juce::jlimit;

namespace tr {

//==============================================================================
static void cookbook (double& b0, double& b1, double& b2, double& a0, double& a1, double& a2,
                      double type, double f0, double sr, double gainDb, double q)
{
    const double A  = std::pow (10.0, gainDb / 40.0);
    const double w0 = 2.0 * M_PI * std::min (f0, sr * 0.49) / sr;
    const double cosw = std::cos (w0), sinw = std::sin (w0);
    const double alpha = sinw / (2.0 * (q > 0.0 ? q : 0.707));

    switch ((int) type)
    {
        case 0: // low shelf
            b0 =    A * ((A + 1) - (A - 1) * cosw + 2 * std::sqrt (A) * alpha);
            b1 =  2 * A * ((A - 1) - (A + 1) * cosw);
            b2 =    A * ((A + 1) - (A - 1) * cosw - 2 * std::sqrt (A) * alpha);
            a0 =        (A + 1) + (A - 1) * cosw + 2 * std::sqrt (A) * alpha;
            a1 =   -2 * ((A - 1) + (A + 1) * cosw);
            a2 =        (A + 1) + (A - 1) * cosw - 2 * std::sqrt (A) * alpha;
            break;
        case 1: // peaking
            b0 =    1 + alpha * A;
            b1 =   -2 * cosw;
            b2 =    1 - alpha * A;
            a0 =    1 + alpha / A;
            a1 =   -2 * cosw;
            a2 =    1 - alpha / A;
            break;
        default: // high shelf
            b0 =    A * ((A + 1) + (A - 1) * cosw + 2 * std::sqrt (A) * alpha);
            b1 = -2 * A * ((A - 1) + (A + 1) * cosw);
            b2 =    A * ((A + 1) + (A - 1) * cosw - 2 * std::sqrt (A) * alpha);
            a0 =        (A + 1) - (A - 1) * cosw + 2 * std::sqrt (A) * alpha;
            a1 =    2 * ((A - 1) - (A + 1) * cosw);
            a2 =        (A + 1) - (A - 1) * cosw - 2 * std::sqrt (A) * alpha;
            break;
    }
}

void Biquad::setCoeffs (double nb0, double nb1, double nb2, double na0, double na1, double na2)
{
    const double inv = 1.0 / na0;
    b0 = nb0 * inv; b1 = nb1 * inv; b2 = nb2 * inv;
    a1 = na1 * inv; a2 = na2 * inv;
}

void Biquad::setLowShelf (double f, double sr, double g)
{
    double b0, b1, b2, a0, a1, a2;
    cookbook (b0, b1, b2, a0, a1, a2, 0, f, sr, g, 0.707);
    setCoeffs (b0, b1, b2, a0, a1, a2);
}

void Biquad::setPeak (double f, double sr, double g, double q)
{
    double b0, b1, b2, a0, a1, a2;
    cookbook (b0, b1, b2, a0, a1, a2, 1, f, sr, g, q);
    setCoeffs (b0, b1, b2, a0, a1, a2);
}

void Biquad::setHighShelf (double f, double sr, double g)
{
    double b0, b1, b2, a0, a1, a2;
    cookbook (b0, b1, b2, a0, a1, a2, 2, f, sr, g, 0.707);
    setCoeffs (b0, b1, b2, a0, a1, a2);
}

void Biquad::setBypass()
{
    b0 = 1; b1 = 0; b2 = 0; a1 = 0; a2 = 0;
}

float Biquad::process (float x, BiquadState& s) const noexcept
{
    const float y = (float) (b0 * x + b1 * s.x1 + b2 * s.x2 - a1 * s.y1 - a2 * s.y2);
    s.x2 = s.x1; s.x1 = x; s.y2 = s.y1; s.y1 = y;
    return y;
}

//==============================================================================
void ThreeBandEQ::setSampleRate (double sr)
{
    sampleRate = sr;
    lastLow = lastMid = lastHigh = 9999.0f;
}

void ThreeBandEQ::setGains (float l, float m, float h)
{
    lowDb = l; midDb = m; highDb = h;
}

void ThreeBandEQ::updateCoeffs()
{
    low[0].setLowShelf (120.0, sampleRate, lastLow);  low[1].setLowShelf (120.0, sampleRate, lastLow);
    mid[0].setPeak (1000.0, sampleRate, lastMid, 0.9); mid[1].setPeak (1000.0, sampleRate, lastMid, 0.9);
    high[0].setHighShelf (8000.0, sampleRate, lastHigh); high[1].setHighShelf (8000.0, sampleRate, lastHigh);
}

void ThreeBandEQ::processBuffer (juce::AudioBuffer<float>& buf)
{
    const float l = lowDb.load(), m = midDb.load(), h = highDb.load();
    const bool changed = (l != lastLow || m != lastMid || h != lastHigh);
    if (changed)
    {
        lastLow = l; lastMid = m; lastHigh = h;
        // prev = forrige mål (første gang: bypass), targ = nye koeffisienter
        Biquad t;
        for (int c = 0; c < 2; ++c)
        {
            for (int k = 0; k < 3; ++k)
                prev[c][k] = haveTarg ? targ[c][k] : Coeffs{};
            t.setLowShelf (120.0, sampleRate, l);   t.getCoeffs (targ[c][0].b0, targ[c][0].b1, targ[c][0].b2, targ[c][0].a1, targ[c][0].a2);
            t.setPeak (1000.0, sampleRate, m, 0.9); t.getCoeffs (targ[c][1].b0, targ[c][1].b1, targ[c][1].b2, targ[c][1].a1, targ[c][1].a2);
            t.setHighShelf (8000.0, sampleRate, h); t.getCoeffs (targ[c][2].b0, targ[c][2].b1, targ[c][2].b2, targ[c][2].a1, targ[c][2].a2);
        }
        haveTarg = true;
    }
    const int n = buf.getNumSamples();
    const int chs = jmin (2, buf.getNumChannels());
    for (int c = 0; c < chs; ++c)
    {
        BiquadState* s = st[c];
        // ved endring glides koeffisientene over maks 5 ms (ikke hele blokken —
        // store offline-blokker skal ikke høre hele glidevinduet)
        const int fadeN = jmax (1, jmin (n, (int) (0.005 * sampleRate)));
        for (int i = 0; i < n; ++i)
        {
            const float f = changed ? jmin (1.0f, (float) (i + 1) / (float) fadeN) : 1.0f;
            float x = buf.getSample (c, i);
            for (int k = 0; k < 3; ++k)
            {
                const Coeffs& A = prev[c][k];
                const Coeffs& B = targ[c][k];
                x = Biquad::processC (x, s[k],
                                       A.b0 + (B.b0 - A.b0) * f, A.b1 + (B.b1 - A.b1) * f,
                                       A.b2 + (B.b2 - A.b2) * f, A.a1 + (B.a1 - A.a1) * f,
                                       A.a2 + (B.a2 - A.a2) * f);
            }
            buf.setSample (c, i, x);
        }
    }
}

//==============================================================================
void Compressor::setSampleRate (double sr)
{
    sampleRate = sr;
    attackCoef  = std::exp (-1.0 / (0.010 * sr)); // 10 ms attack
    releaseCoef = std::exp (-1.0 / (0.150 * sr)); // 150 ms release
}

void Compressor::setParams (float t, float r, bool on)
{
    thr = t; ratio = jmax (1.0f, r); enabled = on;
}

void Compressor::setKnee (float k)
{
    knee = jlimit (0.0f, 48.0f, k);
}

void Compressor::processBuffer (juce::AudioBuffer<float>& buf)
{
    if (! enabled.load())
    {
        gainDbSm = 0.0f;
        return;
    }
    const float t = thr.load(), r = jmax (1.0f, ratio.load());
    const float k = knee.load();
    // Auto-makeup for myk kne: kompenserer kompresjonen akkurat ved terskelen,
    // slik at et signal på terskelnivå ikke endres når kne øker (konstant ut-gain).
    const float makeupDb = k > 0.0f ? (1.0f - 1.0f / r) * k * 0.125f : 0.0f;
    const float makeup = juce::Decibels::decibelsToGain (makeupDb);
    const int n = buf.getNumSamples();
    const int chs = jmin (2, buf.getNumChannels());
    for (int i = 0; i < n; ++i)
    {
        float peak = 0.0f;
        for (int c = 0; c < chs; ++c)
            peak = jmax (peak, std::abs (buf.getSample (c, i)));

        // envelope follower
        const float coef = peak > env ? (float) attackCoef : (float) releaseCoef;
        env = coef * env + (1.0f - coef) * peak;

        const float envDb = juce::Decibels::gainToDecibels (env + 1e-9f);
        const float over = envDb - t; // >0 = over terskelen
        float target = 0.0f;
        if (k <= 0.0f)
        {
            if (over > 0.0f)
                target = -over * (1.0f - 1.0f / r); // hard knee
        }
        else
        {
            // Soft knee: kvadratisk overgang over/under terskelen innenfor ±k/2
            const float x2 = 2.0f * over;
            if (x2 < -k)
                target = 0.0f;
            else if (x2 <= k)
                target = (1.0f / r - 1.0f) * (over + k * 0.5f) * (over + k * 0.5f) / (2.0f * k);
            else
                target = -over * (1.0f - 1.0f / r);
        }

        const float gcoef = target < gainDbSm ? (float) attackCoef : (float) releaseCoef;
        gainDbSm = gcoef * gainDbSm + (1.0f - gcoef) * target;

        const float g = juce::Decibels::decibelsToGain (gainDbSm) * makeup;
        for (int c = 0; c < chs; ++c)
            buf.setSample (c, i, buf.getSample (c, i) * g);
    }
}

//==============================================================================
void Reverb::alloc()
{
    const float s = size.load();
    const double scale = 0.5 + 0.5 * s;
    const int baseL[4] = { 1116, 1188, 1277, 1356 };
    const int baseR[4] = { 1139, 1217, 1307, 1399 };
    const int apL[2] = { 556, 441 };
    const int apR[2] = { 569, 449 };
    for (int i = 0; i < 4; ++i)
    {
        combL[i].line.assign ((size_t) (baseL[i] * scale) + 1, 0.0f);
        combR[i].line.assign ((size_t) (baseR[i] * scale) + 1, 0.0f);
        combL[i].idx = combR[i].idx = 0;
        combL[i].lp = combR[i].lp = 0.0f;
    }
    for (int i = 0; i < 2; ++i)
    {
        this->apL[i].line.assign ((size_t) (apL[i] * scale) + 1, 0.0f);
        this->apR[i].line.assign ((size_t) (apR[i] * scale) + 1, 0.0f);
        this->apL[i].idx = this->apR[i].idx = 0;
    }
}

void Reverb::setSampleRate (double sr) { sampleRate = sr; reset(); }
void Reverb::setSize (double s) { size = (float) jlimit (0.0, 1.0, s); reset(); }
void Reverb::setDamping (double d) { damping = (float) jlimit (0.0, 1.0, d); }
void Reverb::setType (int t) { type = t; reset(); }
void Reverb::setPreDelayMs (double ms) { preDelayMs = (float) jlimit (0.0, 200.0, ms); reset(); }

void Reverb::reset() { alloc(); }


void Reverb::setModulation (double rateHz, double depth)
{
    modRate = (float) juce::jlimit (0.0, 4.0, rateHz);
    modDepth = (float) juce::jlimit (0.0, 1.0, depth);
}

void Reverb::process (juce::AudioBuffer<float>& buf)
{
    const int n = buf.getNumSamples();
    const int chs = jmin (2, buf.getNumChannels());
    const float damp = damping.load();
    const bool spring = type.load() == 1;
    const float gAp = 0.5f;
    const int pdLen = (int) pdL.size();
    // modulasjon: sakte LFO som vipper comb-leseindeks — "chorus i rommet" (per sample)
    const float mRate = modRate.load(), mDepth = modDepth.load();

    for (int i = 0; i < n; ++i)
    {
        modPh += mRate / sampleRate;
        if (modPh > 1.0) modPh -= 1.0;
        const float mOff = mDepth * 6.0f * (float) std::sin (2.0 * M_PI * modPh); // ±6 samples

        float inL = chs > 0 ? buf.getSample (0, i) : 0.0f;
        float inR = chs > 1 ? buf.getSample (1, i) : inL;

        // predelay
        if (pdLen > 1)
        {
            const float pL = pdL[(size_t) pdIdx], pR = pdR[(size_t) pdIdx];
            pdL[(size_t) pdIdx] = inL;
            pdR[(size_t) pdIdx] = inR;
            pdIdx = (pdIdx + 1) % pdLen;
            inL = pL;
            inR = pR;
        }

        // spring: liten tidsmodulasjon på comb-feedback (wow i fjæra)
        float gComb = 0.78f;
        if (spring)
            gComb *= 1.0f + 0.03f * std::sin (2.0 * M_PI * 5.7 * i / sampleRate);

        float wetL = 0.0f, wetR = 0.0f;
        for (int c = 0; c < 4; ++c)
        {
            auto& cl = combL[c];
            const int szL = (int) cl.line.size();
            int rL = cl.idx + (int) std::lround (mOff); // modulasjon (motsatt fase på R)
            rL %= szL; if (rL < 0) rL += szL;
            float dL = cl.line[(size_t) rL];
            cl.lp = damp * cl.lp + (1.0f - damp) * dL;
            cl.line[(size_t) cl.idx] = inL + cl.lp * gComb;
            cl.idx = (cl.idx + 1) % szL;
            wetL += dL;

            auto& cr = combR[c];
            const int szR = (int) cr.line.size();
            int rR = cr.idx - (int) std::lround (mOff);
            rR %= szR; if (rR < 0) rR += szR;
            float dR = cr.line[(size_t) rR];
            cr.lp = damp * cr.lp + (1.0f - damp) * dR;
            cr.line[(size_t) cr.idx] = inR + cr.lp * gComb;
            cr.idx = (cr.idx + 1) % szR;
            wetR += dR;
        }
        wetL *= 0.25f; wetR *= 0.25f;

        for (int a = 0; a < 2; ++a)
        {
            auto& al = apL[a];
            const int sz = (int) al.line.size();
            float d = al.line[(size_t) al.idx];
            float y = d - gAp * wetL;
            al.line[(size_t) al.idx] = wetL + gAp * y;
            al.idx = (al.idx + 1) % sz;
            wetL = y;

            auto& ar = apR[a];
            d = ar.line[(size_t) ar.idx];
            y = d - gAp * wetR;
            ar.line[(size_t) ar.idx] = wetR + gAp * y;
            ar.idx = (ar.idx + 1) % sz;
            wetR = y;
        }

        if (chs > 0) buf.setSample (0, i, wetL);
        if (chs > 1) buf.setSample (1, i, wetR);
    }
}

//==============================================================================
void Delay::alloc()
{
    const int len = jmax (16, (int) (timeSec.load() * sampleRate));
    lineL.assign ((size_t) len, 0.0f);
    lineR.assign ((size_t) len, 0.0f);
    idx = 0;
}

void Delay::setSampleRate (double sr) { sampleRate = sr; reset(); }
void Delay::setTimeSec (double t) { timeSec = (float) jlimit (0.02, 2.0, t); reset(); }
void Delay::setFeedback (double f) { feedback = (float) jlimit (0.0, 0.95, f); }
void Delay::setWet (double w) { wet = (float) jlimit (0.0, 1.0, w); }
void Delay::setFilterHz (double hz) { filterHz = (float) jlimit (200.0, 18000.0, hz); }
void Delay::setWow (double w) { wow = (float) jlimit (0.0, 1.0, w); }
void Delay::reset() { alloc(); }

void Delay::process (juce::AudioBuffer<float>& buf)
{
    const int n = buf.getNumSamples();
    const int chs = jmin (2, buf.getNumChannels());
    const float fb = feedback.load();
    const float w = wet.load();
    const float wowAmt = wow.load();
    const float fc = filterHz.load();
    const int len = (int) lineL.size();
    if (len < 4)
        return;

    // enkel one-pole lowpass i feedback (båndfilter):
    const double a = std::exp (-2.0 * M_PI * std::min ((double) fc, sampleRate * 0.45) / sampleRate);

    for (int i = 0; i < n; ++i)
    {
        const float inL = chs > 0 ? buf.getSample (0, i) : 0.0f;
        const float inR = chs > 1 ? buf.getSample (1, i) : inL;

        // wow: sakte varierende leseposisjon (båndhastighet)
        double rp = idx;
        if (wowAmt > 0.0f)
        {
            wowT += 1.0 / sampleRate;
            rp += wowAmt * 0.004 * len * std::sin (2.0 * M_PI * 0.7 * wowT);
            if (rp < 0.0) rp += len;
            if (rp >= len) rp -= len;
        }
        const int i0 = (int) rp;
        const float frac = (float) (rp - i0);
        const int i1 = (i0 + 1) % len;
        const float dL = lineL[(size_t) i0] * (1.0f - frac) + lineL[(size_t) i1] * frac;
        const float dR = lineR[(size_t) i0] * (1.0f - frac) + lineR[(size_t) i1] * frac;

        // feedback gjennom båndfilter (lowpass)
        lpStL.y1 = (float) (a * lpStL.y1 + (1.0 - a) * (dR * fb)); // bruk y1 som state
        lpStR.y1 = (float) (a * lpStR.y1 + (1.0 - a) * (dL * fb));
        lineL[(size_t) idx] = inL + lpStL.y1; // kryssmating = ping-pong
        lineR[(size_t) idx] = inR + lpStR.y1;
        idx = (idx + 1) % len;

        if (chs > 0) buf.setSample (0, i, inL * (1.0f - w) + dL * w);
        if (chs > 1) buf.setSample (1, i, inR * (1.0f - w) + dR * w);
    }
}

} // namespace tr
