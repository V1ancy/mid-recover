// Renders the editor to PNG and runs audio through the full processor (no window needed)
#include "../Source/PluginProcessor.h"
#define private public
#include "../Source/PluginEditor.h"
#undef private
#include <juce_gui_basics/juce_gui_basics.h>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    p->setPlayConfigDetails (2, 2, 48000, 512);
    p->prepareToPlay (48000, 512);
    if (argc > 2) { auto& ap = static_cast<MidRecoverProcessor*> (p.get())->apvts;
        for (auto id : { "auto_mid", "auto_high" }) ap.getParameter (id)->setValueNotifyingHost (1.0f);
        ap.getParameter ("reaction")->setValueNotifyingHost (1.0f);
        ap.getParameter ("gainmatch")->setValueNotifyingHost (1.0f);
        if (argc > 3) ap.getParameter ("single")->setValueNotifyingHost (1.0f);
        ap.getParameter ("recover_low")->setValueNotifyingHost (ap.getParameter ("recover_low")->convertTo0to1 (150.0f)); }
    // anti-phase noise with a centre component in the highs
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; juce::Random rnd (3);
    for (int blk = 0; blk < 400; ++blk) {
        for (int i = 0; i < 512; ++i) { float a = rnd.nextFloat() - 0.5f, b = rnd.nextFloat() - 0.5f;
            buf.setSample (0, i, a + 0.3f * b); buf.setSample (1, i, -a + 0.3f * b); }
        p->processBlock (buf, midi);
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = ed.get();
    for (int k = 0; k < 40; ++k) { for (int i = 0; i < 512; ++i) { float a = rnd.nextFloat() - 0.5f, b = rnd.nextFloat() - 0.5f; buf.setSample (0, i, a + 0.3f * b); buf.setSample (1, i, (k % 20 < 10 ? -a : a * 0.4f) + 0.3f * b); } p->processBlock (buf, midi); static_cast<MidRecoverEditor*> (e)->view.timerCallback(); }
    auto& v = static_cast<MidRecoverEditor*> (e)->view;
    std::printf ("editor %dx%d\n", e->getWidth(), e->getHeight());
    juce::Image img (juce::Image::ARGB, v.getWidth(), v.getHeight(), true);
    { juce::Graphics g (img); v.paintEntireComponent (g, true); }
    juce::File out (argc > 1 ? argv[1] : "/tmp/ui.png"); out.deleteFile();
    juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("latency %d\n", p->getLatencySamples());
    ed.reset(); p.reset();
    return 0;
}
