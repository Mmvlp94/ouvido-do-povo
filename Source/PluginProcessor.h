#pragma once
#include <JuceHeader.h>
#include "DeviceChain.h"

class OuvidoDoPovoProcessor : public juce::AudioProcessor
{
public:
    OuvidoDoPovoProcessor();
    ~OuvidoDoPovoProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState params;

    // Para medicao/testes
    float getTrimFor (int device) const { return chains[(size_t) device]->getTrim(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void calibrate (double sampleRate, int blockSize);

    std::vector<std::unique_ptr<DeviceChain>> chains;
    juce::AudioBuffer<float> fadeBuf;

    double calibratedRate = 0.0;
    int current = 0, previous = -1;
    int fadePos = 0, fadeLen = 1;
    juce::SmoothedValue<float> outGain;

    // igualador automatico de loudness (pesagem K, janela lenta)
    struct KWeight
    {
        juce::dsp::IIR::Filter<float> shelf[2], hp[2];
        void prepare (double sr)
        {
            using C = juce::dsp::IIR::Coefficients<float>;
            for (int ch = 0; ch < 2; ++ch)
            {
                shelf[ch].coefficients = C::makeHighShelf (sr, 1500.0f, 0.707f, juce::Decibels::decibelsToGain (4.0f));
                hp[ch].coefficients = C::makeHighPass (sr, 38.0f, 0.5f);
                shelf[ch].reset(); hp[ch].reset();
            }
        }
        double blockPower (const juce::AudioBuffer<float>& b, int n)
        {
            double acc = 0.0;
            for (int ch = 0; ch < 2; ++ch)
            {
                const auto* d = b.getReadPointer (ch);
                for (int i = 0; i < n; ++i)
                {
                    const float y = hp[ch].processSample (shelf[ch].processSample (d[i]));
                    acc += (double) y * y;
                }
            }
            return acc / (double) juce::jmax (1, n);
        }
    };
    KWeight kIn, kOut;
    double avgIn = 0.0, avgOut = 0.0;
    double sampleRateNow = 48000.0;
    juce::SmoothedValue<float> autoGain;
    // limitador de seguranca transparente: so reduz quando o pico passa do teto
    struct SafetyLimiter
    {
        float ceiling = juce::Decibels::decibelsToGain (-0.3f);
        float env = 1.0f, releaseCoef = 0.999f;
        void prepare (double sr) { releaseCoef = (float) std::exp (-1.0 / (0.08 * sr)); env = 1.0f; }
        void process (juce::AudioBuffer<float>& b, int n)
        {
            auto* l = b.getWritePointer (0);
            auto* r = b.getWritePointer (1);
            for (int i = 0; i < n; ++i)
            {
                const float peak = juce::jmax (std::abs (l[i]), std::abs (r[i]));
                const float target = peak > ceiling ? ceiling / peak : 1.0f;
                env = target < env ? target : target + (env - target) * releaseCoef;
                l[i] *= env;
                r[i] *= env;
            }
        }
    } safety;

    std::atomic<float>* deviceParam = nullptr;
    std::atomic<float>* volumeParam = nullptr;
    std::atomic<float>* outputParam = nullptr;
    std::atomic<float>* matchParam  = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OuvidoDoPovoProcessor)
};
