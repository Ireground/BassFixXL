#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

static constexpr double kLookaheadMs = 50.0;
static constexpr double kPreRollMs   = 15.0;   // corrections start this much before the analysed moment
static constexpr double kAudioHold   = 0.18;   // audio pitch: keep the last note this long after it disappears
static constexpr double kMidiHold    = 0.40;   // MIDI: keep the note through its release tail
static constexpr double kMidiTimeout = 4.0;    // Auto source: use MIDI if a note arrived in the last 4 s

//==============================================================================
static juce::NormalisableRange<float> hzRange (float lo, float hi)
{
    juce::NormalisableRange<float> r (lo, hi,
        [] (float a, float b, float v) { return a * std::pow (b / a, v); },
        [] (float a, float b, float x) { return std::log (x / a) / std::log (b / a); });
    r.interval = 0.0f;
    return r;
}

static juce::String hzToNoteText (float hz, int)
{
    const int midi = (int) std::lround (bxl::hzToMidi (hz));
    return juce::String (bxl::noteName (midi)) + juce::String (midi / 12 - 1) + "  " + juce::String (hz, hz < 100 ? 1 : 0) + " Hz";
}

static juce::String hzText (float hz, int) { return juce::String (hz, hz < 100 ? 1 : 0) + " Hz"; }

APVTS::ParameterLayout BassFixXLProcessor::createLayout()
{
    using namespace juce;
    APVTS::ParameterLayout l;
    auto noteAttr = AudioParameterFloatAttributes().withStringFromValueFunction (hzToNoteText)
                                                   .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue(); });
    auto hzAttr = AudioParameterFloatAttributes().withStringFromValueFunction (hzText)
                                                 .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue(); });
    auto db  = AudioParameterFloatAttributes().withLabel ("dB");
    auto pct = AudioParameterFloatAttributes().withLabel ("%");
    auto st  = AudioParameterFloatAttributes().withLabel ("st");
    auto ms  = AudioParameterFloatAttributes().withLabel ("ms");
    auto F = [&] (const char* id, const char* name, NormalisableRange<float> r, float def, AudioParameterFloatAttributes a)
    { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, a)); };
    auto B = [&] (const char* id, const char* name, bool def)
    { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto C = [&] (const char* id, const char* name, StringArray items, int def)
    { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };

    // pitch
    C ("src", "Pitch Source", { "Auto", "MIDI", "Audio" }, 0);
    F ("bend", "Bend Range", NormalisableRange<float> (0.0f, 24.0f, 1.0f), 2.0f, st);

    // quick (the static curve from BassFix)
    B ("qOn", "Quick On", false);
    F ("boomNote",  "Boom Below", hzRange (30.0f, 160.0f), 55.0f, noteAttr);
    F ("boomDepth", "Boom Cut",   NormalisableRange<float> (0.0f, 18.0f, 0.1f), 6.0f, db);
    F ("bodyNote",  "Body Above", hzRange (50.0f, 400.0f), 98.0f, noteAttr);
    F ("bodyDepth", "Body Boost", NormalisableRange<float> (0.0f, 18.0f, 0.1f), 6.0f, db);
    F ("range",     "Quick Range", NormalisableRange<float> (1.0f, 24.0f, 0.1f), 12.0f, st);

    // level (dynamic, per note)
    B ("lvOn", "Level On", true);
    C ("lvMode", "Level Mode", { "Follow", "Learned" }, 0);
    F ("lvAmount",   "Level Amount", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 80.0f, pct);
    F ("lvMaxBoost", "Max Boost",    NormalisableRange<float> (0.0f, 18.0f, 0.1f), 6.0f, db);
    F ("lvMaxCut",   "Max Cut",      NormalisableRange<float> (0.0f, 18.0f, 0.1f), 9.0f, db);
    F ("speed",      "Speed",        NormalisableRange<float> (5.0f, 500.0f, 0.1f, 0.4f), 40.0f, ms);
    F ("lvGate",     "Gate",         NormalisableRange<float> (-80.0f, -20.0f, 0.1f), -50.0f, db);
    F ("focus",      "Focus",        NormalisableRange<float> (0.3f, 4.0f, 0.01f, 0.5f), 1.2f,
       AudioParameterFloatAttributes().withLabel ("Q"));

    // sub layer
    B ("subOn", "Sub On", false);
    C ("subOct",  "Sub Octave", { "-1 Oct", "-2 Oct" }, 0);
    C ("subWave", "Sub Wave",   { "Sine", "Triangle" }, 0);
    F ("subLevel",  "Sub Level",  NormalisableRange<float> (0.0f, 200.0f, 0.1f), 50.0f, pct);
    F ("subAbove",  "Sub Above",  hzRange (30.0f, 250.0f), 65.0f, noteAttr);
    F ("subRange",  "Sub Fade",   NormalisableRange<float> (1.0f, 24.0f, 0.1f), 7.0f, st);
    F ("subLowest", "Sub Lowest", hzRange (16.0f, 60.0f), 28.0f, hzAttr);

    // harmonics (generated from the note, for small speakers)
    B ("hOn", "Harmonics On", false);
    F ("hAmount",   "Harmonics",  NormalisableRange<float> (0.0f, 100.0f, 0.1f), 35.0f, pct);
    F ("hTone",     "Harm Tone",  NormalisableRange<float> (0.0f, 100.0f, 0.1f), 40.0f, pct);
    F ("hLowFocus", "Low Focus",  NormalisableRange<float> (0.0f, 100.0f, 0.1f), 60.0f, pct);

    // grit (real saturation)
    B ("gOn", "Grit On", false);
    F ("gDrive",  "Drive",   NormalisableRange<float> (0.0f, 24.0f, 0.1f), 6.0f, db);
    F ("gWarmth", "Warmth",  NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f, pct);
    F ("gMix",    "Grit Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 40.0f, pct);
    C ("osLive",   "Oversampling Live",   { "Off", "2x", "4x", "8x" }, 1);
    C ("osRender", "Oversampling Render", { "Off", "2x", "4x", "8x" }, 3);

    // output
    B ("monoOn", "Mono Below On", false);
    F ("monoFreq", "Mono Below", hzRange (40.0f, 300.0f), 120.0f, hzAttr);
    F ("mix", "Mix",    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, pct);
    F ("out", "Output", NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f, db);
    B ("autoGain",  "Auto Gain", false);
    B ("lookahead", "Lookahead", true);
    B ("delta",     "Delta Listen", false);
    return l;
}

BassFixXLProcessor::BassFixXLProcessor()
    : AudioProcessor (BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int i = 0; i < bxl::kNumNotes; ++i)
    {
        drawn[(size_t) i] = 0.0f; learned[(size_t) i] = 0.0f; learnedHits[(size_t) i] = 0;
        liveNoteDb[(size_t) i] = 0.0f; liveNoteAge[(size_t) i] = 100.0f;
    }
}

