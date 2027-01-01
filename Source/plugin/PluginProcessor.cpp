#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace tr {

//==============================================================================
juce::String TapeDeckVstAudioProcessor::rowName (int row)
{
    if (row == 0) return "IN";
    return "T" + juce::String (row);
}

juce::String TapeDeckVstAudioProcessor::colName (int col)
{
    if (col >= kNumDecks) return "OUT";
    return "TAPE " + juce::String (col + 1); // kolonnen = REC-inngangen til det decket
}

//==============================================================================
// K-veining (ITU-R BS.1770) for LUFS — biquad-koeffisienter fra analog prototype,
// beregnet for faktisk samplingsfrekvens (libebur128-metoden)
void TapeDeckVstAudioProcessor::designKWeight (double fs)
{
    const double pi = juce::MathConstants<double>::pi;
    // stage 1: high shelf, f0 = 1681.97 Hz, +4 dB, Q = 0.7072
    {
        const double f0 = 1681.9744509555319, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan (pi * f0 / fs);
        const double Vh = std::pow (10.0, G / 20.0);
        const double Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        for (int ch = 0; ch < 2; ++ch)
        {
            auto& b = kSt1[ch];
            b.b0 = (Vh + Vb * K / Q + K * K) / a0;
            b.b1 = 2.0 * (K * K - Vh) / a0;
            b.b2 = (Vh - Vb * K / Q + K * K) / a0;
            b.a1 = 2.0 * (K * K - 1.0) / a0;
            b.a2 = (1.0 - K / Q + K * K) / a0;
            b.z1 = b.z2 = 0.0;
        }
    }
    // stage 2: RLB highpass, f0 = 38.14 Hz, Q = 0.5003
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan (pi * f0 / fs);
        const double a0 = 1.0 + K / Q + K * K;
        for (int ch = 0; ch < 2; ++ch)
        {
            auto& b = kSt2[ch];
            b.b0 = 1.0 / a0; b.b1 = -2.0 / a0; b.b2 = 1.0 / a0;
            b.a1 = 2.0 * (K * K - 1.0) / a0;
            b.a2 = (1.0 - K / Q + K * K) / a0;
            b.z1 = b.z2 = 0.0;
        }
    }
}

void TapeDeckVstAudioProcessor::updateLufs (const juce::AudioBuffer<float>& buf, int n)
{
    const int chs = juce::jmin (2, buf.getNumChannels());
    for (int i = 0; i < n; ++i)
    {
        double e = 0.0;
        for (int c = 0; c < chs; ++c)
        {
            const double x = buf.getSample (c, i);
            const double y = kSt2[c].process (kSt1[c].process (x));
            e += y * y;
        }
        lufsAcc += e;
        lufsWin += 1.0;
    }
    // 400 ms vindu (absolutt gate -70 LUFS, som BS.1770)
    if (lufsWin >= 0.4 * procSampleRate)
    {
        const double ms = lufsAcc / lufsWin; // per kanal summeres allerede i e
        const double lufs = -0.691 + 10.0 * std::log10 (juce::jmax (1e-12, ms));
        lufsOut.store ((float) (lufs <= -70.0 ? -200.0f : lufs));
        lufsAcc = 0.0;
        lufsWin = 0.0;
    }
}

