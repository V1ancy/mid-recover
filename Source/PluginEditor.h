#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class MidRecoverEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MidRecoverEditor (MidRecoverProcessor&);
    ~MidRecoverEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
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
    void drawMeter (juce::Graphics&, juce::Rectangle<float>, int band);
    void drawPanel (juce::Graphics&, juce::Rectangle<int>, const juce::String& title, const juce::String& sub);
    juce::String bandRange (int band) const;
    void drawTips (juce::Graphics&, juce::Rectangle<int>);
    float param (const juce::String& id) const;

    MidRecoverProcessor& proc;
    juce::LookAndFeel_V4 lnf;

    Knob bandKnobs[3][4];   // width, recover, center, phantom
    juce::ToggleButton autoBtn[3];
    std::unique_ptr<ButtonAtt> autoAtt[3];

    Knob globalKnobs[5];    // f1, f2, focus, transient, out
    juce::TextButton tolBtn[3], reacBtn[3];

    juce::ComboBox modeBox, monitorBox;
    std::unique_ptr<ComboAtt> modeAtt, monitorAtt;
    juce::ToggleButton tipsBtn { "Tips" };
    std::unique_ptr<ButtonAtt> tipsAtt;
    juce::ToggleButton singleBtn { "Single band" };
    std::unique_ptr<ButtonAtt> singleAtt;
    juce::ToggleButton gainMatchBtn { "Gain match" };
    std::unique_ptr<ButtonAtt> gainMatchAtt;
    float gainMatchDb = 0;
    juce::Rectangle<int> gainMatchText;
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;

    float meterIn[3] { 1, 1, 1 }, meterOut[3] { 1, 1, 1 }, meterAuto[3] {};
    juce::Rectangle<float> meterArea[3];
    juce::Rectangle<int> bandPanel[3], globalPanel, globalGroup[4], bandSection[3][2], guardRow[2], tipsArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidRecoverEditor)
};
