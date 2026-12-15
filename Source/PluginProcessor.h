#pragma once
#include <JuceHeader.h>
#include "DSP.h"
#include "Grit.h"

class BassFixXLProcessor : public juce::AudioProcessor
{
public:
    BassFixXLProcessor();
    ~BassFixXLProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "BassFix XL"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // presets (Save As / Load from the editor)
    juce::String presetXml();
    bool loadPresetXml (const juce::String& xml);

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    bxl::CurveParams getCurveParams() const;
    float pf (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    // ---- per-note tables (A0 .. G#4), shared with the GUI
    std::array<std::atomic<float>, bxl::kNumNotes> drawn;        // Draw curve: target offset, dB
    std::array<std::atomic<float>, bxl::kNumNotes> learned;      // Learned corrections, dB
    std::array<std::atomic<int>,   bxl::kNumNotes> learnedHits;  // >0 = measured, 0 = filled in
    std::atomic<bool> hasLearned { false };
    std::atomic<bool> learning { false };
    std::atomic<int>  learnNotesSeen { 0 };
    void clearLearned();
    void clearDrawn();

    // ---- live values for the GUI
    std::atomic<float> uiPitch { 0.0f }, uiBellDb { 0.0f }, uiLevelDb { 0.0f }, uiQuickDb { 0.0f },
                       uiSubAmt { 0.0f }, uiHarmAmt { 0.0f }, uiOutL { 0.0f }, uiOutR { 0.0f }, uiIn { 0.0f },
                       uiAutoGainDb { 0.0f };
    std::atomic<int> uiSource { 0 };     // 0 = none, 1 = MIDI, 2 = audio
    std::array<std::atomic<float>, bxl::kNumNotes> liveNoteDb;   // last dynamic gain per note (display)
    std::array<std::atomic<float>, bxl::kNumNotes> liveNoteAge;  // seconds since that note last played

    // editor size is remembered per instance (and saved with the project)
    std::atomic<int> editorWidth { 0 }, editorHeight { 0 };

private:
    struct Ctrl { float f0 = 0, bellDb = 0, subAmp = 0, subHz = 0, harmAmt = 0, noteMidi = 0, levelDb = 0, quickDb = 0; };

    void control (int numSamples);
    void handleMidi (const juce::MidiMessage&);
    double midiPitch() const;
    void finishLearning();

    // pitch
    bxl::PitchTracker tracker;
    std::vector<int> heldNotes;
    double bend = 0;               // semitones
    double lastMidiTime = 1.0e9;   // seconds since the last MIDI note event
    double lastMidiPitch = 0;
    double heldPitch = 0, smoothPitch = 0, silentTime = 1.0;
    double lastNotePitch = 0, noteAge = 0;   // how long the current note has been playing

    // analysis (undelayed input)
    bxl::SVF anaBand1, anaBand2;
    bxl::Biquad anaLow;
    double fundMs = 0, lowMs = 0, envA = 0.01;

    // Follow / Learn
    double refDb = 0, refTime = 0;   // refTime: seconds of material in the reference so far
    bool refValid = false;
    double levelSm = 0, quickSm = 0;
    std::array<double, bxl::kNumNotes> learnSum {}, learnCnt {};
    bool wasLearning = false;

    // delayed control (lookahead)
    std::vector<Ctrl> ring;
    int ringW = 0, ctrlDelay = 0;
    Ctrl cur;
    int controlCounter = 0;
    static constexpr int kCtl = 16;

    // synthesis / filtering on the delayed signal
    struct Channel
    {
        bxl::SVF eq;
        std::vector<float> delay;
        int delayPos = 0;
        std::vector<float> dryDelay;   // matches the Grit latency
        int dryPos = 0;
    };
    std::array<Channel, 2> ch;
    bxl::SVF harmBand1, harmBand2, harmHp1, harmHp2;
    double harmEnv = 0;
    double subPhase = 0, subAmpSm = 0, harmAmtSm = 0, bellDbSm = 0, fSm = 60;
    bxl::Biquad monoHp1, monoHp2;
    double monoFreqSet = -1;

    GritStage grit;
    juce::AudioBuffer<float> dryBuf;

    double sr = 44100;
    int lookaheadSamples = 0, blockMax = 512;
    bool lastLookahead = true;
    bxl::Glide outGl, mixGl, focusGl, toneGl;   // knobs that glide instead of jumping
    bool glidesFresh = true;                    // first block after a (re)start: begin exactly on the settings
    double autoDry = 1e-9, autoWet = 1e-9, autoGainSm = 1.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BassFixXLProcessor)
};
