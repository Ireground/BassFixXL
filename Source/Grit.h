#pragma once
#include <JuceHeader.h>
#include "DSP.h"

//==============================================================================
// Grit: real saturation on the whole bass, with a choice of oversampling
// (Off / 2x / 4x / 8x, separate for live playback and rendering).
//
// The stage always delays its output by the latency of the 8x setting, whatever
// is selected (or if Grit is off), so the plugin reports one constant latency and
// live playback lines up exactly with renders.
class GritStage
{
public:
    void prepare (double sampleRate, int maxBlock, int numChannels)
    {
        sr = sampleRate;
        chans = juce::jlimit (1, 2, numChannels);
        for (int i = 0; i < 3; ++i)
        {
            os[(size_t) i] = std::make_unique<juce::dsp::Oversampling<float>> (
                (size_t) chans, (size_t) (i + 1), juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
            os[(size_t) i]->initProcessing ((size_t) maxBlock);
            lat[(size_t) i + 1] = (int) std::lround (os[(size_t) i]->getLatencyInSamples());
        }
        lat[0] = 0;
        maxLat = lat[3];
        for (int c = 0; c < 2; ++c)
        {
            dryLine[c].assign ((size_t) maxLat + 1, 0.0f);
            padLine[c].assign ((size_t) maxLat + 1, 0.0f);
            dryPos[c] = padPos[c] = 0;
            dc[c] = 0; dcIn[c] = 0;
            for (auto& a : adaa[c]) a.reset();
        }
        satBuf.setSize (2, maxBlock, false, true, true);
        current = -1;
        mixSm = 0;
        fresh = true;
        for (auto* r : { &driveRamp, &biasRamp, &biasOutRamp, &compRamp }) r->assign ((size_t) maxBlock + 1, 0.0);
        dcA = 1.0 - std::exp (-2.0 * bxl::kPi * 8.0 / sr);
    }

    int getLatency() const { return maxLat; }

    // factor: 0 = off, 1 = 2x, 2 = 4x, 3 = 8x
    void process (juce::AudioBuffer<float>& buf, int numSamples, bool on, int factor,
                  float driveDb, float warmth01, float mix01)
    {
        factor = juce::jlimit (0, 3, factor);
        if (factor != current)
        {
            current = factor;
            for (auto& o : os) o->reset();
            for (int c = 0; c < 2; ++c) { std::fill (padLine[c].begin(), padLine[c].end(), 0.0f); padPos[c] = 0; for (auto& a : adaa[c]) a.reset(); }
        }

        const float mixTarget = on ? mix01 : 0.0f;
        const bool needSat = mixTarget > 0.0f || mixSm > 1.0e-4f;
        const double driveTarget = juce::Decibels::decibelsToGain ((double) driveDb);
        const double biasTarget  = 0.45 * warmth01;
        const int n = numSamples;

        if (needSat)
        {
            for (int c = 0; c < chans; ++c) satBuf.copyFrom (c, 0, buf, c, 0, n);

            // Drive and Warmth glide to a new position (no clicks when automated)
            if (fresh || mixSm <= 1.0e-4f) { driveGl.snap (driveTarget); biasGl.snap (biasTarget); fresh = false; }
            const bool moving = ! (driveGl.settled (driveTarget) && biasGl.settled (biasTarget));
            const double drive = driveTarget, bias = biasTarget;
            const double biasOut = std::tanh (bias);
            const double comp = 1.0 / std::sqrt (drive);
            if (moving)
            {
                const double coef = 1.0 - std::exp (-1.0 / (0.012 * sr));
                for (int i = 0; i <= n; ++i)
                {
                    if (i > 0) { driveGl.next (driveTarget, coef); biasGl.next (biasTarget, coef); }
                    driveRamp[(size_t) i]   = driveGl.v;
                    biasRamp[(size_t) i]    = biasGl.v;
                    biasOutRamp[(size_t) i] = std::tanh (biasGl.v);
                    compRamp[(size_t) i]    = 1.0 / std::sqrt (driveGl.v);
                }
            }

            auto shape = [&] (float* d, int len, int c, int stage)
            {
                auto& a = adaa[c][stage];
                if (! moving)
                {
                    for (int i = 0; i < len; ++i)
                        d[i] = (float) ((a.process (drive * d[i] + bias) - biasOut) * comp);
                    return;
                }
                const int ratio = 1 << stage;                       // oversampled samples per sample
                for (int i = 0; i < len; ++i)
                {
                    const size_t k = (size_t) (i >> stage);
                    const double t = (double) (i & (ratio - 1)) / ratio;
                    auto at = [k, t] (const std::vector<double>& r) { return r[k] + t * (r[k + 1] - r[k]); };
                    d[i] = (float) ((a.process (at (driveRamp) * d[i] + at (biasRamp)) - at (biasOutRamp)) * at (compRamp));
                }
            };

            if (factor == 0)
            {
                for (int c = 0; c < chans; ++c) shape (satBuf.getWritePointer (c), n, c, 0);
            }
            else
            {
                juce::dsp::AudioBlock<float> block (satBuf.getArrayOfWritePointers(), (size_t) chans, (size_t) n);
                auto& o = *os[(size_t) factor - 1];
                auto up = o.processSamplesUp (block);
                for (int c = 0; c < chans; ++c) shape (up.getChannelPointer ((size_t) c), (int) up.getNumSamples(), c, factor);
                o.processSamplesDown (block);
            }

            // remove the DC that Warmth (even harmonics) creates, then pad to the fixed latency
            const int pad = maxLat - lat[(size_t) factor];
            for (int c = 0; c < chans; ++c)
            {
                float* d = satBuf.getWritePointer (c);
                for (int i = 0; i < n; ++i)
                {
                    dc[c] += dcA * (d[i] - dc[c]);
                    float v = (float) (d[i] - dc[c]);
                    if (pad > 0)
                    {
                        auto& L = padLine[c];
                        const float o = L[(size_t) padPos[c]];
                        L[(size_t) padPos[c]] = v;
                        padPos[c] = (padPos[c] + 1) % pad;
                        v = o;
                    }
                    d[i] = v;
                }
            }
        }

        // dry path delayed by the full latency; blend
        const float rampA = 1.0f - std::exp (-1.0f / (0.03f * (float) sr));
        for (int i = 0; i < n; ++i)
        {
            mixSm += rampA * (mixTarget - mixSm);
            for (int c = 0; c < chans; ++c)
            {
                float* d = buf.getWritePointer (c);
                float dry = d[i];
                if (maxLat > 0)
                {
                    auto& L = dryLine[c];
                    const float o = L[(size_t) dryPos[c]];
                    L[(size_t) dryPos[c]] = dry;
                    dry = o;
                }
                d[i] = needSat ? dry + mixSm * (satBuf.getSample (c, i) - dry) : dry;
            }
            if (maxLat > 0) for (int c = 0; c < chans; ++c) dryPos[c] = (dryPos[c] + 1) % maxLat;
        }
        if (! needSat) for (int c = 0; c < 2; ++c) dc[c] = 0;
    }

private:
    double sr = 44100;
    int chans = 2, maxLat = 0, current = -1;
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 3> os;
    std::array<int, 4> lat {};
    std::vector<float> dryLine[2], padLine[2];
    int dryPos[2] {}, padPos[2] {};
    bxl::AdaaTanh adaa[2][4];
    double dc[2] {}, dcIn[2] {}, dcA = 0.001;
    juce::AudioBuffer<float> satBuf;
    float mixSm = 0;
    bool fresh = true;
    bxl::Glide driveGl, biasGl;
    std::vector<double> driveRamp, biasRamp, biasOutRamp, compRamp;
};
