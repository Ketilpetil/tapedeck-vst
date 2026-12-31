#include "ProModules.h"
#include <algorithm>

using juce::jlimit;
using juce::jmax;
using juce::jmin;

namespace tr {

static inline float db2lin (float db) { return std::exp (db * 0.11512925f); }
static inline float lin2db (float l) { return 20.0f * std::log10 (jmax (1e-9f, l)); }

//==============================================================================
// Comp1176 — UREI 1176LN (1967)
//==============================================================================
void Comp1176::prepare (double sr, int) { sampleRate = sr; reset(); }
void Comp1176::reset() { env = 0.0f; gainSm = 1.0f; scZ = 0.0f; inXfmr.reset(); outXfmr.reset(); grDb = 0.0f; }

void Comp1176::setParams (const double* p) { for (int i = 0; i < 8; ++i) p_[i] = p[i]; }

float Comp1176::transfer (float inDb) const
{
    bool all; const float r = ratioFor ((int) p_[1], all);
    const float thr = -p_[0]; // input ute = lavere terskel
    const float effThr = all ? thr - 6.0f : thr;
    const float effRatio = all ? 20.0f : r;
    const float over = inDb - effThr;
    if (over <= 0.0f) return inDb;
    return effThr + over / effRatio; // myk kne fra FET-cellen ligger i gainFor
}

void Comp1176::process (juce::AudioBuffer<float>& buf, int start, int n)
{
    if (bypassed.load()) return; // ekte bypass — ingenting kjøres
    const float inputDb  = (float) p_[0];
    bool allButtons;
    const float ratio    = ratioFor ((int) p_[1], allButtons);
    const float attUs    = 800.0f - (float) p_[2] * 780.0f;          // 800..20 µs
    const float relMs    = 50.0f + (float) p_[3] * 1050.0f;           // 50 ms..1,1 s
    const float outputDb = (float) p_[4];
    const int   scMode   = (int) p_[5];                               // 0 av, 1 = 80 Hz, 2 = 150 Hz
    const float mix      = (float) p_[6];

    const float inGain   = db2lin (inputDb);
    const float outGain  = db2lin (outputDb);
    const float attC     = 1.0f - std::exp (-1.0f / (float) (attUs * 1e-6 * sampleRate));
    const float relC     = 1.0f - std::exp (-1.0f / (float) (relMs * 0.001 * sampleRate));
    const float thr      = -inputDb; // input-kontrollen flytter terskelen (som originalen)
    const float effThr   = allButtons ? thr - 6.0f : thr;   // all-buttons: lavere grense
    const float effRatio = allButtons ? 20.0f : ratio;      // all-buttons: aggressiv
    const float scA      = scMode > 0 ? 1.0f - std::exp (-(float) (2.0 * 3.14159 * (scMode == 1 ? 80.0 : 150.0) / sampleRate)) : 0.0f;
    const float inDrive  = jmax (0.0f, inputDb / 20.0f);
    const float outDrive = jmax (0.0f, outputDb / 20.0f);

    const int chs = jmin (2, buf.getNumChannels());
    float grPrev = grDb.load(); // forrige GR — driver programavhengig release
    for (int i = 0; i < n; ++i)
    {
        // detektor på max av kanaler (linket), via sidechain-HPF hvis valgt
        float m = 0.0f;
        for (int c = 0; c < chs; ++c)
            m = jmax (m, std::fabs (detSample (buf, c, start + i))); // v2.95: extKey mulig
        if (scMode > 0)
        {
            const float lp = scZ + scA * (m - scZ);
            scZ = lp;
            m = std::fabs (m - lp); // HP
        }
        const float envDb = lin2db (m * inGain + 1e-9f);        // én log per sample
        const float over = envDb - effThr;
        const float gr = over > 0.0f ? over * (1.0f - 1.0f / effRatio) : 0.0f;
        // programavhengig release: når reduksjonen minker, slipp raskere
        const float relEff = gr < grPrev ? relC * (allButtons ? 8.0f : 4.0f) : relC;
        grPrev = gr;
        const float target = db2lin (-gr);                      // én exp per sample
        if (target < gainSm) gainSm += (target - gainSm) * attC;      // rask attack
        else gainSm += (target - gainSm) * jmin (1.0f, relEff * 4.0f); // release m/programavh.
        // FET-cellen i signalveien: ikke-lineær gain vs kontrollspenning,
        // normalisert til 1 ved vc=0 slik at den bare biter når det skjer GR
        const float vc = jlimit (0.0f, 1.0f, gr / 60.0f);
        const float g = gainSm * (FetCell::gainFor (vc) / FetCell::gainFor (0.0f));
        grDb = -lin2db (g);

        for (int c = 0; c < chs; ++c)
        {
            const float x = buf.getSample (c, start + i);
            const float driven = inXfmr.process (x * inGain, inDrive);
            const float comped = driven * g;
            const float out = outXfmr.process (comped * outGain, outDrive);
            buf.setSample (c, start + i, x * (1.0f - mix) + out * mix);
        }
    }
    pushGR (grDb.load());
}

//==============================================================================
// CompModern — Pro-C 2 / Compassion-stil
//==============================================================================
void CompModern::prepare (double sr, int maxBlock)
{
    sampleRate = sr;
    osBuf.assign ((size_t) maxBlock * 2 + 4, 0.0f);
    reset();
}
void CompModern::reset()
{
    envPeak = envRms = 0.0f; gainSm = 1.0f; scLp = scHpZ = scBell = 0.0f;
    std::fill (std::begin (lookL), std::end (lookL), 0.0f);
    std::fill (std::begin (lookR), std::end (lookR), 0.0f);
    lookIdx = 0; grDb = 0.0f;
}
void CompModern::setParams (const double* p) { for (int i = 0; i < 14; ++i) p_[i] = p[i]; }

float CompModern::kneeGain (float over, float ratio, float kneeDb) const
{
    // eksplisitt kne-funksjon (kontinuerlig), ikke tabell
    if (over <= -kneeDb * 0.5f) return 0.0f;
    if (over >= kneeDb * 0.5f) return over * (1.0f - 1.0f / ratio);
    const float k = over + kneeDb * 0.5f;
    return (1.0f - 1.0f / ratio) * k * k / (2.0f * kneeDb);
}
float CompModern::transfer (float inDb) const
{
    const float over = inDb - (float) p_[0];
    return inDb - kneeGain (over, (float) p_[1], (float) p_[2]);
}

void CompModern::process (juce::AudioBuffer<float>& buf, int start, int n)
{
    if (bypassed.load()) return;
    const float thr     = (float) p_[0];
    const float ratio   = jmax (1.0f, (float) p_[1]);
    const float kneeDb  = (float) p_[2];
    const float attC    = 1.0f - std::exp (-1.0f / (float) (jmax (0.01, (double) p_[3]) * 0.001 * sampleRate));
    const int   lookN   = jlimit (0, 1023, (int) (p_[4] * 0.001 * sampleRate));
    const float relMs   = jmax (5.0f, (float) p_[5]);
    const float relProg = (float) p_[6];      // grad av programavhengighet
    const int   detMode = (int) p_[7];        // 0 peak, 1 RMS, 2 2-trinns
    const int   scMode  = (int) p_[8];        // 0 av, 1 HP, 2 LP, 3 bell
    const float scF     = (float) p_[9];
    const int   msMode  = (int) p_[10];       // 0 av, 1 mid, 2 side
    const int   extSC   = (int) p_[11];
    const float mix     = (float) p_[12];

    const int chs = jmin (2, buf.getNumChannels());
    // sidechain-filterkoeffisienter
    const float lpA = 1.0f - std::exp (-(float) (2.0 * 3.14159 * scF / sampleRate));

    // 2x overdimensjonert detektor
    const int n2 = n * 2;
    for (int i = 0; i < n && 2 * i + 1 < (int) osBuf.size(); ++i)
    {
        float m;
        if (extKey != nullptr) // v2.95: ekstern key fra valgt spor — overstyrer kanal-SC
        {
            m = 0.0f;
            for (int c = 0; c < 2; ++c)
                m = jmax (m, std::fabs (detSample (buf, c, start + i)));
        }
        else if (chs > 1 && extSC)
            m = std::fabs (buf.getSample (1, start + i)); // ekstern SC fra annen kanal
        else
        {
            m = chs > 0 ? std::fabs (buf.getSample (0, start + i)) : 0.0f;
            if (chs > 1) m = jmax (m, std::fabs (buf.getSample (1, start + i)));
        }
        osBuf[(size_t) (2 * i)] = m;
        osBuf[(size_t) (2 * i + 1)] = m; // hold (enkel 2x, ikke interpolert — detektor nok)
    }
    float grTarget = 0.0f;
    for (int i = 0; i < n2; ++i)
    {
        float s = osBuf[(size_t) i];
        // sidechain EQ før detektor
        if (scMode == 1) { const float lp = scLp + lpA * (s - scLp); scLp = lp; s = std::fabs (s - lp); }       // HP
        else if (scMode == 2) { scLp += lpA * (s - scLp); s = scLp; }                                              // LP
        else if (scMode == 3) { const float lp = scLp + lpA * (s - scLp); scLp = lp; const float hpv = std::fabs (s - lp); scBell += lpA * (hpv - scBell); s = scBell; } // bell
        const float peak = s;
        envRms += (peak * peak - envRms) * 0.05f;
        if (peak > envPeak) envPeak += (peak - envPeak) * 0.9f; else envPeak += (peak - envPeak) * 0.001f;
        float det = detMode == 1 ? std::sqrt (envRms + 1e-12f) : envPeak;
        if (detMode == 2) det = jmax (envPeak * 0.7f, std::sqrt (envRms + 1e-12f)); // 2-trinns blanding
        const float detDb = lin2db (det + 1e-9f);
        grTarget = kneeGain (detDb - thr, ratio, kneeDb);
    }
    const float relC = 1.0f - std::exp (-1.0f / (float) (relMs * 0.001 * sampleRate));
    // programavhengig release: blanding av fast release + rask når GR minker
    const float target = db2lin (-grTarget);
    const float relUse = relC * (1.0f - relProg) + (relProg * 0.02f);
    if (target < gainSm) gainSm += (target - gainSm) * attC;
    else gainSm += (target - gainSm) * jmin (1.0f, relUse * 4.0f);
    grDb = -lin2db (gainSm);

    for (int i = 0; i < n; ++i)
    {
        float l = chs > 0 ? buf.getSample (0, start + i) : 0.0f;
        float r = chs > 1 ? buf.getSample (1, start + i) : l;
        // lookahead: hver kanal forsinkes lookN samples i egen sirkulær linje
        const int dIdx = (lookIdx + 1024 - lookN) % 1024;
        const float dL = lookN > 0 ? lookL[(size_t) dIdx] : l;
        const float dR = lookN > 0 ? lookR[(size_t) dIdx] : r;
        lookL[(size_t) lookIdx] = l;
        lookR[(size_t) lookIdx] = r;
        lookIdx = (lookIdx + 1) % 1024;
        // gain i M/S-domene hvis valgt, ellers på hver kanal
        float gl = dL, gr2 = dR;
        if (msMode > 0 && chs > 1)
        {
            float mid = (gl + gr2) * 0.5f, side = (gl - gr2) * 0.5f;
            if (msMode == 1) mid *= gainSm; else side *= gainSm;
            gl = mid + side; gr2 = mid - side;
        }
        else
        {
            gl *= gainSm; gr2 *= gainSm;
        }
        if (chs > 0) buf.setSample (0, start + i, l * (1.0f - mix) + gl * mix);
        if (chs > 1) buf.setSample (1, start + i, r * (1.0f - mix) + gr2 * mix);
    }
    pushGR (grDb.load());
}

//==============================================================================
// Neve1073 — Neve 1073/1081 (1970/71) + 33609/2254
//==============================================================================
void Neve1073::prepare (double sr, int) { sampleRate = sr; reset(); }
void Neve1073::reset()
{
    inXfmr.reset(); outXfmr.reset(); opto.reset();
    for (auto* b : { &lowL, &lowR, &midL, &midR, &hiL, &hiR })
        *b = Biquad{};
    hpfZ[0][0] = hpfZ[0][1] = hpfZ[1][0] = hpfZ[1][1] = 0.0f;
    std::fill (std::begin (lastF), std::end (lastF), -1.0);
    vu = 0.0f; grDb = 0.0f;
}
void Neve1073::setParams (const double* p) { for (int i = 0; i < 16; ++i) p_[i] = p[i]; }

void Neve1073::setShelf (Biquad& bq, double sr, double f, double gainDb, bool low)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = 2.0 * 3.14159 * jmin (f, sr * 0.45) / sr;
    const double cw = std::cos (w0), sw = std::sin (w0);
    const double alpha = sw / (2.0 * 0.7071);
    double b0, b1, b2, a0, a1, a2;
    if (low)
    {
        const double sq = 2.0 * std::sqrt (A) * alpha;
        b0 = A * ((A + 1) - (A - 1) * cw + sq); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - sq);
        a0 = (A + 1) + (A - 1) * cw + sq;      a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - sq;
    }
    else
    {
        const double sq = 2.0 * std::sqrt (A) * alpha;
        b0 = A * ((A + 1) + (A - 1) * cw + sq); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - sq);
        a0 = (A + 1) - (A - 1) * cw + sq;      a1 = 2 * ((A - 1) - (A + 1) * cw);        a2 = (A + 1) - (A - 1) * cw - sq;
    }
    bq.b0 = b0 / a0; bq.b1 = b1 / a0; bq.b2 = b2 / a0; bq.a1 = a1 / a0; bq.a2 = a2 / a0;
}
void Neve1073::setBell (Biquad& bq, double sr, double f, double gainDb, double q)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = 2.0 * 3.14159 * jmin (f, sr * 0.45) / sr;
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
    const double a0 = 1.0 + alpha / A;
    bq.b0 = (1.0 + alpha * A) / a0; bq.b1 = -2.0 * cw / a0; bq.b2 = (1.0 - alpha * A) / a0;
    bq.a1 = -2.0 * cw / a0; bq.a2 = (1.0 - alpha / A) / a0;
}

