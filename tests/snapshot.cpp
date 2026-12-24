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
    for (int i = 2; i < argc; ++i)   // parameter=value
        if (const juce::String kv (argv[i]); kv.contains ("="))
            if (auto* prm = static_cast<MidRecoverProcessor*> (p.get())->apvts.getParameter (kv.upToFirstOccurrenceOf ("=", false, false)))
                prm->setValueNotifyingHost (prm->convertTo0to1 (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()));
    p->setPlayConfigDetails (2, 2, 48000, 512);
    p->prepareToPlay (48000, 512);
    if (argc > 2 && ! juce::String (argv[2]).contains ("=")) { auto& ap = static_cast<MidRecoverProcessor*> (p.get())->apvts;
        for (auto id : { "auto_mid", "auto_high" }) ap.getParameter (id)->setValueNotifyingHost (1.0f);
        ap.getParameter ("gainmatch")->setValueNotifyingHost (1.0f);
        if (argc > 3 && ! juce::String (argv[3]).contains ("=")) ap.getParameter ("single")->setValueNotifyingHost (1.0f);
        ap.getParameter ("recover_low")->setValueNotifyingHost (ap.getParameter ("recover_low")->convertTo0to1 (150.0f)); }
    // anti-phase noise with a centre component in the highs
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi; juce::Random rnd (3);
    for (int blk = 0; blk < 400; ++blk) {
        for (int i = 0; i < 512; ++i) { float a = rnd.nextFloat() - 0.5f, b = rnd.nextFloat() - 0.5f;
            buf.setSample (0, i, a + 0.3f * b); buf.setSample (1, i, -a + 0.3f * b); }
        p->processBlock (buf, midi);
    }
    if (argc > 2 && juce::String (argv[2]) == "ribbon")
    {
        // controlled scene: mono low (centre), left-panned mids, decorrelated ~2 kHz, anti-phase highs
        struct BP { double b0, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            BP (double f, double q, double sr) { double w = 2 * juce::MathConstants<double>::pi * f / sr, al = std::sin (w) / (2 * q), a0 = 1 + al;
                b0 = al / a0; b2 = -al / a0; a1 = -2 * std::cos (w) / a0; a2 = (1 - al) / a0; }
            double operator() (double x) { double y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; } };
        BP lo (70, 1.0, 48000), mid (600, 1.0, 48000), dA (2200, 2.0, 48000), dB (2200, 2.0, 48000), hi (7000, 1.5, 48000);
        for (int blk = 0; blk < 300; ++blk)
        {
            for (int i = 0; i < 512; ++i)
            {
                const double n1 = lo (rnd.nextFloat() - 0.5), n2 = mid (rnd.nextFloat() - 0.5), a = dA (rnd.nextFloat() - 0.5), b = dB (rnd.nextFloat() - 0.5), h = hi (rnd.nextFloat() - 0.5);
                buf.setSample (0, i, (float) (2.0 * n1 + 2.0 * n2 + 2.0 * a + 1.5 * h));
                buf.setSample (1, i, (float) (2.0 * n1 + 0.0 * n2 + 2.0 * b - 1.5 * h));
            }
            p->processBlock (buf, midi);
        }
        std::unique_ptr<juce::AudioProcessorEditor> ed2 (p->createEditor());
        auto& v2 = static_cast<MidRecoverEditor*> (ed2.get())->view;
        for (int k = 0; k < 240; ++k)
        {
            for (int i = 0; i < 512; ++i)
            {
                const double n1 = lo (rnd.nextFloat() - 0.5), n2 = mid (rnd.nextFloat() - 0.5), a = dA (rnd.nextFloat() - 0.5), b = dB (rnd.nextFloat() - 0.5), h = hi (rnd.nextFloat() - 0.5);
                buf.setSample (0, i, (float) (2.0 * n1 + 2.0 * n2 + 2.0 * a + 1.5 * h));
                buf.setSample (1, i, (float) (2.0 * n1 + 0.0 * n2 + 2.0 * b - 1.5 * h));
            }
            p->processBlock (buf, midi);
            v2.timerCallback();
        }
        juce::Image img (juce::Image::ARGB, v2.getWidth() * 2, v2.getHeight() * 2, true);
        { juce::Graphics g (img); g.addTransform (juce::AffineTransform::scale (2.0f)); v2.paintEntireComponent (g, true); }
        juce::File out (argv[1]); out.deleteFile();
        juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
        ed2.reset(); p.reset();
        return 0;
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto* e = ed.get();
    for (int k = 0; k < 40; ++k) { for (int i = 0; i < 512; ++i) { float a = rnd.nextFloat() - 0.5f, b = rnd.nextFloat() - 0.5f; buf.setSample (0, i, a + 0.3f * b); buf.setSample (1, i, (k % 20 < 10 ? -a : a * 0.4f) + 0.3f * b); } p->processBlock (buf, midi); static_cast<MidRecoverEditor*> (e)->view.timerCallback(); }
    auto& v = static_cast<MidRecoverEditor*> (e)->view;
    std::printf ("editor %dx%d\n", e->getWidth(), e->getHeight());
    juce::Image img (juce::Image::ARGB, v.getWidth() * 2, v.getHeight() * 2, true);
    { juce::Graphics g (img); g.addTransform (juce::AffineTransform::scale (2.0f)); v.paintEntireComponent (g, true); }
    juce::File out (argc > 1 ? argv[1] : "/tmp/ui.png"); out.deleteFile();
    juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("latency %d\n", p->getLatencySamples());
    ed.reset(); p.reset();
    return 0;
}