bool BassFixXLProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

bxl::CurveParams BassFixXLProcessor::getCurveParams() const
{
    bxl::CurveParams p;
    p.boomNote  = pf ("boomNote");
    p.boomDepth = pf ("boomDepth");
    p.bodyNote  = pf ("bodyNote");
    p.bodyDepth = pf ("bodyDepth");
    p.rangeSt   = pf ("range");
    return p;
}

void BassFixXLProcessor::clearLearned()
{
    learning = false;
    for (int i = 0; i < bxl::kNumNotes; ++i) { learned[(size_t) i] = 0.0f; learnedHits[(size_t) i] = 0; }
    hasLearned = false;
    learnNotesSeen = 0;
}

void BassFixXLProcessor::clearDrawn()
{
    for (auto& d : drawn) d = 0.0f;
}

//==============================================================================
void BassFixXLProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    blockMax = std::max (1, samplesPerBlock);
    tracker.prepare (sr);
    lookaheadSamples = (int) std::lround (kLookaheadMs * 0.001 * sr);
    grit.prepare (sr, blockMax, 2);
    dryBuf.setSize (2, blockMax, false, true, true);

    for (auto& c : ch)
    {
        c.eq.reset();
        c.delay.assign ((size_t) std::max (1, lookaheadSamples), 0.0f);
        c.delayPos = 0;
        c.dryDelay.assign ((size_t) std::max (1, grit.getLatency()), 0.0f);
        c.dryPos = 0;
    }
    anaBand1.reset(); anaBand2.reset(); anaLow.reset();
    anaLow.setLowpass (sr, std::min (1000.0, sr * 0.45), 0.7071);
    anaBand1.setBand (sr, 60.0, 2.5); anaBand2.setBand (sr, 60.0, 2.5);
    harmBand1.reset(); harmBand2.reset(); harmHp1.reset(); harmHp2.reset();
    monoHp1.reset(); monoHp2.reset(); monoFreqSet = -1;
    fundMs = lowMs = 0;
    envA = 1.0 - std::exp (-1.0 / (0.025 * sr));
    harmEnv = 0; subPhase = 0; subAmpSm = harmAmtSm = bellDbSm = 0; fSm = 60;
    heldNotes.clear(); heldNotes.reserve (128);
    bend = 0; lastMidiTime = 1.0e9; lastMidiPitch = 0;
    heldPitch = smoothPitch = 0; silentTime = 1.0;
    lastNotePitch = noteAge = 0;
    refValid = false; refDb = 0; refTime = 0; levelSm = quickSm = 0;
    wasLearning = false;

    ring.assign (2048, Ctrl());
    ringW = 0;
    cur = Ctrl();
    controlCounter = 0;

    glidesFresh = true;
    autoDry = autoWet = 1e-9; autoGainSm = 1.0;

    lastLookahead = pf ("lookahead") > 0.5f;
    ctrlDelay = lastLookahead ? (int) std::lround ((kLookaheadMs - kPreRollMs) * 0.001 * sr / kCtl) : 0;
    setLatencySamples ((lastLookahead ? lookaheadSamples : 0) + grit.getLatency());
}