float TapeDeckVstAudioProcessor::param (const juce::String& id) const noexcept
{
    if (auto* v = apvts->getRawParameterValue (id))
        return v->load (std::memory_order_relaxed);
    return 0.0f;
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout TapeDeckVstAudioProcessor::makeLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto addF = [&layout] (juce::String id, juce::String name,
                           float lo, float hi, float def, float step = 0.0f, float skew = 1.0f)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, step, skew), def));
    };
    auto addB = [&layout] (juce::String id, juce::String name, bool def)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
    };

    for (int i = 0; i < kNumDecks; ++i)
    {
        const auto p = deckPrefix (i);
        addF (p + "loop",    "Tape length (s)",        0.5f, 30.0f, 8.0f, 0.01f);
        addF (p + "lstart",  "Loop start (0..1 of loop)", 0.0f, 1.0f, 0.0f, 0.001f); // avspillings-region
        addF (p + "lstop",   "Loop stop (0..1 of loop)",  0.0f, 1.0f, 1.0f, 0.001f);
        addB (p + "live",    "LIVE (follow host loop)", false);
        addF (p + "speed",   "Speed (varispeed)", 0.25f, 4.0f, 1.0f, 0.005f, 0.4f);
        addF (p + "flutter", "Flutter",               0.0f, 1.0f, 0.0f, 0.01f);
        addF (p + "worn",    "Worn tape",            0.0f, 1.0f, 0.0f, 0.01f);
        addF (p + "eat",     "Tape eat",         0.0f, 1.0f, 0.0f, 0.01f);
        addF (p + "sat",     "Saturation (REC)",       0.0f, 1.0f, 0.0f, 0.01f);
        addB (p + "rev",     "REV (reverse)",        false);
        addF (p + "outfader", "Deck OUT fader",      0.0f, 1.0f, 1.0f, 0.01f); // post-Neve, pre-matrise
        // mikser per deck (post-matrise, kun på master-bussen): volum + pan.
        // pan er constant-power og brukes kun ved stereo utgang (i mono er L==R,
        // så pan ville gjort at hard-panorert signal forsvant i mono-summen)
        addF (p + "vol",     "Mixer volume (deck -> master)", 0.0f, 1.5f, 1.0f, 0.01f);
        addF (p + "pan",     "Mixer pan (-1=L .. +1=R, kun stereo)", -1.0f, 1.0f, 0.0f, 0.01f);
        addB (p + "phase",   "Mixer phase invert (Ø)", false); // polaritetsvending på master-bussen
        addB (p + "rec",     "REC",                   false);
        addB (p + "play",    "PLAY (tape running)",    true); // av = båndet står stille (stopp)
        addB (p + "midi",    "MIDI pitch mode",      false);
        addF (p + "root",    "MIDI root (assumed note)", 0.0f, 127.0f, 24.0f, 1.0f);

        // Neve 1073/1081-kanalstripe per deck — samme param-rekkefølge som ProModules::Neve1073
        addF (p + "micgain",  "Neve mic gain",       0.0f, 16.0f, 0.0f, 1.0f); // default 0 dB — clean, ikke +30 dB
        addF (p + "hpf",      "Neve HPF",            0.0f, 4.0f, 0.0f, 1.0f);
        addF (p + "lowf",     "Neve low freq",       0.0f, 3.0f, 2.0f, 1.0f);
        addF (p + "lowg",     "Neve low gain (dB)", -18.0f, 18.0f, 0.0f, 0.5f);
        addF (p + "midf",     "Neve mid freq",       0.0f, 5.0f, 1.0f, 1.0f);
        addF (p + "midg",     "Neve mid gain (dB)", -18.0f, 18.0f, 0.0f, 2.0f);
        addF (p + "himode",   "Neve HF model (0=1073, 1=1081)", 0.0f, 1.0f, 0.0f, 1.0f);
        addF (p + "hif",      "Neve high freq",      0.0f, 4.0f, 1.0f, 1.0f);
        addF (p + "hig",      "Neve high gain (dB)", -18.0f, 18.0f, 0.0f, 0.5f);
        addF (p + "silk",     "Neve silk",           0.0f, 1.0f, 0.0f, 0.01f);
        addF (p + "drive",    "Neve trafo-drive",    0.0f, 1.0f, 0.0f, 0.01f); // default 0 — clean; skru opp for distortion
        addF (p + "outg",     "Neve output (dB)",   -24.0f, 24.0f, 0.0f, 0.5f);
        addB (p + "dynon",    "Neve 33609 dynamics on", false);
        addF (p + "dynthr",   "Neve dyn threshold (dB)", -60.0f, 0.0f, -30.0f, 0.5f);
        addF (p + "dynratio", "Neve dyn ratio",      1.5f, 3.0f, 2.0f, 0.1f);
        addB (p + "link",     "Neve stereo-link",    true);
    }

    // Rute-matrise: gain 0..1 per celle. Default som i DAW-en: IN -> alle REC + OUT,
    // hver deck -> OUT. Deck-til-deck starter av.
    for (int r = 0; r < kMatrixRows; ++r)
        for (int c = 0; c < kMatrixCols; ++c)
        {
            float def = 0.0f;
            if (r == 0 && c < kMatrixCols) def = 1.0f;        // IN -> REC1..4 og OUT
            else if (r > 0 && c == kNumDecks) def = 1.0f;     // deck -> OUT
            addF (mxId (r, c), "Matrix " + rowName (r) + " -> " + colName (c), 0.0f, 1.0f, def, 0.01f);
        }

    addB ("poly",     "POLY (up to 4 notes -> 4 decks)", false);
    addB ("hq_sat",   "HQ saturation (2x oversampled tape model)", true);
    addF ("xtalk",    "Crosstalk between tape decks (0..2, 1.0 = normal tape bleed)", 0.0f, 2.0f, 0.25f, 0.01f);
    addF ("tone",     "Tape tone - HF rolloff on master (0 = flat, 1 = dark tape)",  0.0f, 1.0f, 0.0f, 0.01f);
    addF ("width",    "Master stereo width (0 = mono, 1 = normal, 1.5 = wide)",      0.0f, 1.5f, 1.0f, 0.01f);
    addF ("hum",      "Mains hum level on master (50 Hz + harmonics)",                 0.0f, 1.0f, 0.0f, 0.01f);
    addF ("mgain",    "Master gain (dB)",  -60.0f, 12.0f, 0.0f, 0.5f);
    addB ("lim_on",   "Master limiter on",   true);
    addF ("lim_thr",  "Limiter threshold (dB)", -24.0f, 0.0f, -1.0f, 0.5f);
    addF ("lim_rel",  "Limiter release (ms)", 1.0f, 500.0f, 100.0f, 1.0f);
    addF ("lim_la",   "Limiter lookahead (ms)", 0.0f, 10.0f, 3.0f, 0.1f);
    addB ("lim_tp",   "Limiter true-peak",   true);

    // Master-kompressor (før limiter): på/av, terskel, ratio, knee
    addB ("mc_on",    "Master compressor on",   false);
    addF ("mc_thr",   "Comp threshold (dB)",    -60.0f, 0.0f, -24.0f, 0.5f);
    addF ("mc_ratio", "Comp ratio",              1.0f, 20.0f, 4.0f, 0.1f);
    addF ("mc_knee",  "Comp knee (dB)",          0.0f, 24.0f, 6.0f, 0.5f);
    addF ("mc_gain",  "Comp makeup gain (dB)",  -24.0f, 24.0f, 0.0f, 0.5f); // etter kompressor, før limiter
    addF ("mc_wet",   "Comp wet/dry (1 = 100% wet)", 0.0f, 1.0f, 1.0f, 0.01f);

    return layout;
}