void Neve1073::updateEq (double sr)
{
    static const double lowF[]  = { 35, 60, 100, 220 };
    static const double midF[]  = { 360, 700, 1600, 3200, 4800, 7200 };
    static const double hiF73[] = { 5000, 10000, 12000, 16000 };
    static const double hiF81[] = { 4500, 7000, 10000, 12000, 15000 };
    const double lf = lowF[jlimit (0, 3, (int) p_[2])];
    const double mf = midF[jlimit (0, 5, (int) p_[4])];
    const bool mode81 = p_[6] > 0.5;
    const double hf = mode81 ? hiF81[jlimit (0, 4, (int) p_[7])] : hiF73[jlimit (0, 3, (int) p_[7])];
    if (lastF[0] != lf || lastF[1] != p_[3]) { setShelf (lowL, sr, lf, p_[3], true); setShelf (lowR, sr, lf, p_[3], true); lastF[0] = lf; lastF[1] = p_[3]; }
    if (lastF[2] != mf || lastF[3] != p_[5]) { setBell (midL, sr, mf, p_[5], 1.2); setBell (midR, sr, mf, p_[5], 1.2); lastF[2] = mf; lastF[3] = p_[5]; }
    if (lastF[4] != hf || lastF[5] != p_[8] || lastF[6] != p_[6]) { setShelf (hiL, sr, hf, p_[8], false); setShelf (hiR, sr, hf, p_[8], false); lastF[4] = hf; lastF[5] = p_[8]; lastF[6] = p_[6]; }
}