//==============================================================================
void BassFixXLProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        const int n = m.getNoteNumber();
        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), n), heldNotes.end());
        heldNotes.push_back (n);
        lastMidiTime = 0;
    }
    else if (m.isNoteOff())
    {
        const int n = m.getNoteNumber();
        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), n), heldNotes.end());
        lastMidiTime = 0;
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        heldNotes.clear();
    }
    else if (m.isPitchWheel())
    {
        bend = (m.getPitchWheelValue() - 8192) / 8192.0 * pf ("bend");
    }
}

double BassFixXLProcessor::midiPitch() const
{
    if (heldNotes.empty()) return 0;
    return bxl::midiToHz (heldNotes.back() + bend);   // mono, last note wins
}

void BassFixXLProcessor::finishLearning()
{
    // a note counts once it has been heard for a moment
    constexpr double minTicks = 8;
    double sum = 0; int valid = 0;
    std::array<double, bxl::kNumNotes> ratio {};
    std::array<bool, bxl::kNumNotes> ok {};
    for (int i = 0; i < bxl::kNumNotes; ++i)
    {
        ok[(size_t) i] = learnCnt[(size_t) i] >= minTicks;
        if (ok[(size_t) i]) { ratio[(size_t) i] = learnSum[(size_t) i] / learnCnt[(size_t) i]; sum += ratio[(size_t) i]; ++valid; }
    }
    if (valid == 0) return;   // nothing heard: keep what was there
    const double mean = sum / valid;

    std::array<double, bxl::kNumNotes> corr {};
    for (int i = 0; i < bxl::kNumNotes; ++i)
        if (ok[(size_t) i]) corr[(size_t) i] = std::clamp (mean - ratio[(size_t) i], -18.0, 18.0);

    // fill the notes that were not played: straight line between the nearest learned notes
    for (int i = 0; i < bxl::kNumNotes; ++i)
    {
        if (ok[(size_t) i]) continue;
        int lo = i - 1, hi = i + 1;
        while (lo >= 0 && ! ok[(size_t) lo]) --lo;
        while (hi < bxl::kNumNotes && ! ok[(size_t) hi]) ++hi;
        if (lo < 0) corr[(size_t) i] = corr[(size_t) hi];
        else if (hi >= bxl::kNumNotes) corr[(size_t) i] = corr[(size_t) lo];
        else corr[(size_t) i] = corr[(size_t) lo] + (corr[(size_t) hi] - corr[(size_t) lo]) * (i - lo) / (double) (hi - lo);
    }
    for (int i = 0; i < bxl::kNumNotes; ++i)
    {
        learned[(size_t) i] = (float) corr[(size_t) i];
        learnedHits[(size_t) i] = ok[(size_t) i] ? (int) learnCnt[(size_t) i] : 0;
    }
    hasLearned = true;
}