//==============================================================================
TapeDeckVstAudioProcessor::TapeDeckVstAudioProcessor()
    : juce::AudioProcessor (BusesProperties()
                            .withInput  ("In",  juce::AudioChannelSet::stereo(), true)
                            .withOutput ("Out", juce::AudioChannelSet::stereo(), true)),
      apvts (std::make_unique<juce::AudioProcessorValueTreeState> (*this, nullptr, "PARAMS", makeLayout()))
{
    factoryState = apvts->copyState(); // "Init"-preset = fabrikk-default
}

TapeDeckVstAudioProcessor::~TapeDeckVstAudioProcessor() = default;

//==============================================================================
bool TapeDeckVstAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (out.isDisabled() || in != out)
        return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void TapeDeckVstAudioProcessor::prepareToPlay (double sr, int maxBlock)
{
    for (int i = 0; i < kNumDecks; ++i)
    {
        auto& d = decks[(size_t) i];
        d.setSampleRate (sr);
        const double len = param (deckPrefix (i) + "loop");
        d.setLoopSeconds (len);
        loopCache[(size_t) i] = len;
        recCache[(size_t) i] = paramBool (deckPrefix (i) + "rec");
        neve[(size_t) i].prepare (sr, maxBlock);
    }
    limiter.prepare (sr, maxBlock);
    mcomp.setSampleRate (sr);
    procSampleRate = sr;
    designKWeight (sr);
    lufsAcc = lufsWin = 0.0;
    lufsOut.store (-200.0f);
    toneLp1_[0] = toneLp1_[1] = toneLp2_[0] = toneLp2_[1] = 0.0;
    humPh_ = 0.0;

    inBuf.setSize (2, maxBlock);
    inBuf.clear();
    for (int i = 0; i < kNumDecks; ++i)
    {
        deckIn[(size_t) i].setSize (2, maxBlock);
        deckCh[(size_t) i].setSize (2, maxBlock);
        prevDeckCh[(size_t) i].setSize (2, maxBlock);
        deckIn[(size_t) i].clear();
        deckCh[(size_t) i].clear();
        prevDeckCh[(size_t) i].clear();
    }
    masterBuf.setSize (2, maxBlock);
    masterBuf.clear();
    dryBuf.setSize (2, maxBlock);
    dryBuf.clear();

    heldNotes.clear();
    lastNote = -1;
    deckLastNote = { -1, -1, -1, -1 };
}