void Neve1073::process (juce::AudioBuffer<float>& buf, int start, int n)
{
    if (bypassed.load()) return;
    updateEq (sampleRate);
    const float micGain = db2lin ((float) p_[0] * 5.0f);          // 0..80 dB i 5 dB-steg
    const int   hpfSel  = (int) p_[1];
    const float silk    = (float) p_[9];
    const float drive   = (float) p_[10];
    const float outGain = db2lin ((float) p_[11]);
    const bool  dynOn   = p_[12] > 0.5;
    const float dynThr  = (float) p_[13];
    const float dynRatio= jlimit (1.5f, 3.0f, (float) p_[14]);
    static const double hpfF[] = { 0, 50, 80, 100, 300 };
    const float hpfA = hpfSel > 0 ? 1.0f - std::exp (-(float) (2.0 * 3.14159 * hpfF[hpfSel] / sampleRate)) : 0.0f;
    if (dynOn) opto.setTimes (sampleRate, 10.0f, 250.0f);

    const int chs = jmin (2, buf.getNumChannels());
    float outPeak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < chs; ++c)
        {
            float x = detSample (buf, c, start + i); // v2.95: extKey bytter detektor-kilde
            // klasse-A mic-pre: input-transformator + stegvis gain
            x = inXfmr.process (x * micGain, 0.15f + drive * 0.3f);
            // HPF (2x one-pole = 12 dB/okt)
            if (hpfSel > 0)
            {
                // 2x one-pole HPF i kaskade = 12 dB/okt
                const float lp1 = hpfZ[c][0] + hpfA * (x - hpfZ[c][0]);
                hpfZ[c][0] = lp1;
                const float hp1 = x - lp1;
                const float lp2 = hpfZ[c][1] + hpfA * (hp1 - hpfZ[c][1]);
                hpfZ[c][1] = lp2;
                x = hp1 - lp2;
            }
            // EQ: low shelf, mid bell, high shelf
            auto& lo = c == 0 ? lowL : lowR;
            auto& md = c == 0 ? midL : midR;
            auto& hi = c == 0 ? hiL : hiR;
            auto run = [] (Biquad& b, float v) {
                const float y = (float) (b.b0 * v + b.b1 * b.z1 + b.b2 * b.z2 - b.a1 * b.z3 - b.a2 * b.z4);
                b.z2 = b.z1; b.z1 = v; b.z4 = b.z3; b.z3 = y;
                return y;
            };
            x = run (lo, x);
            x = run (md, x);
            x = run (hi, x);
            // Silk: harmonisk diskant — myk klipping av HP-delen
            if (silk > 0.0f)
            {
                const float hp = x - (hi.z3 * 0.0f + x); // enkel: bruk differanse mot lavpass via mid-state
                (void) hp;
                x += TapeSat::sat (x * 4.0f, silk * 0.5f) * 0.06f * silk; // lett 3.-harmonisk i toppen
            }
            // 33609/2254 optisk dynamikk
            if (dynOn)
            {
                const float lvl = std::fabs (x);
                const float og = opto.gainFor (lvl, jlimit (0.0f, 1.0f, (lin2db (lvl + 1e-9f) - dynThr) / 30.0f) * (dynRatio - 1.0f));
                x *= og;
                grDb = -lin2db (og);
            }
            // utgangstransformator med drive + utgain
            x = outXfmr.process (x * outGain, drive);
            buf.setSample (c, start + i, x);
            outPeak = jmax (outPeak, std::fabs (x));
        }
    }
    // VU-ballistikk: rask attack, ~300 ms release
    const float target = lin2db (outPeak + 1e-9f);
    const float cA = 1.0f - std::exp (-1.0f / (float) (0.005 * sampleRate));
    const float cR = 1.0f - std::exp (-1.0f / (float) (0.3 * sampleRate));
    float v = vu.load();
    v += (target - v) * (target > v ? cA : cR);
    vu = v;
    pushGR (grDb.load());
}

//==============================================================================
// DigitalDelay — PCM42 / TC 2290
//==============================================================================
void DigitalDelay::prepare (double sr, int maxBlock)
{
    sampleRate = sr;
    const int len = (int) (2.5 * sr) + maxBlock + 16;
    lineL.assign ((size_t) len, 0.0f);
    lineR.assign ((size_t) len, 0.0f);
    reset();
}
void DigitalDelay::reset()
{
    std::fill (lineL.begin(), lineL.end(), 0.0f);
    std::fill (lineR.begin(), lineR.end(), 0.0f);
    wIdx = 0; readPos = 0.0f; modPh = 0.0f; fbLpL = fbLpR = 0.0f;
    timeSm = 300.0f; timeMsSm.store (300.0f); grDb = 0.0f;
}
void DigitalDelay::setParams (const double* p) { for (int i = 0; i < 10; ++i) p_[i] = p[i]; }

void DigitalDelay::process (juce::AudioBuffer<float>& buf, int start, int n)
{
    if (bypassed.load()) return;
    const float timeMs   = (float) p_[0];
    const float feedback = (float) p_[1];
    const float modRate  = (float) p_[2];
    const float modDepth = (float) p_[3];
    const float mpg      = (float) p_[4];
    const bool  hold     = p_[5] > 0.5;
    const bool  reverse  = p_[6] > 0.5;
    const float duck     = (float) p_[7];
    const float fbF      = (float) p_[8];
    const float mix      = (float) p_[9];

    const int len = (int) lineL.size();
    const float fbA = 1.0f - std::exp (-(float) (2.0 * 3.14159 * fbF / sampleRate));
    const float modStep = (float) (2.0 * 3.14159 * modRate / sampleRate);
    const int chs = jmin (2, buf.getNumChannels());
    for (int i = 0; i < n; ++i)
    {
        modPh += modStep;
        if (modPh > 6.2831853f) modPh -= 6.2831853f;
        // glidende tidsendring per sample — aldri samplevise hopp
        timeSm += (timeMs - timeSm) * 0.002f;
        // modulasjon av forsinkelsestid — glidende, ikke samplevise hopp
        const float mod = 1.0f + modDepth * 0.5f * std::sin (modPh);
        float delaySamples = jlimit (16.0f, (float) len - 4.0f, timeSm * 0.001f * (float) sampleRate * mod);

        // MPG: lesepeker = skrivepeker − dist. Når dist endres (modulasjon), flyttes
        // lesepekeren og det gir pitch-glide. Glidende dist (ikke samplehopp).
        float dist = jlimit (16.0f, (float) len - 4.0f, delaySamples);
        float rpF = (float) wIdx - dist;
        rpF = rpF < 0.0f ? rpF + len : rpF;
        int rp = (int) rpF % len;
        float frac = rpF - std::floor (rpF);

        float inL = chs > 0 ? buf.getSample (0, start + i) : 0.0f;
        float inR = chs > 1 ? buf.getSample (1, start + i) : inL;
        // les forsinket signal først (lineær interpolasjon — glatt, revers = baklengs)
        const int r0 = rp;
        const int r1 = (r0 + (reverse ? -1 : 1) + len) % len;
        const float sL = lineL[(size_t) r0] * (1.0f - frac) + lineL[(size_t) r1] * frac;
        const float sR = lineR[(size_t) r0] * (1.0f - frac) + lineR[(size_t) r1] * frac;

        // ducking: senk feedback mens input er høy
        const float inLvl = jmax (std::fabs (inL), std::fabs (inR));
        const float duckG = 1.0f - duck * jlimit (0.0f, 0.8f, inLvl * 2.0f);
        const float fb = feedback * duckG;
        // feedback-filter (LP) på det FORSINKEDE signalet, så skrives input + fb*filtrert
        fbLpL += fbA * (sL - fbLpL); fbLpR += fbA * (sR - fbLpR);
        // hold: ikke skriv ny input i linjen (kun feedback lever videre = uendelig sustain)
        const float wL = (hold ? 0.0f : inL) + fbLpL * fb;
        const float wR = (hold ? 0.0f : inR) + fbLpR * fb;

        lineL[(size_t) wIdx] = wL;
        lineR[(size_t) wIdx] = wR;

        if (chs > 0) buf.setSample (0, start + i, inL * (1.0f - mix) + sL * mix);
        if (chs > 1) buf.setSample (1, start + i, inR * (1.0f - mix) + sR * mix);

        wIdx = (wIdx + 1) % len;
        readPos = rpF; // tilstand for GUI/inspeksjon
    }
    timeMsSm.store (timeSm); // GUI-verdi oppdateres én gang per blokk
}

//==============================================================================
// TapeEcho — RE-201 / Copicat / Echorec
//==============================================================================
void TapeEcho::prepare (double sr, int maxBlock)
{
    sampleRate = sr;
    const int len = (int) (1.5 * sr) + maxBlock + 16;
    lineL.assign ((size_t) len, 0.0f);
    lineR.assign ((size_t) len, 0.0f);
    reset();
}
void TapeEcho::reset()
{
    std::fill (lineL.begin(), lineL.end(), 0.0f);
    std::fill (lineR.begin(), lineR.end(), 0.0f);
    wIdx = 0; readPos = 0.0f; wowPh = flutPh = 0.0f; fbL = fbR = 0.0f; tape.reset(); grDb = 0.0f;
}
void TapeEcho::setParams (const double* p) { for (int i = 0; i < 10; ++i) p_[i] = p[i]; }

int TapeEcho::headOffsets (int model, int head, int baseSamples, double sr) const
{
    // flere avspillingshoder per modell — andeler av grunntiden
    static const float re201[]  = { 0.42f, 0.71f, 1.0f };   // 3 hoder, intensity styrer hvilke
    static const float copicat[]= { 0.5f, 1.0f };          // 2 hoder (MkII har flere, velg 2)
    static const float echorec[]= { 0.31f, 0.52f, 0.73f, 1.0f }; // 4 hoder på trommelen
    const float* t = model == 1 ? re201 : (model == 2 ? echorec : copicat);
    const int ntaps = model == 1 ? 3 : (model == 2 ? 4 : 2);
    if (head >= ntaps) return baseSamples;
    return (int) (baseSamples * t[head]);
}

