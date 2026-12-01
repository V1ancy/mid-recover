#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
const char* bandId[3] = { "low", "mid", "high" };
const char* bandName[3] = { "Low", "Mid", "High" };
juce::String pid (const char* what, int b) { return juce::String (what) + "_" + bandId[b]; }
}

MidRecoverProcessor::MidRecoverProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    modeParam = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("mode"));
}

juce::AudioProcessorValueTreeState::ParameterLayout MidRecoverProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    NormalisableRange<float> r1 (40.0f, 1000.0f, 1.0f); r1.setSkewForCentre (200.0f);
    NormalisableRange<float> r2 (1000.0f, 12000.0f, 1.0f); r2.setSkewForCentre (3500.0f);
    auto hz = AudioParameterFloatAttributes().withLabel ("Hz");
    auto pct = AudioParameterFloatAttributes().withLabel ("%");
    auto db = AudioParameterFloatAttributes().withLabel ("dB");

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "f1", 1 }, "Crossover Low/Mid", r1, 180.0f, hz));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "f2", 1 }, "Crossover Mid/High", r2, 2500.0f, hz));

    for (int b = 0; b < 3; ++b)
    {
        const String n (bandName[b]);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid ("width", b), 1 }, n + " Width", NormalisableRange<float> (0, 200, 1), 100.0f, pct));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid ("recover", b), 1 }, n + " Recover", NormalisableRange<float> (0, 200, 1), 100.0f, pct));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid ("center", b), 1 }, n + " Center", NormalisableRange<float> (-12, 12, 0.1f), 0.0f, db));
        if (b > 0)   // no phantom centre on the low band
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid ("phantom", b), 1 }, n + " Phantom Center", NormalisableRange<float> (-6, 6, 0.05f), 0.0f, db));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid ("auto", b), 1 }, n + " Mono Guard", false));
    }

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "thr", 1 }, "Mono Guard Tolerance", NormalisableRange<float> (-0.6f, 0.9f, 0.01f), 0.0f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "reaction", 1 }, "Mono Guard Reaction", StringArray { "Lente", "Moyenne", "Rapide" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "focus", 1 }, "Phantom Focus", NormalisableRange<float> (1.0f, 10.0f, 0.1f), 4.0f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "transient", 1 }, "Phantom Transient Protect", NormalisableRange<float> (0, 100, 1), 60.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "out", 1 }, "Output", NormalisableRange<float> (-12, 12, 0.1f), 0.0f, db));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "monitor", 1 }, "Monitor",
                                                        StringArray { "Stereo", "Mono check", "Recovered only", "Phantom center only" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode", StringArray { "Zero latency", "Linear phase" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "tips", 1 }, "Tips", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "gainmatch", 1 }, "Gain Match", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "single", 1 }, "Single Band", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0, 100, 1), 100.0f, pct));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "solo", 1 }, "Solo", StringArray { "Off", "Low", "Mid", "High" }, 0));
    return layout;
}

void MidRecoverProcessor::updateEngineParams()
{
    auto v = [this] (const juce::String& id) { return (double) apvts.getRawParameterValue (id)->load(); };
    dmr::Engine::Params p;
    p.f1 = v ("f1"); p.f2 = v ("f2");
    for (int b = 0; b < 3; ++b)
    {
        p.width[b] = v (pid ("width", b)) / 100.0;
        p.recover[b] = v (pid ("recover", b)) / 100.0;
        p.centerDb[b] = v (pid ("center", b));
        p.phantomDb[b] = b > 0 ? v (pid ("phantom", b)) : 0.0;
        p.autoOn[b] = v (pid ("auto", b)) > 0.5;
    }
    static const double reactionMs[3] = { 300.0, 80.0, 20.0 };
    p.transient = v ("transient") / 100.0;
    p.thr = v ("thr"); p.speedMs = reactionMs[juce::jlimit (0, 2, (int) v ("reaction"))]; p.focus = v ("focus"); p.outDb = v ("out");
    p.monitor = (int) v ("monitor");
    p.mode = (int) v ("mode");
    p.gainMatch = v ("gainmatch") > 0.5;
    p.singleBand = v ("single") > 0.5;
    p.mix = v ("mix") / 100.0;
    p.bypass = v ("bypass") > 0.5;
    p.solo = (int) v ("solo");
    engine.setParams (p);

    if (engine.latency() != getLatencySamples())
        setLatencySamples (engine.latency());
}

void MidRecoverProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate;
    engine.prepare (sampleRate);
    updateEngineParams();
    setLatencySamples (engine.latency());
}

bool MidRecoverProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void MidRecoverProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() < 2) return;
    updateEngineParams();
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
}

void MidRecoverProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("editorScale", uiScale, nullptr);
    state.removeProperty ("uiScale", nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

juce::StringArray MidRecoverProcessor::presetNames()
{
    return { juce::String::fromUTF8 ("Init (neutre)"), juce::String::fromUTF8 ("Mastering sûr"), "Grave mono",
             "Voix devant", juce::String::fromUTF8 ("Synthé trop large"), "Elargir sans perte mono",
             "Mono Guard partout" };
}

void MidRecoverProcessor::applyPreset (int index)
{
    auto set = [this] (const juce::String& id, float value)
    {
        if (auto* prm = apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
            prm->endChangeGesture();
        }
    };

    // start from defaults (keeps Tips and Bypass as they are)
    for (auto* p : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (ranged->getParameterID() != "tips" && ranged->getParameterID() != "bypass")
            {
                ranged->beginChangeGesture();
                ranged->setValueNotifyingHost (ranged->getDefaultValue());
                ranged->endChangeGesture();
            }

    switch (index)
    {
        case 1:   // Mastering sur
            set ("mode", 1); set ("gainmatch", 1); set ("thr", 0.0f); set ("reaction", 0);
            for (auto b : { "low", "mid", "high" }) set (juce::String ("auto_") + b, 1);
            set ("width_low", 60); set ("transient", 60);
            break;
        case 2:   // Grave mono
            set ("f1", 150); set ("width_low", 10);
            break;
        case 3:   // Voix devant
            set ("mode", 1); set ("gainmatch", 1); set ("phantom_mid", 1.5f); set ("phantom_high", 0.7f);
            set ("transient", 70); set ("focus", 4.5f);
            break;
        case 4:   // Synthe trop large
            set ("width_mid", 60); set ("width_high", 70); set ("width_low", 40);
            set ("auto_mid", 1); set ("auto_high", 1); set ("reaction", 1);
            break;
        case 5:   // Elargir sans perte mono
            set ("width_low", 50); set ("width_mid", 130); set ("width_high", 140);
            set ("recover_mid", 150); set ("recover_high", 160); set ("gainmatch", 1);
            break;
        case 6:   // Mono Guard partout
            for (auto b : { "low", "mid", "high" }) set (juce::String ("auto_") + b, 1);
            set ("thr", 0.0f); set ("reaction", 1);
            break;
        default: break;
    }
}

void MidRecoverProcessor::selectAB (int slot)
{
    if (slot == currentAB) return;
    abState[currentAB] = apvts.copyState();
    if (abState[slot].isValid())
    {
        const bool tips = apvts.getRawParameterValue ("tips")->load() > 0.5f;
        apvts.replaceState (abState[slot].createCopy());
        if (auto* t = apvts.getParameter ("tips")) t->setValueNotifyingHost (tips ? 1.0f : 0.0f);
    }
    currentAB = slot;
}

void MidRecoverProcessor::copyToOtherSlot()
{
    abState[1 - currentAB] = apvts.copyState();
}

void MidRecoverProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            uiScale = juce::jlimit (0.6f, 1.6f, (float) (double) state.getProperty ("editorScale", 1.0));   // old "uiScale" key held the buggy 60 %
            apvts.replaceState (state);
        }
}

juce::AudioProcessorEditor* MidRecoverProcessor::createEditor() { return new MidRecoverEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MidRecoverProcessor(); }