void TapeDeckVstAudioProcessor::releaseResources() {}

void TapeDeckVstAudioProcessor::eraseDeck (int deck)
{
    if (deck >= 0 && deck < kNumDecks)
        decks[(size_t) deck].clear();
}

bool TapeDeckVstAudioProcessor::bounceDeck (int deck, const juce::File& file)
{
    if (deck < 0 || deck >= kNumDecks)
        return false;
    auto& d = decks[(size_t) deck];
    std::vector<float> data;
    const int n = d.copyLoopRegion (data);
    if (n < 1)
        return false;

    juce::AudioSampleBuffer buf (1, n);
    std::memcpy (buf.getWritePointer (0), data.data(), (size_t) n * sizeof (float));

    juce::WavAudioFormat wav;
    if (auto os = std::make_unique<juce::FileOutputStream> (file))
    {
        if (auto* w = wav.createWriterFor (os.release(), d.getSampleRate(), 1, 16,
                                            juce::StringPairArray(), 0))
        {
            const bool ok = w->writeFromAudioSampleBuffer (buf, 0, n);
            delete w;
            return ok;
        }
    }
    return false;
}

bool TapeDeckVstAudioProcessor::copyScope (float* dstL, float* dstR, int& w)
{
    if (! scopeLock.tryEnter())
        return false;
    for (int i = 0; i < 512; ++i)
    {
        dstL[i] = scopeL[(size_t) i];
        dstR[i] = scopeR[(size_t) i];
    }
    w = scopeW;
    scopeLock.exit();
    return true;
}

//==============================================================================
void TapeDeckVstAudioProcessor::applyDeckParams (int i, double hostLoopSec, double hostLoopPhase)
{
    auto& d = decks[(size_t) i];
    const auto p = deckPrefix (i);

    const bool live = paramBool (p + "live") && hostLoopSec > 0.0;
    const double loopLen = param (p + "loop");

    // båndlengde: i LIVE følger båndet host-loop (keep — ikke visk); ellers kutter nytt bånd ved endring
    if (live)
    {
        if (std::abs (loopCache[(size_t) i] - hostLoopSec) > 1e-6)
        {
            d.setLoopSecondsKeep (hostLoopSec);
            loopCache[(size_t) i] = hostLoopSec;
        }
        d.setLoopPhase (hostLoopPhase);
    }
    else
    {
        d.setLoopPhase (-1.0);
        if (std::abs (loopCache[(size_t) i] - loopLen) > 1e-6)
        {
            d.setLoopSeconds (loopLen);
            loopCache[(size_t) i] = loopLen;
        }
    }
    d.setLiveSync (live);
    d.setPlaying (paramBool (p + "play"));
    d.setLoopPoints (param (p + "lstart"), param (p + "lstop")); // start/stopp for avspilling

    // hastighet: i MIDI-modus overstyrer noten speed-knappen (varispeed)
    double sp = param (p + "speed");
    if (paramBool (p + "midi"))
    {
        const int root = (int) param (p + "root");
        int note = -1;
        if (paramBool ("poly") && i < (int) heldNotes.size())
            note = heldNotes[(size_t) i];                 // POLY: inntil 4 noter fordelt på decks
        else if (lastNote >= 0)
            note = lastNote;                               // monofon: alltid siste tone (latch)
        if (note < 0)
            note = deckLastNote[(size_t) i];               // fallback: denne deckens siste tone
        if (note >= 0)
        {
            sp = midiNoteToSpeed (note, root);
            deckLastNote[(size_t) i] = note;
        }
    }
    d.setSpeed (juce::jlimit (0.25, 4.0, sp));

    d.setFlutter (param (p + "flutter"));
    d.setWorn (param (p + "worn"));
    d.setEat (param (p + "eat"));
    d.setSaturation (param (p + "sat"));
    d.setHqSat (paramBool ("hq_sat"));
    d.setReverse (paramBool (p + "rev"));

    const bool rec = paramBool (p + "rec");
    if (rec != recCache[(size_t) i])
    {
        d.setRecording (rec);
        recCache[(size_t) i] = rec;
    }

    // Neve 1073/1081-kanalstripe etter båndet
    double np[16];
    np[0]  = param (p + "micgain");
    np[1]  = param (p + "hpf");
    np[2]  = param (p + "lowf");
    np[3]  = param (p + "lowg");
    np[4]  = param (p + "midf");
    np[5]  = param (p + "midg");
    np[6]  = param (p + "himode");
    np[7]  = param (p + "hif");
    np[8]  = param (p + "hig");
    np[9]  = param (p + "silk");
    np[10] = param (p + "drive");
    np[11] = param (p + "outg");
    np[12] = paramBool (p + "dynon") ? 1.0 : 0.0;
    np[13] = param (p + "dynthr");
    np[14] = param (p + "dynratio");
    np[15] = paramBool (p + "link") ? 1.0 : 0.0;
    neve[(size_t) i].setParams (np);

    // Alt på clean-default -> bit-clean bypass av Neve (ingen trafo-klipping).
    // Så snart drive/micgain/silk/dynamikk/EQ brukes, er kanalen i krets og
    // gir den ekstreme distortionen som før.
    const bool neveClean = np[0] == 0.0 && np[1] == 0.0 && np[3] == 0.0 && np[5] == 0.0
                        && np[8] == 0.0 && np[9] == 0.0 && np[10] == 0.0 && np[11] == 0.0
                        && np[12] < 0.5;
    neve[(size_t) i].setBypass (neveClean);
}