void TapeEcho::process (juce::AudioBuffer<float>& buf, int start, int n)
{
    if (bypassed.load()) return;
    const int   model    = (int) p_[0];
    const float timeMs   = (float) p_[1];
    const float feedback = (float) p_[2];
    const float intensity= (float) p_[3];   // RE-201 trinn 1-8
    const float wow      = (float) p_[4];
    const float flutter  = (float) p_[5];
    const float sat      = (float) p_[6];
    const float swell    = (float) p_[7];
    const float speed    = (float) p_[8];   // 0.5..1.5 — fart påvirker tid OG pitch
    const float mix      = (float) p_[9];

    const int len = (int) lineL.size();
    const float base = jlimit (64.0f, (float) len - 8.0f, timeMs * 0.001f * (float) sampleRate / jmax (0.5f, speed));
    const float wowStep = (float) (2.0 * 3.14159 * (0.5 + wow * 5.0) / sampleRate);
    const float flutStep = (float) (2.0 * 3.14159 * (20.0 + flutter * 40.0) / sampleRate);
    const int ntaps = model == 1 ? 3 : (model == 2 ? 4 : 2);

    const int chs = jmin (2, buf.getNumChannels());
    for (int i = 0; i < n; ++i)
    {
        wowPh += wowStep; flutPh += flutStep;
        if (wowPh > 6.2831853f) wowPh -= 6.2831853f;
        if (flutPh > 6.2831853f) flutPh -= 6.2831853f;
        // wow & flutter: sakte sinus + rask "ripple" på leseposisjon
        const float wob = 1.0f + wow * 0.004f * std::sin (wowPh) + flutter * 0.0012f * std::sin (flutPh * 7.0f);

        float inL = chs > 0 ? buf.getSample (0, start + i) : 0.0f;
        float inR = chs > 1 ? buf.getSample (1, start + i) : inL;
        const float inLvl = jmax (std::fabs (inL), std::fabs (inR));
        // swell: når input er stille, bygger feedback opp (swelling delay)
        const float swellG = swell * (inLvl < 0.001f ? 1.0f : 0.0f);
        const float fb = jmin (0.98f, feedback + swellG * 0.3f);
        // båndmetning i feedback-sløyfen
        const float fbS_L = tape.process (fbL * fb, sat + intensity * 0.3f);
        const float fbS_R = tape.process (fbR * fb, sat + intensity * 0.3f);
        fbL = fbS_L + inL; fbR = fbS_R + inR;
        lineL[(size_t) wIdx] = fbL;
        lineR[(size_t) wIdx] = fbR;

        // les fra flere hoder, vektet; speed påvirker pitch fordi lesehastighet != 1
        float sL = 0.0f, sR = 0.0f;
        for (int h = 0; h < ntaps; ++h)
        {
            const int offs = headOffsets (model, h, (int) (base * wob), sampleRate);
            const int r0 = ((wIdx - offs) % len + len) % len;
            const float w = 1.0f / (float) (h + 1); // første hodet sterkest
            sL += lineL[(size_t) r0] * w;
            sR += lineR[(size_t) r0] * w;
        }
        sL /= 1.5f; sR /= 1.5f;
        if (chs > 0) buf.setSample (0, start + i, inL * (1.0f - mix) + sL * mix);
        if (chs > 1) buf.setSample (1, start + i, inR * (1.0f - mix) + sR * mix);
        // speed: raskere avspilling = kortere tid OG høyere pitch (lesepeker går raskere)
        wIdx = (wIdx + 1) % len;
        readPos += speed; (void) readPos;
    }
}

//==============================================================================
// ReverbFDN — PLATE (EMT 140) / HALL (Lexicon 224) / ECM-parallell
//==============================================================================
void ReverbFDN::Core::prepare (double sr, int maxSamples)
{
    for (auto& l : line) l.assign ((size_t) maxSamples + 64, 0.0f);
    reset();
}
void ReverbFDN::Core::reset()
{
    for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f);
    wIdx = 0; lp.fill (0.0f); apZ.fill (0.0f); modPh.fill (0.0f);
}

void ReverbFDN::prepare (double sr_, int maxBlock)
{
    sampleRate = sr_; sr = sr_;
    // Linjelengdene er faste sample-verdier (base × scale ≤ 7211 × 1.65 ≈ 11 900),
    // så alloker alltid nok — resize i runCore ville kunne skje på lydtråden.
    const int maxLine = 13000 + maxBlock + 64;
    plate.prepare (sr_, maxLine);
    hall.prepare (sr_, maxLine);
    pdL.assign ((size_t) (0.25 * sr) + maxBlock + 8, 0.0f);
    pdR.assign (pdL.size(), 0.0f);
    reset();
}
void ReverbFDN::reset()
{
    plate.reset(); hall.reset();
    std::fill (pdL.begin(), pdL.end(), 0.0f);
    std::fill (pdR.begin(), pdR.end(), 0.0f);
    pdIdx = 0; inHpL = inHpR = inLpL = inLpR = 0.0f; hallCompEnv = 0.0f; hallCompGain = 1.0f;
    grDb = 0.0f;
}
void ReverbFDN::setParams (const double* p) { for (int i = 0; i < 13; ++i) p_[i] = p[i]; }

void ReverbFDN::runCore (Core& c, float inL, float inR, float& outL, float& outR,
                         double size, double decay, double damping, double density, double dispersion,
                         double mod, bool hallMod)
{
    // linjelengder: primtall-aktige, skalert av size (plate kort, hall lang)
    static const int plateLen[N] = { 1777, 1847, 1993, 2137, 2251, 2399, 2543, 2687 };
    static const int hallLen[N]  = { 4453, 4721, 5167, 5623, 6013, 6407, 6803, 7211 };
    const int* base = hallMod ? hallLen : plateLen;
    const double scale = 0.35 + size * 1.3;

    std::array<float, N> v;
    for (int k = 0; k < N; ++k)
    {
        const int len = jmax (32, (int) (base[k] * scale));
        if ((int) c.line[(size_t) k].size() < len + 64) c.line[(size_t) k].resize ((size_t) len + 64, 0.0f);
        c.len[(size_t) k] = len;
        // modulasjon (Lexicon-signatur): sinus på leseoffset for hall
        float mo = 0.0f;
        if (hallMod && mod > 0.0)
        {
            c.modPh[(size_t) k] += (float) (2.0 * 3.14159 * (0.11 + 0.07 * k) / sampleRate) * (0.3f + (float) mod);
            mo = (float) mod * 8.0f * std::sin (c.modPh[(size_t) k]);
        }
        int rp = c.wIdx - len + (int) mo;
        rp = ((rp % len) + len) % len;
        float s = c.line[(size_t) k][(size_t) rp];
        // demping i loop (plate-damp / hallens båndbredde)
        const float dampA = (float) (1.0 - damping * 0.9);
        c.lp[(size_t) k] += dampA * 0.4f * (s - c.lp[(size_t) k]);
        s = c.lp[(size_t) k];
        // dispersjon: allpass i loop
        const float ap = dispersion * 0.7f;
        const float apOut = -ap * c.apZ[(size_t) k] + s;
        c.apZ[(size_t) k] = s + ap * apOut;
        v[(size_t) k] = apOut;
    }
    // Householder feedback-matrise: y = (2/N)*sum - x
    float sum = 0.0f;
    for (int k = 0; k < N; ++k) sum += v[(size_t) k];
    // T60-aktig feedback — pow caches per kjerne siden den bare endres når
    // size/decay endres (ikke per sample)
    const double key = scale * 1000.0 + decay;
    if (key != c.fbKey)
    {
        c.fbKey = key;
        c.fbC = (float) std::pow (10.0, -3.0 * (c.len[0] / (float) sampleRate) / (0.2 + decay * 9.0));
    }
    const float fb = c.fbC;
    float inMix = (inL + inR) * 0.5f * 0.55f; // v3.38h: hoyere wet (var 0.25 — for stille)
    for (int k = 0; k < N; ++k)
    {
        const float y = (2.0f / N) * sum - v[(size_t) k];
        const int wi = c.wIdx % c.len[(size_t) k];
        c.line[(size_t) k][(size_t) wi] = v[(size_t) k] * fb * (0.7f + density * 0.3f) + inMix;
    }
    c.wIdx++;
    // les ut fra spredte punkter per linje (tett, ujevn — plate) eller jevn (hall)
    outL = 0.0f; outR = 0.0f;
    for (int k = 0; k < N; ++k)
    {
        const int len = c.len[(size_t) k];
        const int off = hallMod ? (len * (k * 2 + 1) / (2 * N)) : (len * (k * 7 + 3) / (8 * N));
        const int rp = ((c.wIdx - off) % len + len) % len;
        const float s = c.line[(size_t) k][(size_t) rp];
        outL += s * (k % 2 == 0 ? 1.0f : -1.0f);
        outR += s * (k % 2 == 0 ? -0.7f : 0.9f);
    }
    outL *= 0.5f; outR *= 0.5f; // v3.38h: wet makeup (var 0.25)
}

