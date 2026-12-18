#pragma once
#include <JuceHeader.h>
#include "Devices.h"

// Cadeia de processamento de um aparelho:
// largura estereo -> EQ -> ganho de volume -> compressao de graves ->
// saturacao (2x oversampling) -> limitador -> compensacao -> ajuste de nivel
class DeviceChain
{
public:
    explicit DeviceChain (const DeviceModel& m) : model (m) {}

    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        const juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };

        filters.clear();
        for (const auto& band : model.eq)
        {
            auto f = std::make_unique<Duplicator>();
            *f->state = *makeCoefficients (band, sr);
            f->prepare (spec);
            filters.push_back (std::move (f));
        }

        if (model.lowComp)
        {
            xLow.prepare (spec);  xLow.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);   xLow.setCutoffFrequency (model.lowXover);
            xHigh.prepare (spec); xHigh.setType (juce::dsp::LinkwitzRileyFilterType::highpass); xHigh.setCutoffFrequency (model.lowXover);
            comp.prepare (spec);
            comp.setThreshold (model.lowThreshDb);
            comp.setRatio (model.lowRatio);
            comp.setAttack (model.lowAttackMs);
            comp.setRelease (model.lowReleaseMs);
            lowBuf.setSize (2, maxBlock);
        }

        oversampling = std::make_unique<juce::dsp::Oversampling<float>> (
            2, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
        oversampling->initProcessing ((size_t) maxBlock);

        limiter.prepare (spec);
        limiter.setThreshold (-1.0f);
        limiter.setRelease (80.0f);

        reset();
    }

    void reset()
    {
        for (auto& f : filters) f->reset();
        if (model.lowComp) { xLow.reset(); xHigh.reset(); comp.reset(); }
        if (oversampling) oversampling->reset();
        limiter.reset();
    }

    int getLatency() const { return oversampling ? (int) std::round (oversampling->getLatencyInSamples()) : 0; }

    void setTrim (float t)          { trim = t; }
    float getTrim() const           { return trim; }

    // volume: 0..1 (0.5 = neutro). levelMatch: aplica o ajuste de nivel calibrado.
    void process (juce::dsp::AudioBlock<float>& block, float volume, bool levelMatch)
    {
        const int n = (int) block.getNumSamples();
        const int nch = (int) block.getNumChannels();

        // 1) largura estereo (M/S)
        if (nch == 2 && model.width < 0.999f)
        {
            auto* l = block.getChannelPointer (0);
            auto* r = block.getChannelPointer (1);
            for (int i = 0; i < n; ++i)
            {
                const float m = 0.5f * (l[i] + r[i]);
                const float s = 0.5f * (l[i] - r[i]) * model.width;
                l[i] = m + s;
                r[i] = m - s;
            }
        }

        // 2) EQ do aparelho
        juce::dsp::ProcessContextReplacing<float> ctx (block);
        for (auto& f : filters)
            f->process (ctx);

        // 3) volume do aparelho (entra mais quente nos estagios nao lineares)
        const float volDb = juce::jmap (volume, 0.0f, 1.0f, -9.0f, 9.0f);
        const float g = juce::Decibels::decibelsToGain (volDb);
        block.multiplyBy (g);

        // 4) compressao de graves
        if (model.lowComp)
        {
            juce::dsp::AudioBlock<float> low (lowBuf.getArrayOfWritePointers(), (size_t) nch, (size_t) n);
            low.copyFrom (block);
            juce::dsp::ProcessContextReplacing<float> lowCtx (low);
            xLow.process (lowCtx);
            comp.process (lowCtx);
            xHigh.process (ctx);
            block.add (low);
        }

        // 5) saturacao do alto-falante, com oversampling (sempre passa pelo oversampler
        //    para manter a mesma latencia em todos os aparelhos)
        auto up = oversampling->processSamplesUp (block);
        if (model.drive > 0.0f)
        {
            const float k = 1.0f + 6.0f * model.drive * (0.5f + volume);
            const float invK = 1.0f / k;
            for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
            {
                auto* d = up.getChannelPointer (ch);
                for (size_t i = 0; i < up.getNumSamples(); ++i)
                    d[i] = std::tanh (k * d[i]) * invK;
            }
        }
        oversampling->processSamplesDown (block);

        // 6) limitador do aparelho
        if (model.limiter)
            limiter.process (ctx);

        // 7) desfaz o ganho de volume e aplica o ajuste de nivel
        block.multiplyBy ((1.0f / g) * (levelMatch ? trim : 1.0f));
    }

private:
    using Duplicator = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, juce::dsp::IIR::Coefficients<float>>;

    const DeviceModel& model;
    double sr = 48000.0;
    std::vector<std::unique_ptr<Duplicator>> filters;
    juce::dsp::LinkwitzRileyFilter<float> xLow, xHigh;
    juce::dsp::Compressor<float> comp;
    juce::AudioBuffer<float> lowBuf;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
    juce::dsp::Limiter<float> limiter;
    float trim = 1.0f;
};