//==============================================================================
// Runs every 16 samples on the undelayed input: finds the note, measures it,
// works out every correction, then hands the result to the (delayed) audio path.
void BassFixXLProcessor::control (int numSamples)
{
    const double dt = numSamples / sr;
    lastMidiTime += dt;

    const int src = (int) pf ("src");
    const bool useMidi = src == 1 || (src == 0 && lastMidiTime < kMidiTimeout);
    double hold = kAudioHold;
    int source = 0;

    if (useMidi)
    {
        hold = kMidiHold;
        if (! heldNotes.empty())
        {
            heldPitch = smoothPitch = midiPitch();
            silentTime = 0;
        }
        else silentTime += dt;
        source = 1;
        tracker.takeNewResult();
    }
    else
    {
        if (tracker.takeNewResult())
        {
            const double p = tracker.getPitch();
            if (p > 0 && tracker.getConfidence() > 0.55)
            {
                if (smoothPitch <= 0 || std::abs (12.0 * std::log2 (p / smoothPitch)) > 1.0)
                    smoothPitch = p;
                heldPitch = p;
                silentTime = 0;
            }
        }
        silentTime += dt;
        if (heldPitch > 0 && smoothPitch > 0)
        {
            const double a = 1.0 - std::exp (-dt / 0.012);
            smoothPitch = std::exp (std::log (smoothPitch) + a * (std::log (heldPitch) - std::log (smoothPitch)));
        }
        source = 2;
    }

    const bool active = smoothPitch > 0 && silentTime < hold;
    const double f0 = active ? smoothPitch : 0.0;

    // how long the current note has been playing (measurements settle after ~30 ms)
    if (f0 > 0 && lastNotePitch > 0 && std::abs (12.0 * std::log2 (f0 / lastNotePitch)) < 0.5) noteAge += dt;
    else noteAge = 0;
    lastNotePitch = f0;

    if (f0 > 0)
    {
        anaBand1.setBand (sr, f0, 2.5);
        anaBand2.setBand (sr, f0, 2.5);
    }

    const double lowDb = 10.0 * std::log10 (lowMs + 1e-20);
    const bool gateOpen = lowDb > pf ("lvGate");
    // fundamental vs the rest of the bass (its harmonics): moves 1:1 with the fundamental.
    // A pure sine has no "rest": the floor keeps that case calm (all notes read the same).
    const double restMs = std::max (lowMs - fundMs, lowMs * 0.01);
    const double ratioDb = 10.0 * std::log10 ((fundMs + 1e-20) / (restMs + 1e-20));
    const double noteMidi = f0 > 0 ? bxl::hzToMidi (f0) : 0.0;

    // ---- Quick (static curve)
    const double quickTarget = (pf ("qOn") > 0.5f && f0 > 0) ? bxl::correctionDb (f0, getCurveParams()) : 0.0;

    // ---- Level (Follow / Learned + Draw)
    const bool lvOn = pf ("lvOn") > 0.5f;
    const bool useLearned = (int) pf ("lvMode") == 1 && hasLearned.load();
    double levelTarget = 0;
    if (lvOn && f0 > 0 && gateOpen)
    {
        const double drawnDb = bxl::noteTableAt (noteMidi, [this] (int i) { return (double) drawn[(size_t) i].load(); });
        double corr;
        if (useLearned)
        {
            corr = bxl::noteTableAt (noteMidi, [this] (int i) { return (double) learned[(size_t) i].load(); });
        }
        else
        {
            if (noteAge > 0.03)
            {
                // The reference starts as a plain average of everything heard so far, and becomes a
                // 4 s moving average once it has 4 s of material. The first moments of a note count
                // little, because the measurement is still settling then: taking the reference from
                // them made Level cut far too much for the first ~10 s of playback or of a render.
                double a = 1.0 - std::exp (-dt / 4.0);
                if (refTime < 4.0)
                {
                    const double w = 0.001 + bxl::smooth01 ((noteAge - 0.03) / 0.09);
                    refTime += w * dt;
                    a = w * dt / refTime;
                }
                refDb += a * (ratioDb - refDb);
                refValid = true;
            }
            corr = refValid && noteAge > 0.015 ? refDb - ratioDb : 0.0;
        }
        levelTarget = std::clamp ((pf ("lvAmount") * 0.01) * (corr + drawnDb), -(double) pf ("lvMaxCut"), (double) pf ("lvMaxBoost"));
    }

    // ---- Learn
    const bool isLearning = learning.load();
    if (isLearning && ! wasLearning) { learnSum.fill (0); learnCnt.fill (0); learnNotesSeen = 0; }
    if (isLearning && f0 > 0 && gateOpen && noteAge > 0.05)
    {
        const int idx = (int) std::lround (noteMidi) - bxl::kLowNote;
        if (idx >= 0 && idx < bxl::kNumNotes)
        {
            learnSum[(size_t) idx] += ratioDb;
            learnCnt[(size_t) idx] += 1;
            if ((int) learnCnt[(size_t) idx] == 8) learnNotesSeen = learnNotesSeen.load() + 1;
        }
    }
    if (wasLearning && ! isLearning) finishLearning();
    wasLearning = isLearning;

    // ---- smoothing: cuts move at Speed, boosts take twice as long (no pumping)
    {
        const double tc = std::max (0.002, pf ("speed") * 0.001);
        auto step = [&] (double& v, double target)
        {
            const double t = target > v ? tc * 2.0 : tc;
            v += (1.0 - std::exp (-dt / t)) * (target - v);
        };
        step (levelSm, levelTarget);
        step (quickSm, quickTarget);
    }
    const double bell = std::clamp (quickSm + levelSm, -24.0, 24.0);

    // ---- Sub layer
    double subAmp = 0, subHz = 0;
    if (pf ("subOn") > 0.5f && f0 > 0)
    {
        subHz = f0 / ((int) pf ("subOct") == 0 ? 2.0 : 4.0);
        const double w = bxl::subWeight (f0, pf ("subAbove"), pf ("subRange"), subHz, pf ("subLowest"));
        subAmp = (pf ("subLevel") * 0.01) * w * std::sqrt (lowMs) * 1.41421356;
    }

    // ---- Harmonics
    double harmAmt = 0;
    if (pf ("hOn") > 0.5f && f0 > 0)
        harmAmt = (pf ("hAmount") * 0.01) * bxl::harmWeight (f0, pf ("hLowFocus") * 0.01);

    // ---- hand over to the delayed audio path
    const int rs = (int) ring.size();
    ring[(size_t) ringW] = { (float) f0, (float) bell, (float) subAmp, (float) subHz, (float) harmAmt,
                             (float) noteMidi, (float) levelSm, (float) quickSm };
    cur = ring[(size_t) ((ringW - ctrlDelay + rs) % rs)];
    ringW = (ringW + 1) % rs;

    if (cur.f0 > 0) fSm = cur.f0;
    const double q = std::exp (focusGl.next (std::log ((double) pf ("focus")), 1.0 - std::exp (-dt / 0.012)));
    for (auto& c : ch) c.eq.setBell (sr, fSm, q, cur.bellDb);
    harmBand1.setBand (sr, fSm, 2.5);
    harmBand2.setBand (sr, fSm, 2.5);
    harmHp1.setBand (sr, fSm * 1.5, 0.7071);
    harmHp2.setBand (sr, fSm * 1.5, 0.7071);

    // ---- GUI
    for (auto& a : liveNoteAge) a = a.load() + (float) dt;
    if (cur.f0 > 0)
    {
        const int idx = (int) std::lround (cur.noteMidi) - bxl::kLowNote;
        if (idx >= 0 && idx < bxl::kNumNotes) { liveNoteDb[(size_t) idx] = cur.levelDb; liveNoteAge[(size_t) idx] = 0.0f; }
    }
    uiPitch = cur.f0;
    uiBellDb = cur.bellDb;
    uiLevelDb = cur.levelDb;
    uiQuickDb = cur.quickDb;
    uiSource = cur.f0 > 0 ? source : 0;
    uiIn = (float) lowDb;
}

