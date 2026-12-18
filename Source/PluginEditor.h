#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "../MNKit/MNKit.h"

// Curva de resposta do aparelho selecionado
class ResponseCurve : public juce::Component
{
public:
    void setDevice (int d)
    {
        if (d == device) return;
        device = d;
        rebuild();
        repaint();
    }

    void paint (juce::Graphics& g) override;
    void resized() override { rebuild(); }

private:
    void rebuild();
    int device = -1;
    std::vector<float> magsDb;
};

class OuvidoDoPovoEditor : public juce::AudioProcessorEditor,
                           private juce::Timer
{
public:
    explicit OuvidoDoPovoEditor (OuvidoDoPovoProcessor&);
    ~OuvidoDoPovoEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void selectDevice (int d);

    OuvidoDoPovoProcessor& processor;
    mn::LookAndFeel lnf;

    juce::OwnedArray<juce::TextButton> deviceButtons;
    ResponseCurve curve;
    juce::Slider volume, output;
    juce::ToggleButton levelMatch { juce::String (juce::CharPointer_UTF8 ("N\xc3\x8dVEL IGUALADO")) };

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAttachment> volumeAtt, outputAtt;
    std::unique_ptr<ButtonAttachment> matchAtt;

    juce::Rectangle<int> curveArea, volCaption, outCaption, descArea;
    int shownDevice = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OuvidoDoPovoEditor)
};