void ReverbFDN::process (juce::AudioBuffer<float>& buf, int start, int n)
{
    if (bypassed.load()) return;
    const int algo = (int) p_[0];
    const double size = p_[1], decay = p_[2], damping = p_[3], predelay = p_[4];
    const double density = p_[5], dispersion = p_[6], mod = p_[7];
    const double ecmMix = p_[8]; // 0 = kun plate, 1 = kun hall
    const double sendHP = p_[9], sendLP = p_[10];
    const float hallComp = (float) p_[11];
    const float wet = (float) p_[12];

    const int chs = jmin (2, buf.getNumChannels());
    const int pdN = jlimit (0, (int) pdL.size() - 1, (int) (predelay * 0.001 * sampleRate));
    const float hpA = 1.0f - std::exp (-(float) (2.0 * 3.14159 * (80.0 + sendHP * 800.0) / sampleRate));
    const float lpA = 1.0f - std::exp (-(float) (2.0 * 3.14159 * (18000.0 - sendLP * 16000.0) / sampleRate));

    for (int i = 0; i < n; ++i)
    {
        float inL = chs > 0 ? buf.getSample (0, start + i) : 0.0f;
        float inR = chs > 1 ? buf.getSample (1, start + i) : inL;
        const float dryL = inL, dryR = inR;
        // predelay
        pdL[(size_t) pdIdx] = inL; pdR[(size_t) pdIdx] = inR;
        const int rp = (pdIdx - pdN + (int) pdL.size()) % (int) pdL.size();
        inL = pdL[(size_t) rp]; inR = pdR[(size_t) rp];
        pdIdx = (pdIdx + 1) % (int) pdL.size();
        // send-EQ (ECM: HP/LP på send-linjene)
        const float hpL = inL - (inHpL += hpA * (inL - inHpL));
        const float hpR = inR - (inHpR += hpA * (inR - inHpR));
        inL = inLpL += lpA * (hpL - inLpL);
        inR = inLpR += lpA * (hpR - inLpR);

        float wL = 0.0f, wR = 0.0f;
        if (algo == 2) // ECM: plate ‖ hall parallell
        {
            float pL, pR, hL, hR;
            runCore (plate, inL * (float) (1.0 - ecmMix), inR * (float) (1.0 - ecmMix), pL, pR,
                     size, decay, damping, density, dispersion, 0.0, false);
            runCore (hall, inL * (float) ecmMix, inR * (float) ecmMix, hL, hR,
                     size, decay, damping, density, dispersion, mod, true);
            // valgfri lett trykk på hall-retur (Rainbow-studio-metoden)
            if (hallComp > 0.0f)
            {
                const float lvl = jmax (std::fabs (hL), std::fabs (hR));
                const float t = db2lin (-18.0f);
                const float over = jmax (0.0f, lvl - t);
                hallCompEnv += (over - hallCompEnv) * 0.01f;
                hallCompGain = db2lin (-hallComp * hallCompEnv * 6.0f);
                hL *= hallCompGain; hR *= hallCompGain;
                grDb = -lin2db (hallCompGain);
            }
            wL = pL + hL; wR = pR + hR;
        }
        else
        {
            runCore (algo == 1 ? hall : plate, inL, inR, wL, wR,
                     size, decay, damping, density, dispersion, mod, algo == 1);
        }
        if (chs > 0) buf.setSample (0, start + i, dryL * (1.0f - wet) + wL * wet);
        if (chs > 1) buf.setSample (1, start + i, dryR * (1.0f - wet) + wR * wet);
    }
    pushGR (grDb.load());
}

//==============================================================================
// ModernEQ — Pro-Q-stil parametrisk EQ med per-bånd dynamikk + analyzer
//==============================================================================
static void rbjSet (ModernEQ::BiquadD& bq, double sr, int type, double f, double gDb, double q)
{
    const double A = std::pow (10.0, gDb / 40.0);
    const double w0 = 2.0 * 3.14159265358979 * juce::jmin (f, sr * 0.45) / sr;
    const double cw = std::cos (w0), sw = std::sin (w0);
    const double alpha = sw / (2.0 * juce::jlimit (0.05, 24.0, q));
    double b0, b1, b2, a0, a1, a2;
    switch (type)
    {
        case 1: // low shelf
        {
            const double sq = 2.0 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) - (A - 1) * cw + sq); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - sq);
            a0 = (A + 1) + (A - 1) * cw + sq;      a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - sq;
            break;
        }
        case 2: // high shelf
        {
            const double sq = 2.0 * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) + (A - 1) * cw + sq); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - sq);
            a0 = (A + 1) - (A - 1) * cw + sq;      a1 = 2 * ((A - 1) - (A + 1) * cw);        a2 = (A + 1) - (A - 1) * cw - sq;
            break;
        }
        case 3: // lowpass (Q=0.7071 Butterworth — kaskaderes til 24 dB/okt)
        {
            const double al = sw / (2.0 * 0.7071);
            b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2;
            a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al;
            break;
        }
        case 4: // highpass
        {
            const double al = sw / (2.0 * 0.7071);
            b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2;
            a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al;
            break;
        }
        case 5: // notch
            b0 = 1; b1 = -2 * cw; b2 = 1;
            a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
            break;
        default: // bell
            b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A;
            a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A;
            break;
    }
    bq.b0 = b0 / a0; bq.b1 = b1 / a0; bq.b2 = b2 / a0; bq.a1 = a1 / a0; bq.a2 = a2 / a0;
}

void ModernEQ::Band::set (double sr, int t, double f, double gDb, double qq)
{
    type = t; freq = f; gainDb = gDb; q = qq;
    if (t == 3 || t == 4)
    {
        rbjSet (main[0], sr, t, f, 0.0, 0.7071);
        rbjSet (main[1], sr, t, f, 0.0, 0.7071);
    }
    else
    {
        rbjSet (main[0], sr, t, f, gDb, qq);
        main[1] = BiquadD();
    }
    // detektor: alltid bell ved båndfrekvensen
    rbjSet (det, sr, 0, f, 0.0, juce::jmax (0.5, qq));
}

void ModernEQ::prepare (double sr, int maxBlock)
{
    sampleRate = sr;
    fft = std::make_unique<juce::dsp::FFT> (10); // 1024
    fftBuf.assign (2048, 0.0f);
    reset();
}
void ModernEQ::reset()
{
    for (auto& ch : bands) for (auto& b : ch) b.clear();
    std::fill (spec.begin(), spec.end(), -120.0f);
    analyzeAcc = 0.0f; analyzeHop = 0; grDb = 0.0f;
    for (auto& ch : lastKey) for (auto& k : ch) k = -1.0;
}
void ModernEQ::setParams (const double* p) { for (int i = 0; i < 28; ++i) p_[i] = p[i]; }

void ModernEQ::updateBands()
{
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < kBands; ++b)
        {
            const int base = 5 * b;
            const double key = p_[base] * 1e7 + p_[base + 1] * 1e4 + p_[base + 2] * 10.0 + p_[base + 3];
            if (key != lastKey[c][(size_t) b])
            {
                lastKey[c][(size_t) b] = key;
                bands[c][(size_t) b].set (sampleRate, (int) p_[base], p_[base + 1], p_[base + 2], p_[base + 3]);
            }
            bands[c][(size_t) b].dyn = p_[base + 4];
        }
}

float ModernEQ::processChannel (float x, int ch, float dynThr)
{
    auto& bs = bands[(size_t) ch];
    float maxGr = 0.0f;
    for (int b = 0; b < kBands; ++b)
    {
        auto& band = bs[(size_t) b];
        float y = band.run (x);
        if (band.dyn > 0.0)
        {
            // per-bånd dynamisk EQ: nivå i båndet over terskel → gain ned
            const float d = band.det.run (x);
            const float lvl = std::fabs (d);
            const float target = lvl > band.env ? lvl : band.env + (lvl - band.env) * 0.01f;
            band.env = target;
            const float over = lin2db (target + 1e-9f) - (float) dynThr;
            const float grT = juce::jlimit (0.0f, 24.0f, over * 2.0f) * (float) band.dyn;
            const float cA = 1.0f - std::exp (-1.0f / (float) (0.005 * sampleRate));
            const float cR = 1.0f - std::exp (-1.0f / (float) (0.15 * sampleRate));
            band.grSm += (grT - band.grSm) * (grT > band.grSm ? cA : cR);
            y *= db2lin (-band.grSm);
            maxGr = jmax (maxGr, band.grSm);
        }
        x = y;
    }
    grDb = maxGr;
    return x;
}