//==============================================================================
void BassFixXLProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = std::min (2, getTotalNumInputChannels());
    const int n = buffer.getNumSamples();
    for (int c = numCh; c < getTotalNumOutputChannels(); ++c) buffer.clear (c, 0, n);
    if (numCh == 0 || n == 0) return;

    if (n > blockMax)
    {
        // host sent a bigger block than announced: grow the buffers (rare)
        blockMax = n;
        grit.prepare (sr, blockMax, 2);
        dryBuf.setSize (2, blockMax, false, true, true);
        for (auto& c : ch) { c.dryDelay.assign ((size_t) std::max (1, grit.getLatency()), 0.0f); c.dryPos = 0; }
    }

    const bool lookahead = pf ("lookahead") > 0.5f;
    if (lookahead != lastLookahead)
    {
        lastLookahead = lookahead;
        ctrlDelay = lookahead ? (int) std::lround ((kLookaheadMs - kPreRollMs) * 0.001 * sr / kCtl) : 0;
        setLatencySamples ((lookahead ? lookaheadSamples : 0) + grit.getLatency());
    }

    const int wave = (int) pf ("subWave");
    const float  outTarget  = juce::Decibels::decibelsToGain (pf ("out"));
    const float  mixTarget  = pf ("mix") * 0.01f;
    const double toneTarget = pf ("hTone") * 0.01;
    if (glidesFresh)
    {
        glidesFresh = false;
        outGl.snap (outTarget); mixGl.snap (mixTarget); toneGl.snap (toneTarget);
        focusGl.snap (std::log ((double) pf ("focus")));
    }
    const double glideA = 1.0 - std::exp (-1.0 / (0.012 * sr));
    double hw[4];
    bxl::harmonicWeights (toneGl.v, hw);
    const double ampA  = 1.0 - std::exp (-1.0 / (0.004 * sr));
    const double envAt = 1.0 - std::exp (-1.0 / (0.001 * sr));
    const double envRl = 1.0 - std::exp (-1.0 / (0.030 * sr));
    const double twoPi = 2.0 * bxl::kPi;

    float* data[2] = { buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : buffer.getWritePointer (0) };
    auto midiIt = midi.cbegin();

    for (int i = 0; i < n; ++i)
    {
        while (midiIt != midi.cend() && (*midiIt).samplePosition <= i)
        {
            handleMidi ((*midiIt).getMessage());
            ++midiIt;
        }

        // ---- analysis on the undelayed input
        double mono = data[0][i];
        if (numCh > 1) mono = 0.5 * (mono + data[1][i]);
        tracker.push (mono);
        {
            const double fb = anaBand2.band (anaBand1.band (mono) * anaBand1.k) * anaBand2.k;
            fundMs += envA * (fb * fb - fundMs);
            const double lo = anaLow.tick (mono);
            lowMs += envA * (lo * lo - lowMs);
        }

        if (++controlCounter >= kCtl) { controlCounter = 0; control (kCtl); }

        // ---- delayed audio path
        double delayed[2] = { 0, 0 };
        for (int c = 0; c < numCh; ++c)
        {
            auto& s = ch[(size_t) c];
            float in = data[c][i];
            if (lookahead && lookaheadSamples > 0)
            {
                const float d = s.delay[(size_t) s.delayPos];
                s.delay[(size_t) s.delayPos] = in;
                s.delayPos = (s.delayPos + 1) % (int) s.delay.size();
                in = d;
            }
            delayed[c] = in;
        }
        const double dm = numCh > 1 ? 0.5 * (delayed[0] + delayed[1]) : delayed[0];

        subAmpSm  += ampA * (cur.subAmp - subAmpSm);
        harmAmtSm += ampA * (cur.harmAmt - harmAmtSm);

        double gen = 0;

        if (! toneGl.settled (toneTarget)) bxl::harmonicWeights (toneGl.next (toneTarget, glideA), hw);

        // harmonics: exact 2nd-5th harmonics of the real fundamental (phase-locked)
        {
            const double hb = harmBand2.band (harmBand1.band (dm) * harmBand1.k) * harmBand2.k;
            const double a = std::abs (hb);
            harmEnv += (a > harmEnv ? envAt : envRl) * (a - harmEnv);
            double h = 0;
            if (harmAmtSm > 1e-5)
            {
                const double x = std::clamp (hb / (harmEnv + 1e-9), -1.0, 1.0);
                h = (hw[0] * bxl::cheb2 (x) + hw[1] * bxl::cheb3 (x) + hw[2] * bxl::cheb4 (x) + hw[3] * bxl::cheb5 (x)) * harmEnv;
            }
            h = harmHp2.high (harmHp1.high (h));
            gen += harmAmtSm * 1.2 * h;
        }

        // sub layer
        if (subAmpSm > 1e-6 && cur.subHz > 0)
        {
            subPhase += cur.subHz / sr;
            subPhase -= std::floor (subPhase);
            double s;
            if (wave == 0) s = std::sin (twoPi * subPhase);
            else
            {
                // band-limited triangle (odd harmonics, nothing near Nyquist)
                s = 0;
                const double lim = std::min (3000.0, sr * 0.45);
                double sign = 1;
                for (int k = 1; k <= 15 && k * cur.subHz < lim; k += 2, sign = -sign)
                    s += sign * std::sin (twoPi * k * subPhase) / (double) (k * k);
                s *= 8.0 / (bxl::kPi * bxl::kPi);
            }
            gen += subAmpSm * s;
        }

        for (int c = 0; c < numCh; ++c)
        {
            dryBuf.setSample (c, i, (float) delayed[c]);
            data[c][i] = (float) (ch[(size_t) c].eq.bell (delayed[c]) + gen);
        }
    }

    // ---- Grit (always delays by its fixed latency)
    {
        const int factor = (int) (isNonRealtime() ? pf ("osRender") : pf ("osLive"));
        grit.process (buffer, n, pf ("gOn") > 0.5f, factor, pf ("gDrive"), pf ("gWarmth") * 0.01f, pf ("gMix") * 0.01f);
    }

    // ---- dry path delayed to match, mono below, auto gain, mix, output
    const int gl = grit.getLatency();
    const bool monoOn = pf ("monoOn") > 0.5f && numCh > 1;
    if (monoOn && std::abs (monoFreqSet - pf ("monoFreq")) > 0.01)
    {
        monoFreqSet = pf ("monoFreq");
        monoHp1.setHighpass (sr, monoFreqSet, 0.7071);
        monoHp2.setHighpass (sr, monoFreqSet, 0.7071);
    }
    const bool autoGain = pf ("autoGain") > 0.5f;
    const bool delta = pf ("delta") > 0.5f;
    const double agA = 1.0 - std::exp (-1.0 / (1.5 * sr));
    const double agS = 1.0 - std::exp (-1.0 / (0.3 * sr));
    float pk[2] = { 0, 0 };

    for (int i = 0; i < n; ++i)
    {
        double dry[2], wet[2];
        for (int c = 0; c < numCh; ++c)
        {
            auto& s = ch[(size_t) c];
            float d = dryBuf.getSample (c, i);
            if (gl > 0)
            {
                const float o = s.dryDelay[(size_t) s.dryPos];
                s.dryDelay[(size_t) s.dryPos] = d;
                s.dryPos = (s.dryPos + 1) % gl;
                d = o;
            }
            dry[c] = d;
            wet[c] = data[c][i];
        }

        if (monoOn)
        {
            const double m = 0.5 * (wet[0] + wet[1]);
            const double sd = monoHp2.tick (monoHp1.tick (0.5 * (wet[0] - wet[1])));
            wet[0] = m + sd; wet[1] = m - sd;
        }

        if (autoGain)
        {
            double de = 0, we = 0;
            for (int c = 0; c < numCh; ++c) { de += dry[c] * dry[c]; we += wet[c] * wet[c]; }
            autoDry += agA * (de - autoDry);
            autoWet += agA * (we - autoWet);
            double target = autoDry > 1e-7 ? std::sqrt (autoDry / std::max (autoWet, 1e-12)) : autoGainSm;
            target = std::clamp (target, 0.25, 4.0);
            autoGainSm += agS * (target - autoGainSm);
        }
        else autoGainSm += agS * (1.0 - autoGainSm);

        const double outG = outGl.next (outTarget, glideA);
        const double mixG = mixGl.next (mixTarget, glideA);
        for (int c = 0; c < numCh; ++c)
        {
            const double w = wet[c] * autoGainSm;
            const double mixed = dry[c] + mixG * (w - dry[c]);
            const double o = (delta ? mixed - dry[c] : mixed) * outG;
            data[c][i] = (float) o;
            pk[c] = std::max (pk[c], (float) std::abs (o));
        }
    }
    if (numCh == 1) pk[1] = pk[0];
    uiOutL = std::max (pk[0], uiOutL.load());
    uiOutR = std::max (pk[1], uiOutR.load());
    uiSubAmt = (float) subAmpSm;
    uiHarmAmt = (float) harmAmtSm;
    uiAutoGainDb = (float) juce::Decibels::gainToDecibels (autoGainSm);
}

