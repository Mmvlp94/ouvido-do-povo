#include "PluginEditor.h"

using namespace mn;

//==============================================================================
static float xForFreq (float f, float w)
{
    return w * (std::log10 (f / 20.0f) / std::log10 (20000.0f / 20.0f));
}

void ResponseCurve::rebuild()
{
    magsDb.clear();
    const int w = juce::jmax (2, getWidth());
    if (device < 0) return;

    const double sr = 96000.0;
    std::vector<juce::dsp::IIR::Coefficients<float>::Ptr> coefs;
    for (const auto& b : getDevices()[(size_t) device].eq)
        coefs.push_back (makeCoefficients (b, sr));

    magsDb.resize ((size_t) w);
    for (int x = 0; x < w; ++x)
    {
        const double f = 20.0 * std::pow (1000.0, (double) x / (double) (w - 1));
        double mag = 1.0;
        for (auto& c : coefs)
            mag *= c->getMagnitudeForFrequency (f, sr);
        magsDb[(size_t) x] = (float) juce::Decibels::gainToDecibels (mag, -60.0);
    }
}

void ResponseCurve::paint (juce::Graphics& g)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat();
    const float rangeDb = 18.0f;
    auto yFor = [&] (float db) { return r.getCentreY() - (db / rangeDb) * (r.getHeight() * 0.5f - 8.0f); };

    // grid de frequencia
    g.setFont (body (10.0f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = r.getX() + xForFreq (f, r.getWidth());
        const bool major = (f == 100.0f || f == 1000.0f || f == 10000.0f);
        g.setColour (cream.withAlpha (major ? 0.10f : 0.05f));
        g.drawVerticalLine ((int) x, r.getY() + 4, r.getBottom() - 16);
        if (major)
        {
            g.setColour (cream.withAlpha (0.35f));
            g.drawText (f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f),
                        juce::Rectangle<float> (x - 20, r.getBottom() - 15, 40, 12), juce::Justification::centred);
        }
    }
    for (float db : { -12.0f, 0.0f, 12.0f })
    {
        g.setColour (cream.withAlpha (db == 0.0f ? 0.14f : 0.05f));
        g.drawHorizontalLine ((int) yFor (db), r.getX(), r.getRight());
    }

    if (magsDb.empty()) return;

    juce::Path curvePath, fill;
    for (size_t i = 0; i < magsDb.size(); ++i)
    {
        const float x = r.getX() + (float) i;
        const float y = juce::jlimit (r.getY() + 2.0f, r.getBottom() - 18.0f, yFor (magsDb[i]));
        if (i == 0) curvePath.startNewSubPath (x, y); else curvePath.lineTo (x, y);
    }
    fill = curvePath;
    fill.lineTo (r.getRight(), r.getBottom() - 18.0f);
    fill.lineTo (r.getX(), r.getBottom() - 18.0f);
    fill.closeSubPath();

    juce::ColourGradient grad (gold.withAlpha (0.22f), 0, r.getY(), gold.withAlpha (0.0f), 0, r.getBottom(), false);
    g.setGradientFill (grad);
    g.fillPath (fill);

    g.setColour (gold.withAlpha (0.18f));
    g.strokePath (curvePath, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (gold);
    g.strokePath (curvePath, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

//==============================================================================
OuvidoDoPovoEditor::OuvidoDoPovoEditor (OuvidoDoPovoProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lnf);

    const auto& devices = getDevices();
    for (int i = 0; i < (int) devices.size(); ++i)
    {
        auto* b = deviceButtons.add (new juce::TextButton (juce::String (juce::CharPointer_UTF8 (devices[(size_t) i].name))));
        b->setClickingTogglesState (false);
        b->onClick = [this, i] { selectDevice (i); };
        addAndMakeVisible (b);
    }

    addAndMakeVisible (curve);

    setupKnob (volume);
    setupKnob (output);
    addAndMakeVisible (volume);
    addAndMakeVisible (output);
    addAndMakeVisible (levelMatch);

    volumeAtt = std::make_unique<SliderAttachment> (processor.params, "volume", volume);
    outputAtt = std::make_unique<SliderAttachment> (processor.params, "output", output);
    matchAtt  = std::make_unique<ButtonAttachment> (processor.params, "levelmatch", levelMatch);
    output.setDoubleClickReturnValue (true, 0.0);
    volume.setDoubleClickReturnValue (true, 0.5);
    setArcOrigin (volume, 0.5); // 50% = volume neutro

    setSize (780, 496);
    timerCallback();
    startTimerHz (20);
}

OuvidoDoPovoEditor::~OuvidoDoPovoEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void OuvidoDoPovoEditor::selectDevice (int d)
{
    if (auto* param = processor.params.getParameter ("device"))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) d));
        param->endChangeGesture();
    }
    timerCallback();
}

void OuvidoDoPovoEditor::timerCallback()
{
    const int d = (int) processor.params.getRawParameterValue ("device")->load();
    if (d != shownDevice)
    {
        shownDevice = d;
        for (int i = 0; i < deviceButtons.size(); ++i)
            deviceButtons[i]->setToggleState (i == d, juce::dontSendNotification);
        curve.setDevice (d);
        repaint (descArea);
    }
}

void OuvidoDoPovoEditor::paint (juce::Graphics& g)
{
    drawBackground (g, getLocalBounds());
    drawHeader (g, getLocalBounds().removeFromTop (78), "OUVIDO DO POVO", "v1.0");

    drawPanel (g, curveArea.toFloat().expanded (10.0f, 8.0f));

    if (shownDevice >= 0)
    {
        g.setColour (colours::cream.withAlpha (0.75f));
        g.setFont (body (13.0f));
        g.drawText (juce::String (juce::CharPointer_UTF8 (getDevices()[(size_t) shownDevice].description)),
                    descArea, juce::Justification::centredLeft);
    }

    drawCaption (g, volCaption, "VOLUME DO APARELHO");
    drawCaption (g, outCaption, juce::String (juce::CharPointer_UTF8 ("SA\xc3\x8d" "DA")));
}

void OuvidoDoPovoEditor::resized()
{
    auto area = getLocalBounds().withTrimmedTop (104).withTrimmedBottom (18).reduced (28, 0);

    auto buttons = area.removeFromTop (40);
    const int gap = 10;
    const int bw = (buttons.getWidth() - gap * (deviceButtons.size() - 1)) / deviceButtons.size();
    for (auto* b : deviceButtons)
    {
        b->setBounds (buttons.removeFromLeft (bw));
        buttons.removeFromLeft (gap);
    }

    area.removeFromTop (24);
    auto bottom = area.removeFromBottom (150);

    descArea = area.removeFromBottom (26);
    area.removeFromBottom (8);
    curveArea = area.reduced (10, 8);
    curve.setBounds (curveArea);

    bottom.removeFromTop (10);
    auto toggleArea = bottom.removeFromRight (230);
    levelMatch.setBounds (toggleArea.withSizeKeepingCentre (220, 30).translated (0, -6));

    auto volCol = bottom.removeFromLeft (170);
    volCaption = volCol.removeFromBottom (18);
    volume.setBounds (volCol.withSizeKeepingCentre (112, 112));

    auto outCol = bottom.removeFromLeft (170);
    outCaption = outCol.removeFromBottom (18);
    output.setBounds (outCol.withSizeKeepingCentre (112, 112));
}
