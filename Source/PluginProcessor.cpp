#include "PluginProcessor.h"
#include "PluginEditor.h"

OuvidoDoPovoProcessor::OuvidoDoPovoProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      params (*this, nullptr, "PARAMS", createLayout())
{
    deviceParam = params.getRawParameterValue ("device");
    volumeParam = params.getRawParameterValue ("volume");
    outputParam = params.getRawParameterValue ("output");
    matchParam  = params.getRawParameterValue ("levelmatch");

    for (const auto& m : getDevices())
        chains.push_back (std::make_unique<DeviceChain> (m));
}

juce::AudioProcessorValueTreeState::ParameterLayout OuvidoDoPovoProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    StringArray names;
    for (const auto& d : getDevices())
        names.add (String (CharPointer_UTF8 (d.name)));

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "device", 1 }, "Aparelho", names, 0));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "volume", 1 }, "Volume do aparelho",
        NormalisableRange<float> (0.0f, 1.0f), 0.5f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; })));

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Saida",
        NormalisableRange<float> (-18.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; })));

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "levelmatch", 1 }, "Nivel igualado", true));

    return { p.begin(), p.end() };
}

// Pink noise deterministico (filtro de Paul Kellet)
static void fillPinkNoise (juce::AudioBuffer<float>& buf, float rmsTarget)
{
    juce::Random rng (1234);
    float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    auto* l = buf.getWritePointer (0);
    for (int i = 0; i < buf.getNumSamples(); ++i)
    {
        const float w = rng.nextFloat() * 2.0f - 1.0f;
        b0 = 0.99886f * b0 + w * 0.0555179f; b1 = 0.99332f * b1 + w * 0.0750759f;
        b2 = 0.96900f * b2 + w * 0.1538520f; b3 = 0.86650f * b3 + w * 0.3104856f;
        b4 = 0.55000f * b4 + w * 0.5329522f; b5 = -0.7616f * b5 - w * 0.0168980f;
        l[i] = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f;
        b6 = w * 0.115926f;
    }
    const float rms = buf.getRMSLevel (0, 0, buf.getNumSamples());
    buf.applyGain (0, 0, buf.getNumSamples(), rmsTarget / juce::jmax (1.0e-9f, rms));
    for (int ch = 1; ch < buf.getNumChannels(); ++ch)
        buf.copyFrom (ch, 0, buf, 0, 0, buf.getNumSamples());
}

// Mede energia com pesagem K simplificada (aproxima a percepcao de loudness, como LUFS)
static double kWeightedPower (const juce::AudioBuffer<float>& buf, int start, double sr)
{
    using C = juce::dsp::IIR::Coefficients<float>;
    double total = 0.0;
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
    {
        juce::dsp::IIR::Filter<float> shelf (C::makeHighShelf (sr, 1500.0f, 0.707f, juce::Decibels::decibelsToGain (4.0f)));
        juce::dsp::IIR::Filter<float> hp (C::makeHighPass (sr, 38.0f, 0.5f));
        const auto* d = buf.getReadPointer (ch);
        double acc = 0.0;
        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            const float y = hp.processSample (shelf.processSample (d[i]));
            if (i >= start) acc += (double) y * y;
        }
        total += acc / (double) juce::jmax (1, buf.getNumSamples() - start);
    }
    return total;
}

void OuvidoDoPovoProcessor::calibrate (double sampleRate, int calBlock)
{
    const int len = (int) (sampleRate * 3.0);
    const int skip = (int) (sampleRate * 1.0);

    juce::AudioBuffer<float> ref (2, len);
    fillPinkNoise (ref, juce::Decibels::decibelsToGain (-20.0f));
    const double refPower = kWeightedPower (ref, skip, sampleRate);

    for (auto& c : chains)
    {
        juce::AudioBuffer<float> work;
        work.makeCopyOf (ref);
        c->setTrim (1.0f);
        c->reset();

        for (int pos = 0; pos < len; pos += calBlock)
        {
            const int n = juce::jmin (calBlock, len - pos);
            juce::dsp::AudioBlock<float> block (work.getArrayOfWritePointers(), 2, (size_t) pos, (size_t) n);
            c->process (block, 0.5f, false);
        }

        const double outPower = kWeightedPower (work, skip, sampleRate);
        c->setTrim ((float) std::sqrt (refPower / juce::jmax (1.0e-12, outPower)));
        c->reset();
    }
}

void OuvidoDoPovoProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    for (auto& c : chains)
        c->prepare (sampleRate, samplesPerBlock);

    // calibracao do nivel igualado (so refaz se a taxa de amostragem mudar)
    if (sampleRate != calibratedRate)
    {
        calibrate (sampleRate, samplesPerBlock);
        calibratedRate = sampleRate;
    }

    setLatencySamples (chains[0]->getLatency());
    fadeBuf.setSize (2, juce::jmax (samplesPerBlock, 8192));
    fadeLen = juce::jmax (1, (int) (sampleRate * 0.04)); // 40 ms de crossfade
    current = juce::jlimit (0, (int) chains.size() - 1, (int) deviceParam->load());
    previous = -1;
    sampleRateNow = sampleRate;
    kIn.prepare (sampleRate);
    kOut.prepare (sampleRate);
    avgIn = avgOut = 0.0;
    safety.prepare (sampleRate);
    autoGain.reset (sampleRate, 0.25);
    autoGain.setCurrentAndTargetValue (1.0f);
    outGain.reset (sampleRate, 0.03);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
}

bool OuvidoDoPovoProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() && layouts.getMainInputChannelSet() == out;
}

void OuvidoDoPovoProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0) return;

    const float volume = volumeParam->load();
    const bool match = matchParam->load() > 0.5f;

    // energia de entrada (para o igualador automatico)
    const double pIn = kIn.blockPower (buffer, n);

    // troca de aparelho com crossfade (sem clique)
    const int wanted = juce::jlimit (0, (int) chains.size() - 1, (int) deviceParam->load());
    if (wanted != current && previous < 0)
    {
        previous = current;
        current = wanted;
        chains[(size_t) current]->reset();
        fadePos = 0;
    }

    if (previous >= 0)
    {
        for (int ch = 0; ch < 2; ++ch)
            fadeBuf.copyFrom (ch, 0, buffer, ch, 0, n);
        juce::dsp::AudioBlock<float> oldBlock (fadeBuf.getArrayOfWritePointers(), 2, (size_t) n);
        chains[(size_t) previous]->process (oldBlock, volume, match);
    }

    juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), 2, (size_t) n);
    chains[(size_t) current]->process (block, volume, match);

    if (previous >= 0)
    {
        for (int i = 0; i < n; ++i)
        {
            const float t = juce::jmin (1.0f, (float) (fadePos + i) / (float) fadeLen);
            const float gNew = std::sin (t * juce::MathConstants<float>::halfPi);
            const float gOld = std::cos (t * juce::MathConstants<float>::halfPi);
            for (int ch = 0; ch < 2; ++ch)
                buffer.setSample (ch, i, buffer.getSample (ch, i) * gNew + fadeBuf.getSample (ch, i) * gOld);
        }
        fadePos += n;
        if (fadePos >= fadeLen)
            previous = -1;
    }

    // igualador automatico: corrige devagar a diferenca de loudness residual
    // (ex.: limitadores dos aparelhos em masters muito altos)
    const double pOut = kOut.blockPower (buffer, n);
    const double alpha = 1.0 - std::exp (-(double) n / (3.0 * sampleRateNow));
    avgIn  += alpha * (pIn  - avgIn);
    avgOut += alpha * (pOut - avgOut);

    if (match && avgIn > 1.0e-7 && avgOut > 1.0e-9)
        autoGain.setTargetValue ((float) juce::jlimit (0.5, 2.0, std::sqrt (avgIn / avgOut)));
    else if (! match)
        autoGain.setTargetValue (1.0f);
    // em silencio, mantem o ganho atual

    autoGain.applyGain (buffer, n);

    outGain.setTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
    outGain.applyGain (buffer, n);

    // limitador de seguranca (so atua acima de -0.3 dBFS)
    safety.process (buffer, n);
}

juce::AudioProcessorEditor* OuvidoDoPovoProcessor::createEditor()
{
    return new OuvidoDoPovoEditor (*this);
}

void OuvidoDoPovoProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = params.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void OuvidoDoPovoProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (params.state.getType()))
            params.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OuvidoDoPovoProcessor();
}