void ModernEQ::process (juce::AudioBuffer<float>& buf, int start, int n)
{
    if (bypassed.load()) return;
    updateBands();
    const int msMode = (int) p_[25];
    const float dynThr = (float) p_[26];
    const int chs = jmin (2, buf.getNumChannels());
    for (int i = 0; i < n; ++i)
    {
        float l = chs > 0 ? buf.getSample (0, start + i) : 0.0f;
        float r = chs > 1 ? buf.getSample (1, start + i) : l;
        if (msMode > 0 && chs > 1)
        {
            float mid = (l + r) * 0.5f, side = (l - r) * 0.5f;
            if (msMode == 1) mid = processChannel (mid, 0, dynThr);
            else             side = processChannel (side, 1, dynThr);
            l = mid + side; r = mid - side;
        }
        else
        {
            if (chs > 0) l = processChannel (l, 0, dynThr);
            if (chs > 1) r = processChannel (r, 1, dynThr);
        }
        if (chs > 0) buf.setSample (0, start + i, l);
        if (chs > 1) buf.setSample (1, start + i, r);
    }
    pushGR (grDb.load());
    analyze (buf, start, n);
}

double ModernEQ::responseAt (double freqHz) const
{
    double m = 1.0;
    for (int b = 0; b < kBands; ++b)
        m *= bands[0][(size_t) b].magAt (freqHz, sampleRate);
    return m;
}

void ModernEQ::analyze (const juce::AudioBuffer<float>& buf, int start, int n)
{
    if (fft == nullptr || n <= 0 || buf.getNumChannels() < 1)
        return;
    // akkumuler til 1024 samples med Hann-vindu
    static const auto win = [] {
        std::array<float, 1024> w {};
        for (int i = 0; i < 1024; ++i) w[(size_t) i] = 0.5f * (1.0f - std::cos (2.0f * 3.14159265f * i / 1023.0f));
        return w;
    }();
    int copied = 0;
    for (int i = 0; i < n && analyzeHop + i < 1024; ++i)
    {
        fftBuf[(size_t) (analyzeHop + i)] = buf.getSample (0, start + i) * win[(size_t) (analyzeHop + i)];
        ++copied;
    }
    analyzeHop += copied;
    if (analyzeHop < 1024)
        return;
    analyzeHop = 0;
    std::fill (fftBuf.begin() + 1024, fftBuf.end(), 0.0f);
    fft->performFrequencyOnlyForwardTransform (fftBuf.data());
    // log-mappede bin 20 Hz .. 20 kHz → 128 bins, dB
    const double f0 = 20.0, f1 = juce::jmin (20000.0, sampleRate * 0.45);
    for (int b = 0; b < kSpecBins; ++b)
    {
        const double fa = f0 * std::pow (f1 / f0, (double) b / kSpecBins);
        const double fb = f0 * std::pow (f1 / f0, (double) (b + 1) / kSpecBins);
        const int i0 = juce::jmax (1, (int) (fa / sampleRate * 1024));
        const int i1 = juce::jmin (511, (int) (fb / sampleRate * 1024) + 1);
        float mx = 1e-9f;
        for (int i = i0; i <= i1; ++i)
            mx = jmax (mx, std::fabs (fftBuf[(size_t) i]));
        spec[(size_t) b] = lin2db (mx * 2.0f / 1024.0f + 1e-9f);
    }
}

//==============================================================================
// RadioFX — ringmod / frekvensskifter (Hilbert) / tremolo
//==============================================================================
void RadioFX::prepare (double sr, int)
{
    sampleRate = sr;
    // Hilbert-transformator: h[m] = 2/(π·m) for odd m, 0 for even, Blackman-vindu
    constexpr int D = (kH - 1) / 2;
    for (int k = 0; k < kH; ++k)
    {
        const double m = (double) k - D;
        double h = (std::fmod (m, 2.0) != 0.0) ? 2.0 / (3.14159265358979 * m) : 0.0;
        const double w = 0.42 + 0.5 * std::cos (2.0 * 3.14159265358979 * m / (kH - 1))
                              + 0.08 * std::cos (4.0 * 3.14159265358979 * m / (kH - 1));
        taps[(size_t) k] = (float) (h * w);
    }
    reset();
}
void RadioFX::reset()
{
    ringL.fill (0.0f); ringR.fill (0.0f);
    hIdxL = hIdxR = 0; ph = 0.0f; driftPh = 0.0f; grDb = 0.0f;
}
void RadioFX::setParams (const double* p) { for (int i = 0; i < 7; ++i) p_[i] = p[i]; }

// Kausal bruk av den symmetriske FIR-en: y[n] = Σ taps[k]·x[n-k] (ring[idx] = x[n-kH]
// før skriving). Dette tilsvarer H(x) med gruppeforsinkelse D, som direkte-signalet
// xd = x[n-D] kompenserer for.
float RadioFX::hilbert (std::array<float, kH>& ring, int& idx, float x)
{
    float y = 0.0f;
    for (int k = 0; k < kH; ++k)
        y += taps[(size_t) k] * ring[(size_t) ((idx - k + kH) % kH)];
    ring[(size_t) idx] = x;
    idx = (idx + 1) % kH;
    return y;
}

void RadioFX::process (juce::AudioBuffer<float>& buf, int start, int n)
{
    if (bypassed.load()) return;
    const int   mode   = (int) p_[0];
    const float fc     = (float) p_[1];
    const float mix    = (float) p_[2];
    const float depth  = (float) p_[3];
    const float drift  = (float) p_[4];

    const int chs = jmin (2, buf.getNumChannels());
    constexpr int D = (kH - 1) / 2; // gruppeforsinkelse — direkte-signal forsinkes tilsvarende
    const float driftStep = (float) (2.0 * 3.14159 * 0.7 / sampleRate); // ~0,7 Hz LFO på bærebølgen
    for (int i = 0; i < n; ++i)
    {
        // bærebølge med valgfri ustabilitet (wow på bærebølgen — radiostudio)
        driftPh += driftStep;
        if (driftPh > 6.2831853f) driftPh -= 6.2831853f;
        const float fcNow = fc + drift * 6.0f * std::sin (driftPh);
        carrierSm.store (fcNow);
        ph += (float) (2.0 * 3.14159 * fcNow / sampleRate);
        if (ph > 6.2831853f) ph -= 6.2831853f;
        const float stereo = (float) p_[6]; // faseoffset på høyre kanal -> bredde
        for (int c = 0; c < chs; ++c)
        {
            const float phC = ph + ((c == 1 && chs > 1) ? stereo * 1.5708f : 0.0f);
            const float cs = std::cos (phC), sn = std::sin (phC);
            auto& ring = c == 0 ? ringL : ringR;
            auto& idx  = c == 0 ? hIdxL : hIdxR;
            const float x = buf.getSample (c, start + i);
            const float xd = ring[(size_t) ((idx + kH - D) % kH)]; // x[n-D], før skriving
            const float h = hilbert (ring, idx, x);
            float y;
            switch (mode)
            {
                case 1:  y = xd * cs - h * sn; break; // skift OPP (SSB)
                case 2:  y = xd * cs + h * sn; break; // skift NED (SSB)
                case 3:  y = xd * (1.0f - depth * 0.5f + depth * 0.5f * sn); break; // tremolo
                default: y = xd * cs; break;          // ringmod
            }
            buf.setSample (c, start + i, x * (1.0f - mix) + y * mix);
        }
    }
    pushGR (0.0f);
}

//==============================================================================
// Rotator — Leslie-aktig roterende høyttaler
//==============================================================================
void Rotator::prepare (double sr, int) { sampleRate = sr; reset(); }
void Rotator::reset()
{
    for (auto& c : chs_) { c.line.fill (0.0f); c.hp.clear(); c.lp.clear(); }
    wIdx = 0; ph = 0.0f; rotSm = 0.0f; lastSplit = -1.0;
    grDb = 0.0f;
}
void Rotator::setParams (const double* p) { for (int i = 0; i < 9; ++i) p_[i] = p[i]; }

void Rotator::setSplit (double f)
{
    // 2. ordens Butterworth LP/HP ved delefrekvens — koeffisienter deles av kanalene
    const double w0 = 2.0 * 3.14159265358979 * juce::jlimit (100.0, sampleRate * 0.45, f) / sampleRate;
    const double cw = std::cos (w0), al = std::sin (w0) / (2.0 * 0.7071);
    const double a0 = 1.0 + al;
    coef.b0 = (1 + cw) / 2 / a0; coef.b1 = -(1 + cw) / a0; coef.b2 = (1 + cw) / 2 / a0; // HP (horn)
    coef.a1 = -2 * cw / a0;      coef.a2 = (1 - al) / a0;
    // LP skrives inn i lp-koeffisientene til hver kanal ved første bruk:
    // (enklere: beregn LP her og kopier til begge kanaler)
    for (auto& c : chs_)
    {
        c.hp.b0 = coef.b0; c.hp.b1 = coef.b1; c.hp.b2 = coef.b2; c.hp.a1 = coef.a1; c.hp.a2 = coef.a2;
        c.lp.b0 = (1 - cw) / 2 / a0; c.lp.b1 = (1 - cw) / a0; c.lp.b2 = (1 - cw) / 2 / a0;
        c.lp.a1 = -2 * cw / a0;     c.lp.a2 = (1 - al) / a0;
    }
    lastSplit = f;
}