//==============================================================================
juce::AudioProcessorEditor* BassFixXLProcessor::createEditor()
{
    return new BassFixXLEditor (*this);
}

static juce::String tableToString (const std::array<std::atomic<float>, bxl::kNumNotes>& t)
{
    juce::StringArray s;
    for (auto& v : t) s.add (juce::String (v.load(), 3));
    return s.joinIntoString (" ");
}

static void stringToTable (const juce::String& str, std::array<std::atomic<float>, bxl::kNumNotes>& t)
{
    juce::StringArray s; s.addTokens (str, " ", "");
    for (int i = 0; i < bxl::kNumNotes; ++i) t[(size_t) i] = i < s.size() ? s[i].getFloatValue() : 0.0f;
}

static juce::ValueTree makeState (BassFixXLProcessor& p)
{
    auto state = p.apvts.copyState();
    state.setProperty ("drawn", tableToString (p.drawn), nullptr);
    state.setProperty ("learned", tableToString (p.learned), nullptr);
    juce::StringArray hits;
    for (auto& h : p.learnedHits) hits.add (juce::String (h.load()));
    state.setProperty ("learnedHits", hits.joinIntoString (" "), nullptr);
    state.setProperty ("hasLearned", p.hasLearned.load(), nullptr);
    return state;
}

