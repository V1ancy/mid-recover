#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "Look.h"

// The whole interface, designed at a fixed base size; the editor scales it.
class MidRecoverView : public juce::Component, private juce::Timer
{
public:
    explicit MidRecoverView (MidRecoverProcessor&);
    static constexpr int baseW = 1160, baseH = 740;
    ~MidRecoverView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        juce::Label value;                // the value under the knob: double-click to type one
        juce::String title;
        int radius = 28;
        std::unique_ptr<SliderAtt> att;
    };

    void timerCallback() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::Rectangle<float> barFor (int band) const;
    void setThrFromY (float y, int band);
    void setParam (const juce::String& id, float value);
    juce::String toleranceName() const;
    int dragBand = -1;
    void setupKnob (Knob&, const juce::String& paramId, const juce::String& title, const juce::String& tip);
    void drawMeter (juce::Graphics&, int band);
    juce::String bandRange (int band) const;
    void drawTips (juce::Graphics&, juce::Rectangle<int>);
    void drawAnalysis (juce::Graphics&);
    float param (const juce::String& id) const;

    MidRecoverProcessor& proc;
    WashLookAndFeel lnf;

    Knob bandKnobs[3][3];   // width, recover, phantom
    juce::ToggleButton autoBtn[3];
    std::unique_ptr<ButtonAtt> autoAtt[3];

    Knob globalKnobs[3];    // f1, f2, out
    juce::TextButton tolBtn[3];

    juce::TextButton modeBtn[2], monitorBtn[4];
    juce::ToggleButton tipsBtn { "tips" };
    std::unique_ptr<ButtonAtt> tipsAtt;
    juce::ComboBox presetBox;
    juce::TextButton abBtn[2], copyBtn, bypassBtn { "bypass" }, soloBtn[3];
    std::unique_ptr<ButtonAtt> bypassAtt;
    std::vector<juce::Point<float>> scopePts;
    float scopeScale = 0.1f, corrNow = 1;
    std::vector<float> corrHistory = std::vector<float> (150, 1.0f);
    int corrPos = 0;
    const juce::Rectangle<int> analysisPanel { 812, 128, 328, 592 }, widthArea { 830, 434, 292, 96 }, historyArea { 830, 584, 292, 100 }, tipsArea { 20, 592, 782, 128 };
    const juce::Rectangle<float> scopeArea { 860, 164, 232, 232 };
    // stereo ribbon per frequency (GUI thread, from the scope buffer): pan, coherence and phase per band
    juce::dsp::FFT widthFft { 12 };
    std::vector<float> fftL = std::vector<float> (8192), fftR = std::vector<float> (8192), fftWin = std::vector<float> (4096);
    static constexpr int ribbonBands = 72;
    std::vector<double> bPL = std::vector<double> (ribbonBands, 0.0), bPR = std::vector<double> (ribbonBands, 0.0),
                        bRe = std::vector<double> (ribbonBands, 0.0), bIm = std::vector<double> (ribbonBands, 0.0),
                        bN = std::vector<double> (ribbonBands, 0.0);   // frames integrated so far (fast first fill)
    int lastScopeWrite = -1;
    double lastParamSig = 0, lastState = -100;
    void updateWidthSpectrum();
    void drawWidthSpectrum (juce::Graphics&);
    juce::ToggleButton singleBtn { "bande unique" };
    std::unique_ptr<ButtonAtt> singleAtt;
    juce::ToggleButton gainMatchBtn { "gain match" };
    std::unique_ptr<ButtonAtt> gainMatchAtt;
    float gainMatchDb = 0;
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;

    float meterIn[3] { 1, 1, 1 }, meterOut[3] { 1, 1, 1 }, meterAuto[3] {};
    static juce::Rectangle<int> bandPanel (int b) { return { 20 + 264 * b, 128, 254, 316 }; }
    juce::Rectangle<int> monitorTrack, modeTrack, singleTrack, tolTrack, gainMatchTrack;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidRecoverView)
};

// Resizable editor: keeps the aspect ratio and scales the view.
class MidRecoverEditor : public juce::AudioProcessorEditor
{
public:
    explicit MidRecoverEditor (MidRecoverProcessor& p) : AudioProcessorEditor (&p), proc (p), view (p)
    {
        // read the saved scale first: setResizeLimits() triggers a resize to the minimum size,
        // which must not overwrite it (this used to open the editor at 60 %)
        const float scale = juce::jlimit (0.6f, 1.6f, proc.uiScale);
        addAndMakeVisible (view);
        setResizable (true, true);
        setResizeLimits ((int) (MidRecoverView::baseW * 0.6f), (int) (MidRecoverView::baseH * 0.6f),
                         (int) (MidRecoverView::baseW * 1.6f), (int) (MidRecoverView::baseH * 1.6f));
        if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) MidRecoverView::baseW / MidRecoverView::baseH);
        setSize ((int) std::round (MidRecoverView::baseW * scale), (int) std::round (MidRecoverView::baseH * scale));
        ready = true;
    }

    void resized() override
    {
        const float s = (float) getWidth() / (float) MidRecoverView::baseW;
        view.setTransform (juce::AffineTransform::scale (s));
        if (ready) proc.uiScale = s;
    }

    bool ready = false;

    MidRecoverProcessor& proc;
    MidRecoverView view;
};