void Rotator::process (juce::AudioBuffer<float>& buf, int start, int n)
{
    if (bypassed.load()) return;
    const float speed   = (float) p_[0];      // 0..1
    const float depth   = (float) p_[1];
    const float amDepth = (float) p_[2];
    const float split   = (float) p_[3];
    const float hornLvl = (float) p_[4];
    const float drumLvl = (float) p_[5];
    const float mix     = (float) p_[6];
    const float dist    = (float) p_[8]; // avstand: mer doppler + mer AM
    const float depthE  = depth * (1.0f + dist * 0.8f);
    const float amE     = amDepth * (1.0f + dist * 0.5f);
    if (lastSplit != (double) split) setSplit (split);

    const int chs = jmin (2, buf.getNumChannels());
    // logaritmisk hastighet: 0 → 0 Hz, 1 → ~7 Hz (Leslie "fast")
    const float rotHz = speed <= 0.001f ? 0.0f : (float) std::pow (10.0, -1.1 + speed * 1.95); // ~0.08..7 Hz
    rotSm.store (rotHz);
    const float step = (float) (2.0 * 3.14159 * rotHz / sampleRate);
    for (int i = 0; i < n; ++i)
    {
        ph += step;
        if (ph > 6.2831853f) ph -= 6.2831853f;
        const float hornPh = ph;
        const float drumPh = ph * 0.5f + 1.3f; // tromma går saktere, annen fase
        // doppler: lesepeker svinger rundt D=40
        const float dHorn = 40.0f + depthE * 10.0f * std::sin (hornPh);
        const float dDrum = 40.0f + depthE * 6.0f * std::sin (drumPh);
        // AM på hornet (rotasjon gir amplitude-svingninger)
        const float amHorn = 1.0f - amE * 0.6f * (0.5f + 0.5f * std::sin (hornPh + 1.0f));

        for (int c = 0; c < chs; ++c)
        {
            auto& ch = chs_[(size_t) c];
            const float x = buf.getSample (c, start + i);
            ch.line[(size_t) wIdx] = x;
            auto readDel = [&] (float d) {
                const float rp = (float) wIdx - d;
                const int r0 = ((int) rp % kMaxDel + kMaxDel) % kMaxDel;
                const float frac = rp - std::floor (rp);
                const int r1 = (r0 + 1) % kMaxDel;
                return ch.line[(size_t) r0] * (1.0f - frac) + ch.line[(size_t) r1] * frac;
            };
            // rotor-lesing (doppler) først, så delefilter per retning
            const float horn = ch.hp.run (readDel (dHorn)) * amHorn;
            const float drum = ch.lp.run (readDel (dDrum));
            const float out = horn * hornLvl + drum * drumLvl;
            buf.setSample (c, start + i, x * (1.0f - mix) + out * mix);
        }
        wIdx = (wIdx + 1) % kMaxDel;
    }
    pushGR (0.0f);
}

//==============================================================================
// Formant — vokal-formantfilter (Voder-lite)
//==============================================================================
static const double kFormants[5][3] =
{
    { 730, 1090, 2440 },  // a
    { 530, 1840, 2480 },  // e
    { 270, 2290, 3010 },  // i
    { 570,  840, 2410 },  // o
    { 300,  870, 2240 },  // u
};
const char* Formant::vowelName (int v)
{
    static const char* n[] = { "A", "E", "I", "O", "U" };
    return n[juce::jlimit (0, 4, v)];
}
void Formant::prepare (double sr, int) { sampleRate = sr; reset(); }
void Formant::reset()
{
    for (auto& ch : bp) for (auto& b : ch) b.clear();
    lastKey = -1.0; grDb = 0.0f;
}
void Formant::setParams (const double* p) { for (int i = 0; i < 7; ++i) p_[i] = p[i]; }

void Formant::setBands (int vowel, double q)
{
    const double* f = kFormants[juce::jlimit (0, 4, vowel)];
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < 3; ++b)
        {
            const double w0 = 2.0 * 3.14159265358979 * juce::jmin (f[b], sampleRate * 0.45) / sampleRate;
            const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * juce::jlimit (0.5, 12.0, q));
            const double a0 = 1.0 + alpha;
            auto& bq = bp[c][(size_t) b];
            bq.b0 = alpha / a0; bq.b1 = 0.0; bq.b2 = -alpha / a0;
            bq.a1 = -2.0 * cw / a0; bq.a2 = (1.0 - alpha) / a0;
        }
    lastKey = vowel * 1000.0 + (int) p_[5] * 10.0 + q;
}

void Formant::setBands2 (int vowel, double q)
{
    const double* f = kFormants[juce::jlimit (0, 4, vowel)];
    for (int c = 0; c < 2; ++c)
        for (int b = 0; b < 3; ++b)
        {
            const double w0 = 2.0 * 3.14159265358979 * juce::jmin (f[b], sampleRate * 0.45) / sampleRate;
            const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * juce::jlimit (0.5, 12.0, q));
            const double a0 = 1.0 + alpha;
            auto& bq = bp2[c][(size_t) b];
            bq.b0 = alpha / a0; bq.b1 = 0.0; bq.b2 = -alpha / a0;
            bq.a1 = -2.0 * cw / a0; bq.a2 = (1.0 - alpha) / a0;
        }
}

void Formant::process (juce::AudioBuffer<float>& buf, int start, int n)
{
    if (bypassed.load()) return;
    const int   vowel  = (int) p_[0];
    const int   vowel2 = (int) p_[5];
    const float morph  = (float) p_[6]; // 0 = vokal 1, 1 = vokal 2
    const double q    = p_[1];
    const float drive = (float) p_[2];
    const float mix   = (float) p_[3];
    const double key = vowel * 1000.0 + vowel2 * 10.0 + q;
    if (key != lastKey) { setBands (vowel, q); setBands2 (vowel2, q); }

    const int chs = jmin (2, buf.getNumChannels());
    for (int i = 0; i < n; ++i)
    {
        for (int c = 0; c < chs; ++c)
        {
            float x = buf.getSample (c, start + i);
            const float dry = x;
            // input-drive (lett diode-aktig klipp gir vokal-karakter)
            if (drive > 0.0f)
                x = std::tanh (x * (1.0f + drive * 6.0f)) / (1.0f + drive * 2.0f);
            auto& bs = bp[(size_t) c];
            auto& bs2 = bp2[(size_t) c];
            float y = 0.0f, y2 = 0.0f;
            for (int b = 0; b < 3; ++b)
            {
                const float w = b == 0 ? 1.0f : (b == 1 ? 0.7f : 0.45f);
                y += bs[(size_t) b].run (x) * w;
                y2 += bs2[(size_t) b].run (x) * w;
            }
            y = (y * (1.0f - morph) + y2 * morph) * 1.4f;
            buf.setSample (c, start + i, dry * (1.0f - mix) + y * mix);
        }
    }
    pushGR (0.0f);
}

//==============================================================================
// Gate — rytmisk stutter
//==============================================================================
void Gate::prepare (double sr, int) { sampleRate = sr; reset(); }
void Gate::reset() { ph = 0.0f; env = 1.0f; envSm = 1.0f; grDb = 0.0f; }
void Gate::setParams (const double* p) { for (int i = 0; i < 8; ++i) p_[i] = p[i]; }

void Gate::process (juce::AudioBuffer<float>& buf, int start, int n)
{
    if (bypassed.load()) return;
    const float rateHz = (float) p_[0];
    const bool  sync   = p_[1] > 0.5;
    const int   divSel = (int) p_[2];
    const float gate   = (float) p_[3];
    const float smooth = (float) p_[4];
    const float hys    = (float) p_[6];  // hysterese (hindrer hakking nær terskelen)
    const float duckFl = (float) p_[7] * 0.08f; // ducking = ikke helt null når lukket

    static const double beatsPerCycle[] = { 4.0, 2.0, 1.0, 0.5, 2.0 / 3.0, 1.0 / 3.0 };
    double hz = rateHz;
    if (sync)
        hz = juce::jmax (0.05, bpm.load() / 60.0 / beatsPerCycle[juce::jlimit (0, 5, divSel)]);
    const float step = (float) (hz / sampleRate);
    const float cA = 1.0f - std::exp (-1.0f / (float) (juce::jmax (0.1f, smooth) * 0.001 * sampleRate));
    const float cR = 1.0f - std::exp (-1.0f / (float) (juce::jmax (0.1f, smooth) * 0.001 * sampleRate * 2.0));

    const int chs = jmin (2, buf.getNumChannels());
    for (int i = 0; i < n; ++i)
    {
        ph += step;
        if (ph >= 1.0f) ph -= 1.0f;
        // hysterese: åpne ved gate, lukk ved gate*(1 - hys/2)
        const float tgt = env > 0.5f ? (ph < gate ? 1.0f : 0.0f)
                                     : (ph < gate * (1.0f - hys * 0.5f) ? 1.0f : 0.0f);
        const float target = tgt > 0.0f ? 1.0f : duckFl; // duck-floor når lukket
        env += (target - env) * (target > env ? cA : cR);
        envSm.store (env);
        for (int c = 0; c < chs; ++c)
            buf.setSample (c, start + i, buf.getSample (c, start + i) * env);
    }
    pushGR (0.0f);
}