//==============================================================================
void TapeDeckVstAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nch = buffer.getNumChannels();
    if (n <= 0 || nch <= 0)
        return;

    // --- MIDI-inngang: holdte noter + siste tone (latch) ---
    for (const auto meta : midi)
    {
        const auto& msg = meta.getMessage();
        if (msg.isNoteOn() && msg.getVelocity() > 0)
        {
            const int nn = msg.getNoteNumber();
            if (std::find (heldNotes.begin(), heldNotes.end(), nn) == heldNotes.end())
            {
                heldNotes.push_back (nn);
                std::sort (heldNotes.begin(), heldNotes.end());
            }
            lastNote = nn;
        }
        else if (msg.isNoteOff() || msg.isNoteOn()) // note-on med velocity 0 = note-off
        {
            heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), msg.getNoteNumber()),
                             heldNotes.end());
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            heldNotes.clear();
        }
    }

    // --- host-loop (for LIVE-modus) ---
    double hostLoopSec = -1.0, hostLoopPhase = -1.0;
    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition(); pos.hasValue() && pos->getIsLooping())
        {
            const auto lp = pos->getLoopPoints();
            const auto bpm = pos->getBpm();
            const auto ppq = pos->getPpqPosition();
            if (lp.hasValue() && bpm.hasValue() && ppq.hasValue() && *bpm > 0.0)
            {
                const double len = lp->ppqEnd - lp->ppqStart;
                if (len > 1e-9)
                {
                    hostLoopSec = len * 60.0 / *bpm;
                    double phs = std::fmod (*ppq - lp->ppqStart, len);
                    if (phs < 0.0) phs += len;
                    hostLoopPhase = phs / len;
                }
            }
        }
    }

    for (int i = 0; i < kNumDecks; ++i)
        applyDeckParams (i, hostLoopSec, hostLoopPhase);

    // --- scratch ---
    if (inBuf.getNumSamples() < n || inBuf.getNumChannels() < 2)
        inBuf.setSize (2, n);
    inBuf.clear();
    for (int c = 0; c < 2; ++c)
        inBuf.copyFrom (c, 0, buffer, juce::jmin (c, nch - 1), 0, n);

    for (int i = 0; i < kNumDecks; ++i)
    {
        for (auto* b : { &deckIn[(size_t) i], &deckCh[(size_t) i], &prevDeckCh[(size_t) i] })
            if (b->getNumSamples() < n || b->getNumChannels() < 2)
                b->setSize (2, n);
    }
    if (masterBuf.getNumSamples() < n || masterBuf.getNumChannels() < 2)
        masterBuf.setSize (2, n);

    // --- decks: REC-mix fra matrisen (IN + andre decks fra FORRIGE blokk), prosesser, Neve ---
    for (int i = 0; i < kNumDecks; ++i)
    {
        auto& buf = deckIn[(size_t) i];
        buf.clear();

        const float gIn = param (mxId (0, i));
        if (gIn > 0.0f)
            for (int c = 0; c < 2; ++c)
                buf.addFrom (c, 0, inBuf, c, 0, n, gIn);

        for (int j = 0; j < kNumDecks; ++j) // deck-til-deck via prevDeckCh (én blokk forsinkelse — trygt mot rundgang)
        {
            if (j == i)
                continue;
            const float g = param (mxId (j + 1, i));
            if (g > 0.0f)
                for (int c = 0; c < 2; ++c)
                    buf.addFrom (c, 0, prevDeckCh[(size_t) j], c, 0, n, g);
        }

        // CROSSTALK ved REC: nabospor lekker litt inn i opptaket (fysisk bånd-bleed)
        {
            const float xt = param ("xtalk") * 0.015f; // 1.0 = ca -36 dB
            if (xt > 0.0f)
                for (int j = 0; j < kNumDecks; ++j)
                {
                    if (j == i)
                        continue;
                    for (int c = 0; c < 2; ++c)
                        buf.addFrom (c, 0, prevDeckCh[(size_t) j], c, 0, n, xt);
                }
        }

        if (recCache[(size_t) i])
        {
            decks[(size_t) i].process (buf, 0, n);        // REC: monitor ut i samme buffer
            deckCh[(size_t) i].copyFrom (0, 0, buf, 0, 0, n);
            if (deckCh[(size_t) i].getNumChannels() > 1)
                deckCh[(size_t) i].copyFrom (1, 0, buf, 1, 0, n);
        }
        else
        {
            auto& out = deckCh[(size_t) i];
            out.clear();
            decks[(size_t) i].process (out, 0, n);         // avspilling av båndsløyfen
        }

        // CROSSTALK ved avspilling: lesehodet plukker opp nabospor litt (etter båndet, før Neve)
        {
            const float xt = param ("xtalk") * 0.015f;
            if (xt > 0.0f)
                for (int j = 0; j < kNumDecks; ++j)
                {
                    if (j == i)
                        continue;
                    for (int c = 0; c < 2; ++c)
                        deckCh[(size_t) i].addFrom (c, 0, prevDeckCh[(size_t) j], c, 0, n, xt);
                }
        }

        neve[(size_t) i].process (deckCh[(size_t) i], 0, n); // Neve-kanal etter båndet

        // deck OUT-fader (post-Neve, før matrisen) — dB-taper: posisjon 0..1 -> -inf..0 dB
        const float og = faderGainDb (param (deckPrefix (i) + "outfader"));
        if (og != 1.0f)
        {
            deckCh[(size_t) i].applyGain (0, 0, n, og);
            deckCh[(size_t) i].applyGain (1, 0, n, og);
        }
    }

    // per-kanal peak per deck (post-Neve + OUT-fader) — til mikser-meter (L/R) og deck-LED
    for (int i = 0; i < kNumDecks; ++i)
    {
        const float pl = deckCh[(size_t) i].getMagnitude (0, 0, n);
        const float pr = deckCh[(size_t) i].getMagnitude (1, 0, n);
        deckPeakDbL[(size_t) i].store (pl > 0.0f ? 20.0f * std::log10 (pl) : -200.0f);
        deckPeakDbR[(size_t) i].store (pr > 0.0f ? 20.0f * std::log10 (pr) : -200.0f);
    }

    // --- master: IN + decks via matrisen, mastervolum, limiter ---
    masterBuf.clear();
    const float gInOut = param (mxId (0, kNumDecks));
    if (gInOut > 0.0f)
        for (int c = 0; c < 2; ++c)
            masterBuf.addFrom (c, 0, inBuf, c, 0, n, gInOut);
    const bool stereoOut = nch >= 2; // pan kun ved stereo utgang (se makeLayout)
    for (int j = 0; j < kNumDecks; ++j)
    {
        const float g = param (mxId (j + 1, kNumDecks));
        if (g > 0.0f)
        {
            // mikser per deck: fase (Ø) + volum + constant-power pan på master-bussen
            const float pol = paramBool (deckPrefix (j) + "phase") ? -1.0f : 1.0f;
            float gl = g * faderGainDb (param (deckPrefix (j) + "vol")) * pol; // dB-taper
            float gr = gl;
            if (stereoOut)
            {
                const float pan = param (deckPrefix (j) + "pan"); // -1..+1
                const float a = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
                gl *= std::cos (a);
                gr *= std::sin (a);
            }
            masterBuf.addFrom (0, 0, deckCh[(size_t) j], 0, 0, n, gl);
            masterBuf.addFrom (1, 0, deckCh[(size_t) j], 1, 0, n, gr);

            // post-mikser peak per kanal (etter matrise-OUT, VOL, Ø, PAN) — det mikser-meteret viser
            const float bl = deckCh[(size_t) j].getMagnitude (0, 0, n) * std::abs (gl);
            const float br = deckCh[(size_t) j].getMagnitude (1, 0, n) * std::abs (gr);
            mixerPeakDbL[(size_t) j].store (bl > 0.0f ? 20.0f * std::log10 (bl) : -200.0f);
            mixerPeakDbR[(size_t) j].store (br > 0.0f ? 20.0f * std::log10 (br) : -200.0f);
        }
        else
        {
            mixerPeakDbL[(size_t) j].store (-200.0f);
            mixerPeakDbR[(size_t) j].store (-200.0f);
        }
    }

    const float mg = juce::Decibels::decibelsToGain (param ("mgain"));
    if (mg != 1.0f)
    {
        masterBuf.applyGain (0, 0, n, mg);
        masterBuf.applyGain (1, 0, n, mg);
    }

    // master-kompressor (før limiter)
    mcomp.setParams (param ("mc_thr"), param ("mc_ratio"), paramBool ("mc_on"));
    mcomp.setKnee (param ("mc_knee"));
    if (paramBool ("mc_on"))
    {
        // tørr kopi før kompressor (for wet/dry)
        if (dryBuf.getNumSamples() < n || dryBuf.getNumChannels() < 2)
            dryBuf.setSize (2, n);
        dryBuf.copyFrom (0, 0, masterBuf, 0, 0, n);
        dryBuf.copyFrom (1, 0, masterBuf, 1, 0, n);

        mcomp.processBuffer (masterBuf);
        // makeup gain etter kompressoren (gir tilbake nivå tapt til gain-reduksjon)
        const float mk = juce::Decibels::decibelsToGain (param ("mc_gain"));
        if (mk != 1.0f)
        {
            masterBuf.applyGain (0, 0, n, mk);
            masterBuf.applyGain (1, 0, n, mk);
        }

        // wet/dry: bland inn tørt signal
        const float wet = param ("mc_wet");
        if (wet < 1.0f)
        {
            const float dry = 1.0f - wet;
            masterBuf.applyGain (0, 0, n, wet);
            masterBuf.applyGain (1, 0, n, wet);
            masterBuf.addFrom (0, 0, dryBuf, 0, 0, n, dry);
            masterBuf.addFrom (1, 0, dryBuf, 1, 0, n, dry);
        }
    }

    if (paramBool ("lim_on"))
    {
        double lp[4] = { param ("lim_thr"), param ("lim_rel"), param ("lim_la"),
                         paramBool ("lim_tp") ? 1.0 : 0.0 };
        limiter.setParams (lp);
        limiter.process (masterBuf, 0, n);
    }

    // --- master-karakter (etter limiter, før målere): WIDTH (mid/side), TONE (HF-kutt), HUM (50 Hz brum) ---
    {
        const float width = param ("width");
        if (width != 1.0f && masterBuf.getNumChannels() > 1)
        {
            for (int i = 0; i < n; ++i)
            {
                const float l = masterBuf.getSample (0, i), r = masterBuf.getSample (1, i);
                const float m = 0.5f * (l + r), s = 0.5f * (l - r);
                masterBuf.setSample (0, i, m + s * width);
                masterBuf.setSample (1, i, m - s * width);
            }
        }
        const float tone = param ("tone");
        if (tone > 0.0f)
        {
            // 2-polet lavpass, cutoff ~20 kHz -> ~3 kHz ved tone=1
            const double cut = juce::jmax (3000.0, 20000.0 * std::pow (0.15, (double) tone));
            const double a = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * cut / getSampleRate());
            const int chs = juce::jmin (2, masterBuf.getNumChannels());
            for (int c = 0; c < chs; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const double x = masterBuf.getSample (c, i);
                    toneLp1_[c] += a * (x - toneLp1_[c]);
                    toneLp2_[c] += a * (toneLp1_[c] - toneLp2_[c]);
                    masterBuf.setSample (c, i, (float) toneLp2_[c]);
                }
        }
        const float hum = param ("hum");
        if (hum > 0.0f)
        {
            const double sr = getSampleRate();
            const double amp = hum * 0.012;
            for (int i = 0; i < n; ++i)
            {
                humPh_ += juce::MathConstants<double>::twoPi * 50.0 / sr;
                if (humPh_ > juce::MathConstants<double>::twoPi)
                    humPh_ -= juce::MathConstants<double>::twoPi;
                const double h = amp * (std::sin (humPh_)
                                        + 0.5 * std::sin (2.0 * humPh_)
                                        + 0.25 * std::sin (3.0 * humPh_));
                for (int c = 0; c < masterBuf.getNumChannels(); ++c)
                    masterBuf.setSample (c, i, masterBuf.getSample (c, i) + (float) h);
            }
        }
    }

    // goniometer: dekimer L/R (hver 4. sample) inn i ringbuffer — ikke-blokkerende
    if (scopeLock.tryEnter())
    {
        for (int i = 0; i < n; i += 4)
        {
            scopeL[(size_t) scopeW] = masterBuf.getSample (0, i);
            scopeR[(size_t) scopeW] = masterBuf.getNumChannels() > 1 ? masterBuf.getSample (1, i)
                                                                      : masterBuf.getSample (0, i);
            scopeW = (scopeW + 1) & 511;
        }
        scopeLock.exit();
    }

    for (int c = 0; c < nch; ++c)
        buffer.copyFrom (c, 0, masterBuf, juce::jmin (c, masterBuf.getNumChannels() - 1), 0, n);

    // målere: master peak per kanal + GR fra kompressor/limiter (etter limiter)
    const float peakL = masterBuf.getMagnitude (0, 0, n);
    const float peakR = masterBuf.getNumChannels() > 1 ? masterBuf.getMagnitude (1, 0, n) : peakL;
    const float peak = juce::jmax (peakL, peakR);
    masterPeakDbL.store (peakL > 0.0f ? 20.0f * std::log10 (peakL) : -200.0f);
    masterPeakDbR.store (peakR > 0.0f ? 20.0f * std::log10 (peakR) : -200.0f);
    updateLufs (masterBuf, n); // LUFS på master-ut (etter limiter)
    masterPeakDb.store (peak > 0.0f ? 20.0f * std::log10 (peak) : -200.0f);
    if (peak >= 1.0f)
        masterClip.store (true);
    compGrDb.store (juce::jmax (0.0f, -mcomp.currentGainDb()));
    limGrDb.store (juce::jmax (0.0f, -limiter.grNow())); // grNow() er negativ dB (gain) — neger til GR

    // neste blokk: deck-utganger (post-Neve) kan routes til andre decks REC
    for (int i = 0; i < kNumDecks; ++i)
    {
        prevDeckCh[(size_t) i].copyFrom (0, 0, deckCh[(size_t) i], 0, 0, n);
        prevDeckCh[(size_t) i].copyFrom (1, 0, deckCh[(size_t) i], 1, 0, n);
    }
}

//==============================================================================
juce::AudioProcessorEditor* TapeDeckVstAudioProcessor::createEditor()
{
    return new TapeDeckVstEditor (*this);
}

void TapeDeckVstAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts->copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void TapeDeckVstAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        apvts->replaceState (juce::ValueTree::fromXml (*xml));
}

} // namespace tr

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new tr::TapeDeckVstAudioProcessor();
}