static bool applyState (BassFixXLProcessor& p, juce::ValueTree tree)
{
    if (! tree.hasType (p.apvts.state.getType())) return false;
    stringToTable (tree.getProperty ("drawn").toString(), p.drawn);
    stringToTable (tree.getProperty ("learned").toString(), p.learned);
    juce::StringArray hits; hits.addTokens (tree.getProperty ("learnedHits").toString(), " ", "");
    for (int i = 0; i < bxl::kNumNotes; ++i) p.learnedHits[(size_t) i] = i < hits.size() ? hits[i].getIntValue() : 0;
    p.hasLearned = (bool) tree.getProperty ("hasLearned", false);
    for (auto id : { "drawn", "learned", "learnedHits", "hasLearned", "editorW", "editorH" }) tree.removeProperty (id, nullptr);
    p.apvts.replaceState (tree);
    return true;
}

void BassFixXLProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = makeState (*this);
    state.setProperty ("editorW", editorWidth.load(), nullptr);
    state.setProperty ("editorH", editorHeight.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void BassFixXLProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        editorWidth  = (int) tree.getProperty ("editorW", editorWidth.load());
        editorHeight = (int) tree.getProperty ("editorH", editorHeight.load());
        applyState (*this, tree);
    }
}

juce::String BassFixXLProcessor::presetXml()
{
    auto state = makeState (*this);
    state.setProperty ("presetFor", "BassFix XL", nullptr);
    if (auto xml = state.createXml()) return xml->toString();
    return {};
}

bool BassFixXLProcessor::loadPresetXml (const juce::String& xmlText)
{
    if (auto xml = juce::parseXML (xmlText))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        tree.removeProperty ("presetFor", nullptr);
        return applyState (*this, tree);
    }
    return false;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BassFixXLProcessor();
}