//==============================================================================
// Vocoder — kanal-vocoder med intern carrier.
void Vocoder::prepare (double sr, int)
{
    sampleRate = sr;
    reset();
}

void Vocoder::reset()
{
    for (auto& b : bands)
        for (auto& bb : b) { bb.ana.clear(); bb.syn.clear(); bb.env = 0.0; }
    phase = 0.0;
    rebuildBands();
}

void Vocoder::setParams (const double* p)
{
    bool bandsChanged = (int) p[0] != (int) p_[0] || p[3] != p_[3] || p[4] != p_[4];
    for (int i = 0; i < 9; ++i)
        p_[i] = p[i];
    numBands = p[0] < 0.5 ? 8 : (p[0] < 1.5 ? 16 : 32);
    loHz = 70.0 * std::pow (1000.0 / 70.0, p[3]);   // 70 Hz .. 1 kHz
    hiHz = 1000.0 * std::pow (10.0, p[4]);           // 1 kHz .. 10 kHz
    hiHz = juce::jmax (hiHz, loHz * 4.0); // hi må alltid ligge godt over lo
    attCoef = 1.0 - std::exp (-1.0 / juce::jmax (1.0, (0.001 + p[5] * 0.099) * sampleRate));
    relCoef = 1.0 - std::exp (-1.0 / juce::jmax (1.0, (0.02 + p[6] * 0.98) * sampleRate));
    if (bandsChanged)
        rebuildBands();
}

void Vocoder::rebuildBands()
{
    for (int b = 0; b < numBands; ++b)
    {
        // log-fordeling loHz..hiHz
        const double fc = loHz * std::pow (hiHz / loHz, (b + 0.5) / numBands);
        const double q = juce::jlimit (2.0, 24.0, fc / (loHz * std::pow (hiHz / loHz, 1.0 / numBands) - loHz * std::pow (hiHz / loHz, (b) / (double) numBands)));
        for (int c = 0; c < 2; ++c)
        {
            bands[b][c].ana.setBPF (fc, q, sampleRate);
            bands[b][c].syn.setBPF (fc, q * 0.7, sampleRate);
        }
    }
}

void Vocoder::process (juce::AudioBuffer<float>& buf, int start, int n)
{
    if (bypassed.load())
        return;
    const int chs = juce::jmin (2, buf.getNumChannels());
    const double freq = 440.0 * std::pow (2.0, (p_[1] - 69.0) / 12.0);
    const double dph = freq / sampleRate;
    const int wave = (int) p_[2];
    const double tilt = p_[7];
    const double noise = p_[8]; // u-stemt (unvoiced) — blander inn hvit støy i carrier

    for (int i = 0; i < n; ++i)
    {
        // carrier
        phase += dph;
        if (phase >= 1.0) phase -= 1.0;
        double car;
        if (wave == 0)      car = std::sin (2.0 * 3.14159265358979 * phase);
        else if (wave == 2) car = phase < 0.5 ? 1.0 : -1.0;
        else                car = 2.0 * phase - 1.0; // sag
        if (noise > 0.001)
        {
            rngState = rngState * 1664525u + 1013904223u;
            const double w = ((rngState >> 8) & 0xFFFF) / 32768.0 - 1.0;
            car = car * (1.0 - noise * 0.7) + w * noise * 0.7;
        }

        double outL = 0.0, outR = 0.0;
        for (int b = 0; b < numBands; ++b)
        {
            // bånd-vekt: tilt gir mer diskant
            const double bw = 1.0 + tilt * 3.0 * (b / (double) juce::jmax (1, numBands - 1));
            for (int c = 0; c < chs; ++c)
            {
                const double x = buf.getSample (c, start + i);
                const double a = bands[b][c].ana.tick (x);
                const double target = std::abs (a);
                auto& env = bands[b][c].env;
                env += (target - env) * (target > env ? attCoef : relCoef);
                const double s = bands[b][c].syn.tick (car);
                const double v = s * env * bw;
                if (c == 0) outL += v; else outR += v;
            }
        }
        const float norm = 1.0f / juce::jmax (1, numBands / 4);
        if (chs > 0) buf.setSample (0, start + i, (float) (outL * norm * 2.0));
        if (chs > 1) buf.setSample (1, start + i, (float) (outR * norm * 2.0));
    }
}


//==============================================================================
// Limiter — lookahead: les peak i lookahead-vinduet, beregn gain, påfør forsinket.
void Limiter::prepare (double sr, int)
{
    sampleRate = sr;
    reset();
}

void Limiter::reset()
{
    delayL.fill (0.0f); delayR.fill (0.0f);
    w = 0;
    gainSm = 1.0;
    setParams (p_);
}

void Limiter::setParams (const double* p)
{
    for (int i = 0; i < 4; ++i)
        p_[i] = p[i];
    laSamples = (int) juce::jlimit (1.0, (double) kMaxLa, p[2] * 0.001 * sampleRate);
    relCoef = 1.0 - std::exp (-1.0 / juce::jmax (1.0, p[1] * 0.001 * sampleRate));
}

void Limiter::process (juce::AudioBuffer<float>& buf, int start, int n)
{
    if (bypassed.load())
        return;
    const double thresh = std::pow (10.0, p_[0] / 20.0); // dB -> lin
    const int chs = juce::jmin (2, buf.getNumChannels());
    for (int i = 0; i < n; ++i)
    {
        // skriv inn i delay-linjen og finn peak i lookahead-vinduet
        float peak = 1e-9f;
        for (int c = 0; c < chs; ++c)
        {
            const int wi = (w + c * 0) % kMaxLa;
            if (c == 0) delayL[(size_t) w] = buf.getSample (0, start + i);
            else        delayR[(size_t) w] = buf.getSample (1, start + i);
        }
        const bool tp = p_[3] > 0.5; // true-peak: også estimer peaks MELLOM samples (ITU BS.1770-stil)
        for (int k = 0; k < laSamples; ++k)
        {
            const int ri = (w + k) % kMaxLa;
            const int rim = (ri + kMaxLa - 1) % kMaxLa;
            const int rip = (ri + 1) % kMaxLa;
            if (tp)
            {
                // parabolisk interpolasjon av hver sample -> fanger inter-sample peaks
                auto tpEst = [] (float ym1, float y0, float yp1) {
                    const float den = ym1 - 2.0f * y0 + yp1;
                    if (std::fabs (den) < 1e-12f) return std::fabs (y0);
                    const float pos = 0.5f * (ym1 - yp1) / den;
                    if (pos <= 0.0f || pos >= 1.0f) return std::fabs (y0);
                    return std::fabs (y0 - 0.25f * (ym1 - yp1) * pos);
                };
                peak = juce::jmax (peak, tpEst (delayL[(size_t) rim], delayL[(size_t) ri], delayL[(size_t) rip]));
                if (chs > 1)
                    peak = juce::jmax (peak, tpEst (delayR[(size_t) rim], delayR[(size_t) ri], delayR[(size_t) rip]));
            }
            else
            {
                peak = juce::jmax (peak, std::abs (delayL[(size_t) ri]));
                if (chs > 1)
                    peak = juce::jmax (peak, std::abs (delayR[(size_t) ri]));
            }
        }
        const double target = juce::jmin (1.0, thresh / peak);
        // attack = umiddelbar ned, release = myk
        gainSm += (target - gainSm) * (target < gainSm ? 1.0 : relCoef);
        const float g = (float) gainSm;
        grDb.store ((float) (20.0 * std::log10 (juce::jmax (1e-6, gainSm))));
        if (chs > 0) buf.setSample (0, start + i, delayL[(size_t) w] * g);
        if (chs > 1) buf.setSample (1, start + i, delayR[(size_t) w] * g);
        w = (w + 1) % kMaxLa;
    }
}

} // namespace tr
