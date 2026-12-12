#include "PluginEditor.h"

namespace
{
juce::String fr (const char* s) { return juce::String::fromUTF8 (s); }

const char* bandId[3] = { "low", "mid", "high" };
const char* bandTitle[3] = { "LOW", "MID", "HIGH" };
const char* bandFr[3] = { "Grave", "Médium", "Aigu" };

// faceplate / display palette (see Look.h)
const juce::Colour bg = ui::face, textCol = ui::ink, dim = ui::sub, warn = ui::warn, amber = ui::amber;

constexpr int W = MidRecoverView::baseW, H = MidRecoverView::baseH;
const float tolValue[3] = { 0.3f, 0.0f, -0.3f };
const char* tolName[3] = { "Strict", "Équilibré", "Large" };

juce::String hzText (float f) { return f >= 1000.0f ? juce::String (f / 1000.0f, 1).replaceCharacter ('.', ',') + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; }
}

MidRecoverView::MidRecoverView (MidRecoverProcessor& p)
    : proc (p)
{
    setLookAndFeel (&lnf);
    for (int i = 0; i < 4096; ++i) fftWin[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / 4096.0f);

    const char* knobId[3] = { "width", "recover", "phantom" };
    const char* knobTitle[3] = { "Width", "Recover", "Phantom" };
    const char* knobTip[3] = {
        "Largeur de la bande. Sous 100 %, le Side est réduit ; au-dessus (jusqu'à 200 %), la bande est élargie. Pour élargir sans perdre en mono, monte aussi Recover au-delà de 100 % ou coche Guard.",
        "Jusqu'à 100 % : replie dans le Mid le Side retiré par Width ou Guard, pour un mono exact. Au-delà (jusqu'à 200 %) : renforce en mono ce qui s'y annule, même à Width 100 %. En Linear phase, au-delà de 100 %, ce que tu rétrécis garde aussi son poids stéréo (logique puissance) : à 200 %, une source pannée ramenée au centre ne perd plus ses 3 dB.",
        "Gain du centre fantôme : ne touche que ce qui arrive au même niveau et en phase des deux côtés (voix, snare, attaques). Le grave sous la coupure Low/Mid est exclu. Actif en mode Linear phase. Mastering : 0,3 à 1,5 dB."
    };

    for (int b = 0; b < 3; ++b)
    {
        for (int k = 0; k < 3; ++k)
            if (b > 0 || k != 2)   // no phantom centre on the low band
                setupKnob (bandKnobs[b][k], juce::String (knobId[k]) + "_" + bandId[b], knobTitle[k], fr (knobTip[k]));

        autoBtn[b].setButtonText ("Guard");
        autoBtn[b].setTooltip (fr ("Mono Guard : protège la bande contre les pertes en mono. Si sa compatibilité passe sous la tolérance (trait ambre), elle est rétrécie et repliée dans le centre automatiquement."));
        addAndMakeVisible (autoBtn[b]);
        autoAtt[b] = std::make_unique<ButtonAtt> (proc.apvts, juce::String ("auto_") + bandId[b], autoBtn[b]);
    }

    setupKnob (globalKnobs[0], "f1", "Low/Mid", fr ("Fréquence de séparation grave / médium."));
    setupKnob (globalKnobs[1], "f2", "Mid/High", fr ("Fréquence de séparation médium / aigu."));
    setupKnob (globalKnobs[2], "out", "Output", fr ("Gain de sortie."));

    const char* tolTip[3] = {
        "Strict : protège tôt et garde une image serrée (radio, club, vinyle).",
        "Équilibré : n'intervient que sur ce qui pose vraiment problème en mono.",
        "Large : laisse beaucoup de liberté, ne rattrape que les annulations franches." };
    for (int i = 0; i < 3; ++i)
    {
        tolBtn[i].setButtonText (fr (tolName[i]));
        tolBtn[i].setTooltip (fr (tolTip[i]) + fr (" Réglage fin : fais glisser le trait ambre d'un vumètre."));
        tolBtn[i].onClick = [this, i] { setParam ("thr", tolValue[i]); };
        addAndMakeVisible (tolBtn[i]);
    }

    modeBox.addItemList ({ "Zero latency", "Linear phase" }, 1);
    modeBox.setTooltip (fr ("Zero latency : aucun retard, transparent au neutre. Linear phase : crossover FIR sans rotation de phase et phantom center, latence compensée par le DAW."));
    addAndMakeVisible (modeBox);
    modeAtt = std::make_unique<ComboAtt> (proc.apvts, "mode", modeBox);

    monitorBox.addItemList ({ "Stereo", "Mono check", "Recovered only", "Phantom center only" }, 1);
    monitorBox.setTooltip (fr ("Mono check : somme mono. Recovered only : n'écoute que ce que Recover réinjecte. Phantom center only : écoute le centre extrait (mode Linear phase)."));
    addAndMakeVisible (monitorBox);
    monitorAtt = std::make_unique<ComboAtt> (proc.apvts, "monitor", monitorBox);

    singleBtn.setTooltip (fr ("Single band : désactive le multibande. Seule la bande centrale reste active et traite tout le spectre ; les bandes grave et aigu et les crossovers sont grisés."));
    addAndMakeVisible (singleBtn);
    singleAtt = std::make_unique<ButtonAtt> (proc.apvts, "single", singleBtn);

    gainMatchBtn.setTooltip (fr ("Gain match : compare lentement (sur quelques secondes) le niveau traité au niveau d'origine et compense la sortie, pour juger l'équilibre et non le volume. Reste exactement à 0 dB quand tout est au neutre."));
    addAndMakeVisible (gainMatchBtn);
    gainMatchAtt = std::make_unique<ButtonAtt> (proc.apvts, "gainmatch", gainMatchBtn);

    tipsBtn.setTooltip (fr ("Affiche les info-bulles et le panneau de diagnostic."));
    addAndMakeVisible (tipsBtn);
    tipsAtt = std::make_unique<ButtonAtt> (proc.apvts, "tips", tipsBtn);

    // ---- presets, A/B, bypass, solo
    presetBox.addItemList (MidRecoverProcessor::presetNames(), 1);
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.setTooltip (fr ("Presets d'usine : points de départ (Init remet tout au neutre). Les réglages Tips et Bypass sont conservés."));
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0) proc.applyPreset (id - 1);
        presetBox.setSelectedId (0, juce::dontSendNotification);
    };
    addAndMakeVisible (presetBox);

    auto styleToggle = [this] (juce::TextButton& b, juce::Colour on, juce::Colour textOn = ui::dispInk)
    {
        b.setColour (juce::TextButton::buttonOnColourId, on);
        b.setColour (juce::TextButton::textColourOnId, textOn);
        addAndMakeVisible (b);
    };
    for (int s = 0; s < 2; ++s)
    {
        abBtn[s].setButtonText (s == 0 ? "A" : "B");
        abBtn[s].setTooltip (fr ("Comparateur A/B : deux mémoires de réglages. Clique sur l'autre lettre pour basculer ; le réglage en cours est mémorisé automatiquement."));
        abBtn[s].onClick = [this, s] { proc.selectAB (s); };
        styleToggle (abBtn[s], ui::buttonOn);
    }
    copyBtn.setButtonText (fr ("Copier"));
    copyBtn.setTooltip (fr ("Copie le réglage en cours dans l'autre mémoire (A vers B ou B vers A)."));
    copyBtn.onClick = [this] { proc.copyToOtherSlot(); };
    styleToggle (copyBtn, ui::buttonOn);

    bypassBtn.setClickingTogglesState (true);
    bypassBtn.setTooltip (fr ("Bypass : écoute le signal d'origine, latence compensée et sans clic, pour comparer. Le DAW utilise aussi ce bypass."));
    styleToggle (bypassBtn, ui::bypassOn, juce::Colours::white);
    bypassAtt = std::make_unique<ButtonAtt> (proc.apvts, "bypass", bypassBtn);

    for (int b = 0; b < 3; ++b)
    {
        soloBtn[b].setButtonText ("S");
        soloBtn[b].setTooltip (fr ("Solo : n'écoute que cette bande, traitée (sans le phantom center). Utile pour repérer où se trouve un problème de largeur et placer les crossovers."));
        soloBtn[b].onClick = [this, b] { setParam ("solo", (int) param ("solo") == b + 1 ? 0.0f : (float) (b + 1)); };
        styleToggle (soloBtn[b], ui::soloOn, ui::ink);
    }

    setSize (W, H);
    startTimerHz (30);
}

MidRecoverView::~MidRecoverView()
{
    stopTimer();
    tooltipWindow.reset();
    setLookAndFeel (nullptr);
}

void MidRecoverView::setupKnob (Knob& k, const juce::String& paramId, const juce::String& title, const juce::String& tip)
{
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    k.slider.setTooltip (tip);
    addAndMakeVisible (k.slider);
    k.label.setText (title.toUpperCase(), juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setColour (juce::Label::textColourId, ui::sub);
    k.label.setFont (ui::font (10.0f, 3, 0.10f));
    addAndMakeVisible (k.label);
    k.att = std::make_unique<SliderAtt> (proc.apvts, paramId, k.slider);
}

float MidRecoverView::param (const juce::String& id) const
{
    return proc.apvts.getRawParameterValue (id)->load();
}

void MidRecoverView::setParam (const juce::String& id, float value)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
    }
}

juce::String MidRecoverView::toleranceName() const
{
    const float t = param ("thr");
    for (int i = 0; i < 3; ++i)
        if (std::abs (t - tolValue[i]) < 0.005f) return fr (tolName[i]);
    return fr ("Perso");
}

juce::Rectangle<float> MidRecoverView::barFor (int b) const
{
    auto area = meterArea[b];
    area.removeFromBottom (44);
    return area.withSizeKeepingCentre (26.0f, area.getHeight() - 8.0f);
}

void MidRecoverView::setThrFromY (float y, int b)
{
    const auto bar = barFor (b);
    const float corr = juce::jlimit (-0.6f, 0.9f, 1.0f - 2.0f * (y - bar.getY()) / bar.getHeight());
    if (auto* prm = proc.apvts.getParameter ("thr"))
        prm->setValueNotifyingHost (prm->convertTo0to1 (std::round (corr * 100.0f) / 100.0f));
}

void MidRecoverView::mouseMove (const juce::MouseEvent& e)
{
    bool over = false;
    for (int b = 0; b < 3; ++b)
        if (barFor (b).expanded (10.0f, 4.0f).contains (e.position)) over = true;
    setMouseCursor (over ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void MidRecoverView::mouseDown (const juce::MouseEvent& e)
{
    for (int b = 0; b < 3; ++b)
        if (barFor (b).expanded (10.0f, 4.0f).contains (e.position))
        {
            dragBand = b;
            if (auto* prm = proc.apvts.getParameter ("thr")) prm->beginChangeGesture();
            setThrFromY (e.position.y, b);
            return;
        }
}

void MidRecoverView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragBand >= 0) setThrFromY (e.position.y, dragBand);
}

void MidRecoverView::mouseUp (const juce::MouseEvent&)
{
    if (dragBand >= 0)
        if (auto* prm = proc.apvts.getParameter ("thr")) prm->endChangeGesture();
    dragBand = -1;
}

void MidRecoverView::timerCallback()
{
    for (int b = 0; b < 3; ++b)
    {
        meterIn[b] = proc.engine.meterIn[b].load();
        meterOut[b] = proc.engine.meterOut[b].load();
        meterAuto[b] = proc.engine.meterAuto[b].load();
    }

    gainMatchDb = proc.engine.meterGainMatchDb.load();

    // vectorscope + correlation history
    {
        const int w = proc.engine.scopeWrite.load();
        constexpr int n = 1024;
        scopePts.resize (n);
        float peak = 1e-4f;
        for (int i = 0; i < n; ++i)
        {
            const int idx = (w - n + i) & (dmr::Engine::scopeSize - 1);
            const float l = proc.engine.scopeL[idx], r = proc.engine.scopeR[idx];
            scopePts[(size_t) i] = { (r - l) * 0.70710678f, (l + r) * 0.70710678f };   // mono = vertical
            peak = juce::jmax (peak, std::abs (l), std::abs (r));
        }
        scopeScale = juce::jmax (peak, scopeScale * 0.97f, 1e-4f);
        corrNow = proc.engine.meterCorr.load();
        // a setting moved: shorten the trend memory to ~0.5 s so the ribbon shows the change right away,
        // then it lengthens back to 6 s by itself
        double sig = 0; int idx = 1;
        for (auto* prm : proc.getParameters()) sig += prm->getValue() * (double) (idx++);
        if (sig != lastParamSig) { lastParamSig = sig; for (auto& nk : bN) nk = juce::jmin (nk, 15.0); }
        updateWidthSpectrum();
        corrHistory[(size_t) corrPos] = corrNow;
        corrPos = (corrPos + 1) % (int) corrHistory.size();
    }
    for (int s = 0; s < 2; ++s) abBtn[s].setToggleState (proc.currentAB == s, juce::dontSendNotification);
    copyBtn.setButtonText (proc.currentAB == 0 ? fr ("A → B") : fr ("B → A"));
    const int solo = (int) param ("solo");
    for (int b = 0; b < 3; ++b)
    {
        soloBtn[b].setToggleState (solo == b + 1, juce::dontSendNotification);
        soloBtn[b].setVisible (param ("single") < 0.5f);
    }

    const bool single = param ("single") > 0.5f;
    for (int b : { 0, 2 })
    {
        for (auto& k : bandKnobs[b]) { k.slider.setEnabled (! single); k.label.setEnabled (! single); k.slider.setAlpha (single ? 0.25f : 1.0f); k.label.setAlpha (single ? 0.25f : 1.0f); }
        autoBtn[b].setEnabled (! single); autoBtn[b].setAlpha (single ? 0.25f : 1.0f);
    }
    for (int k = 0; k < 2; ++k) { globalKnobs[k].slider.setEnabled (! single); globalKnobs[k].slider.setAlpha (single ? 0.25f : 1.0f); globalKnobs[k].label.setAlpha (single ? 0.25f : 1.0f); }
    const float phantomAlpha = param ("mode") > 0.5f ? 1.0f : 0.35f;
    for (int b = 1; b < 3; ++b) { bandKnobs[b][2].slider.setAlpha (phantomAlpha); bandKnobs[b][2].label.setAlpha (phantomAlpha); }

    const float thr = param ("thr");
    for (int i = 0; i < 3; ++i)
        tolBtn[i].setToggleState (std::abs (thr - tolValue[i]) < 0.005f, juce::dontSendNotification);

    const bool tips = param ("tips") > 0.5f;
    if (tips && tooltipWindow == nullptr) tooltipWindow = std::make_unique<juce::TooltipWindow> (this, 500);
    if (! tips && tooltipWindow != nullptr) tooltipWindow.reset();

    repaint();
}

juce::String MidRecoverView::bandRange (int b) const
{
    const float f1 = param ("f1"), f2 = juce::jmax (param ("f2"), f1 * 2.0f);
    if (b == 0) return fr ("sous ") + hzText (f1);
    if (b == 1) return hzText (f1) + fr (" – ") + hzText (f2);
    return fr ("au-dessus de ") + hzText (f2);
}

void MidRecoverView::resized()
{
    auto area = getLocalBounds().reduced (12, 0);
    auto header = area.removeFromTop (48).reduced (0, 10);
    tipsBtn.setBounds (header.removeFromRight (64));
    header.removeFromRight (10);
    monitorBox.setBounds (header.removeFromRight (170));
    header.removeFromRight (10);
    modeBox.setBounds (header.removeFromRight (130));
    header.removeFromRight (10);
    bypassBtn.setBounds (header.removeFromRight (80));
    header.removeFromRight (12);
    singleBtn.setBounds (header.removeFromRight (115));
    header.removeFromLeft (300);
    presetBox.setBounds (header.removeFromLeft (170));
    header.removeFromLeft (8);
    abBtn[0].setBounds (header.removeFromLeft (32));
    header.removeFromLeft (3);
    abBtn[1].setBounds (header.removeFromLeft (32));
    header.removeFromLeft (6);
    copyBtn.setBounds (header.removeFromLeft (64));

    tipsArea = area.removeFromBottom (138).withTrimmedBottom (10);
    area.removeFromBottom (8);

    analysisPanel = area.removeFromRight (250);
    area.removeFromRight (10);
    {
        auto a = analysisPanel.reduced (12, 10);
        a.removeFromTop (24);
        scopeArea = a.removeFromTop (196).withSizeKeepingCentre (196, 196);
        a.removeFromTop (26);
        widthArea = a.removeFromTop (132);
        a.removeFromTop (26);
        historyArea = a.withTrimmedBottom (18);
    }
    globalPanel = area.removeFromBottom (172);
    area.removeFromBottom (8);

    // ---- band panels
    const int gap = 10, pw = (area.getWidth() - 2 * gap) / 3;
    for (int b = 0; b < 3; ++b)
    {
        bandPanel[b] = area.removeFromLeft (pw);
        if (b < 2) area.removeFromLeft (gap);

        auto inner = bandPanel[b].reduced (10, 8);
        auto titleRow = inner.removeFromTop (34);
        autoBtn[b].setBounds (titleRow.removeFromRight (66).withSizeKeepingCentre (66, 24));
        titleRow.removeFromRight (4);
        soloBtn[b].setBounds (titleRow.removeFromRight (26).withSizeKeepingCentre (26, 22));
        inner.removeFromTop (4);

        meterArea[b] = inner.removeFromLeft (62).toFloat();
        inner.removeFromLeft (8);

        const int rowH = inner.getHeight() / 2;
        for (int r = 0; r < 2; ++r)
        {
            auto row = inner.removeFromTop (rowH);
            bandSection[b][r] = row;
            row.removeFromTop (16);   // section caption
            const int kw = row.getWidth() / 2;
            if (r == 1)   // centre row: Phantom alone, centred (nothing on the low band)
            {
                if (b == 0) continue;
                row = row.withSizeKeepingCentre (kw, row.getHeight());
            }
            for (int k = 0; k < (r == 1 ? 1 : 2); ++k)
            {
                auto cell = row.removeFromLeft (kw).reduced (4, 0);
                auto& kn = bandKnobs[b][r * 2 + k];
                kn.label.setBounds (cell.removeFromTop (15));
                kn.slider.setBounds (cell);
            }
        }
    }

    // ---- global panel: Crossover (2 knobs) | Mono Guard (tolerance) | Sortie (output + gain match)
    auto g = globalPanel.reduced (14, 8);
    g.removeFromTop (22);
    const int unit = (g.getWidth() - 2 * gap) / 9;
    const int span[3] = { 2, 4, 3 };
    for (int grp = 0; grp < 3; ++grp)
    {
        globalGroup[grp] = g.removeFromLeft (grp == 2 ? g.getWidth() : unit * span[grp]);
        if (grp < 2) g.removeFromLeft (gap);
        auto cell = globalGroup[grp].withTrimmedTop (16);
        if (grp == 0)
        {
            for (int k = 0; k < 2; ++k)
            {
                auto c = cell.removeFromLeft (unit).reduced (6, 0);
                globalKnobs[k].label.setBounds (c.removeFromTop (15));
                globalKnobs[k].slider.setBounds (c);
            }
        }
        else if (grp == 1)
        {
            cell.removeFromTop (22);
            auto row = cell.removeFromTop (34).reduced (0, 3);
            guardRow = row;
            row.removeFromLeft (78);
            const int bw = row.getWidth() / 3;
            for (int i = 0; i < 3; ++i)
                tolBtn[i].setBounds (row.removeFromLeft (bw).reduced (2, 0));
            cell.removeFromTop (8);
            guardHint = cell.removeFromTop (34);
        }
        else
        {
            auto c = cell.removeFromLeft (unit).reduced (6, 0);
            globalKnobs[2].label.setBounds (c.removeFromTop (15));
            globalKnobs[2].slider.setBounds (c);
            auto side = cell.reduced (10, 0);
            side.removeFromTop (34);
            gainMatchBtn.setBounds (side.removeFromTop (26).withWidth (130));
            gainMatchText = side.removeFromTop (20);
        }
    }

    for (auto& row : bandKnobs) for (auto& k : row) k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 16);
    for (auto& k : globalKnobs) k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 16);
}

void MidRecoverView::drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, const juce::String& sub)
{
    auto rf = r.toFloat();
    g.setColour (ui::faceHi.withAlpha (0.55f));
    g.fillRoundedRectangle (rf, 4.0f);
    g.setColour (ui::line.withAlpha (0.75f));
    g.drawRoundedRectangle (rf.reduced (0.5f), 4.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.6f));
    g.drawLine (rf.getX() + 4.0f, rf.getY() + 1.5f, rf.getRight() - 4.0f, rf.getY() + 1.5f, 1.0f);

    auto t = r.reduced (14, 9);
    g.setColour (ui::ink);
    g.setFont (ui::font (12.0f, 3, 0.22f));
    g.drawText (title, t.removeFromTop (16), juce::Justification::topLeft);
    if (sub.isNotEmpty())
    {
        g.setColour (ui::sub);
        g.setFont (ui::font (11.5f, 1));
        g.drawText (sub, t.removeFromTop (16), juce::Justification::topLeft);
    }
}

static void caption (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text, int lineFrom, int rightMargin = 0)
{
    g.setColour (ui::lineSoft);
    g.drawHorizontalLine (r.getY() + 7, (float) r.getX() + (float) lineFrom, (float) (r.getRight() - rightMargin));
    g.setColour (ui::sub);
    g.setFont (ui::font (9.5f, 3, 0.18f));
    g.drawText (text, r.getX(), r.getY(), lineFrom - 4, 14, juce::Justification::centredLeft);
}

void MidRecoverView::drawMeter (juce::Graphics& g, juce::Rectangle<float> r, int b)
{
    ui::drawDisplay (g, r);
    auto bar = barFor (b);
    auto nums = r.withTop (bar.getBottom() + 4.0f);
    auto yOf = [&] (float corr) { return bar.getY() + (1.0f - juce::jlimit (-1.0f, 1.0f, corr)) * 0.5f * bar.getHeight(); };

    g.setFont (ui::font (9.0f, 2));
    g.setColour (ui::dispSub);
    const float lx = r.getX() + 2.0f, lw = bar.getX() - r.getX() - 6.0f;
    g.drawText ("+1", juce::Rectangle<float> (lx, bar.getY() - 5, lw, 10), juce::Justification::right);
    g.drawText ("0",  juce::Rectangle<float> (lx, yOf (0) - 5, lw, 10), juce::Justification::right);
    g.drawText ("-1", juce::Rectangle<float> (lx, bar.getBottom() - 5, lw, 10), juce::Justification::right);

    g.setColour (ui::dispLine);
    g.drawRect (bar, 1.0f);
    const float yc = yOf (0.0f);
    g.drawHorizontalLine ((int) yc, bar.getX(), bar.getRight());

    const float yo = yOf (meterOut[b]);
    g.setColour ((meterOut[b] < 0 ? ui::warn : ui::good).withAlpha (0.92f));
    g.fillRect (juce::Rectangle<float> (bar.getX() + 5, juce::jmin (yc, yo), bar.getWidth() - 10, std::abs (yo - yc) + 1.0f));

    g.setColour (ui::amber);
    const float yt = yOf (param ("thr"));
    g.drawLine (bar.getX() - 3, yt, bar.getRight() + 3, yt, 1.4f);

    g.setColour (juce::Colours::white);
    const float yi = yOf (meterIn[b]);
    g.drawLine (bar.getX() - 5, yi, bar.getRight() + 5, yi, 1.6f);

    g.setFont (ui::font (10.0f, 2));
    g.setColour (ui::dispSub);
    g.drawText (juce::String ("in ") + juce::String (meterIn[b], 2), nums.removeFromTop (13), juce::Justification::centred);
    g.setColour (meterOut[b] < 0 ? ui::warn : ui::good);
    g.drawText (juce::String ("out ") + juce::String (meterOut[b], 2), nums.removeFromTop (13), juce::Justification::centred);
    if (param (juce::String ("auto_") + bandId[b]) > 0.5f)
    {
        g.setColour (meterAuto[b] > 0.005f ? ui::amber : ui::dispSub);
        g.drawText (meterAuto[b] > 0.005f ? juce::String ("guard -") + juce::String (juce::roundToInt (meterAuto[b] * 100)) + "%" : juce::String ("guard"),
                    nums.removeFromTop (13), juce::Justification::centred);
    }

    // Mono Guard reduction gauge (grows downward, like gain reduction)
    auto gr = juce::Rectangle<float> (bar.getRight() + 6.0f, bar.getY(), 4.0f, bar.getHeight());
    g.setColour (ui::dispLine);
    g.fillRect (gr);
    if (meterAuto[b] > 0.002f)
    {
        g.setColour (ui::amber);
        g.fillRect (gr.withHeight (gr.getHeight() * juce::jlimit (0.0f, 1.0f, meterAuto[b])));
    }
}

void MidRecoverView::drawTips (juce::Graphics& g, juce::Rectangle<int> r)
{
    ui::drawDisplay (g, r.toFloat(), 4.0f);
    r = r.reduced (14, 9);
    g.setFont (ui::font (13.0f, 2));
    const juce::Colour textCol = ui::dispInk, dim = ui::dispSub, amber (0xffeab56a), warn (0xffef6d5f);

    if (param ("tips") < 0.5f)
    {
        g.setColour (dim);
        g.drawText (fr ("Tips désactivés."), r, juce::Justification::centredLeft);
        return;
    }

    auto line = [&] (const juce::String& s, juce::Colour c)
    {
        g.setColour (c);
        g.drawFittedText (s, r.removeFromTop (21), juce::Justification::centredLeft, 1, 0.9f);   // shrinks slightly rather than cutting
    };

    const bool single = param ("single") > 0.5f;
    int db = single ? 1 : 0;
    if (! single) for (int b = 1; b < 3; ++b) if (meterIn[b] < meterIn[db]) db = b;
    const float ci = meterIn[db];
    const float thr = param ("thr");
    const juce::String ciTxt = juce::String (ci, 2);
    const juce::String dName = single ? fr ("Spectre complet") : fr (bandFr[db]);

    if (param ("bypass") > 0.5f)
        line (fr ("BYPASS : tu écoutes le signal d'origine (latence compensée). Désactive Bypass pour réentendre le traitement."), warn);
    else if ((int) param ("solo") > 0 && ! single)
        line (fr ("SOLO ") + fr (bandFr[(int) param ("solo") - 1]) + fr (" : seule cette bande est écoutée, traitée, sans le phantom center."), juce::Colour (0xfff0c46a));
    else
    line (single ? fr ("Diagnostic en single band — survole un réglage pour son aide.") : fr ("Diagnostic de la bande la moins compatible mono — survole un réglage pour son aide."), amber);
    if (ci < 0)
        line (dName + fr (" : corrélation négative (") + ciTxt + fr ("), contenu en opposition de phase. Essaie Width 30-60 % avec Recover 100 %, ou coche Guard."), textCol);
    else if (ci < thr)
        line (dName + fr (" : corrélation faible (") + ciTxt + fr ("), risque de perte en mono. Coche Guard (tolérance Équilibré), ou Width 70-90 %."), textCol);
    else if (! single && meterIn[0] < 0.9f)
        line (fr ("Grave encore large (") + juce::String (meterIn[0], 2) + fr (") : un grave mono (Width 0-20 %) rend le bas plus solide et compatible vinyle."), textCol);
    else
        line (fr ("Toutes les bandes sont compatibles mono, rien à corriger."), textCol);

    {
        int gb = -1; bool anyGuard = false;
        for (int b = 0; b < 3; ++b)
            if ((! single || b == 1) && param (juce::String ("auto_") + bandId[b]) > 0.5f)
            {
                anyGuard = true;
                if (gb < 0 || meterAuto[b] > meterAuto[gb]) gb = b;
            }
        const juce::Colour gc (0xffe9c68f);
        if (gb >= 0 && meterAuto[gb] > 0.01f)
            line ((single ? fr ("Spectre complet") : fr (bandFr[gb])) + fr (" : Guard rétrécit de ") + juce::String (juce::roundToInt (meterAuto[gb] * 100))
                  + fr (" % pour tenir la tolérance ") + toleranceName() + ".", gc);
        else if (anyGuard)
            line (fr ("Mono Guard actif (tolérance ") + toleranceName() + fr (") : rien à corriger pour l'instant."), gc);
        else
            line (fr ("Mono Guard : coche Guard sur une bande pour la protéger. Fais glisser le trait ambre d'un vumètre pour la tolérance."), gc);
    }

    const bool linear = param ("mode") > 0.5f;
    const bool phantomUsed = param ("phantom_mid") != 0 || param ("phantom_high") != 0 || (int) param ("monitor") == 3;
    if (! linear && phantomUsed)
        line (fr ("Phantom center : actif uniquement en mode Linear phase."), ui::cool);
    else
        line (fr ("Phantom center : vérifie l'extraction en Monitor > Phantom center only. En mastering, 0,3 à 1,5 dB suffisent."), ui::cool);

    line (linear ? fr ("Linear phase : latence ") + juce::String (1000.0 * proc.engine.latency() / proc.currentSampleRate, 1)
                       + fr (" ms compensée par le DAW, léger pré-écho possible sur les transitoires.")
                 : fr ("Zero latency : sortie identique au bit près quand tous les réglages sont au neutre."), dim);
}

void MidRecoverView::paint (juce::Graphics& g)
{
    // faceplate with a very soft vertical gradient
    g.setGradientFill (juce::ColourGradient (ui::face.brighter (0.03f), 0, 0, ui::face.darker (0.04f), 0, (float) getHeight(), false));
    g.fillAll();
    g.setColour (ui::lineSoft);
    g.drawHorizontalLine (47, 12.0f, (float) getWidth() - 12.0f);
    g.setColour (juce::Colours::white.withAlpha (0.6f));
    g.drawHorizontalLine (48, 12.0f, (float) getWidth() - 12.0f);

    {
        auto f1 = ui::font (15.0f, 3, 0.30f), f2 = ui::font (15.0f, 0, 0.30f);
        const float w1 = juce::GlyphArrangement::getStringWidth (f1, "DVIANCE");
        const float w2 = juce::GlyphArrangement::getStringWidth (f2, "MID RECOVER");
        g.setColour (ui::ink);
        g.setFont (f1);
        g.drawText ("DVIANCE", 16, 12, (int) w1 + 8, 24, juce::Justification::centredLeft);
        g.setColour (ui::sub);
        g.setFont (f2);
        g.drawText ("MID RECOVER", 16 + (int) w1 + 10, 12, (int) w2 + 8, 24, juce::Justification::centredLeft);
        g.setColour (ui::faint);
        g.setFont (ui::font (10.0f, 1));
        g.drawText (juce::String ("v") + JucePlugin_VersionString, 16 + (int) (w1 + w2) + 20, 17, 50, 16, juce::Justification::centredLeft);
    }

    const char* sectionName[2] = { "IMAGE", "CENTRE" };
    const bool single = param ("single") > 0.5f;
    for (int b = 0; b < 3; ++b)
    {
        if (single && b != 1)
        {
            drawPanel (g, bandPanel[b], bandTitle[b], fr ("inactif en single band"));
            g.setColour (ui::face.withAlpha (0.6f));
            g.fillRoundedRectangle (bandPanel[b].toFloat(), 4.0f);
            continue;
        }
        drawPanel (g, bandPanel[b], single ? juce::String ("FULL") : juce::String (bandTitle[b]), single ? fr ("spectre complet") : bandRange (b));
        for (int r = 0; r < 2; ++r)
            caption (g, bandSection[b][r], sectionName[r], 54);
        if (b == 0 && ! single)
        {
            g.setColour (ui::faint);
            g.setFont (ui::font (11.0f, 1));
            g.drawFittedText (fr ("Pas de phantom center dans le grave : le bas reste intact."),
                              bandSection[0][1].withTrimmedTop (24).reduced (10, 0), juce::Justification::centredTop, 2, 0.95f);
        }
        drawMeter (g, meterArea[b], b);
    }

    drawPanel (g, globalPanel, "GLOBAL", {});
    const char* groupName[3] = { "CROSSOVER", "MONO GUARD", "SORTIE" };
    for (int grp = 0; grp < 3; ++grp)
        caption (g, globalGroup[grp], groupName[grp], 84);
    g.setFont (ui::font (12.0f, 2));
    g.setColour (ui::ink);
    g.drawText (fr ("Tolérance"), guardRow.withWidth (76), juce::Justification::centredLeft);
    g.setColour (ui::sub);
    g.setFont (ui::font (11.0f, 1));
    g.drawFittedText (fr ("Correction lente et invisible qui suit le morceau. Réglage fin : fais glisser le trait ambre d'un vumètre."),
                      guardHint.withTrimmedLeft (2), juce::Justification::topLeft, 2, 0.95f);
    if (param ("gainmatch") > 0.5f)
    {
        g.setColour (std::abs (gainMatchDb) > 0.05f ? ui::amberInk : ui::sub);
        g.setFont (ui::font (11.5f, 2));
        g.drawText (juce::String (gainMatchDb, 1).replaceCharacter ('.', ',') + " dB", gainMatchText.withTrimmedLeft (20), juce::Justification::centredLeft);
    }
    if (toleranceName() == fr ("Perso"))
    {
        g.setColour (ui::amberInk);
        g.setFont (ui::font (10.5f, 2));
        g.drawText (fr ("Perso ") + juce::String (param ("thr"), 2).replaceCharacter ('.', ','),
                    globalGroup[1].getRight() - 90, globalGroup[1].getY(), 90, 14, juce::Justification::centredRight);
    }

    drawAnalysis (g);
    drawTips (g, tipsArea);
}

void MidRecoverView::updateWidthSpectrum()
{
    // complex spectra of L and R over the last 4096 output samples
    const int w = proc.engine.scopeWrite.load();
    if (w == lastScopeWrite) return;   // transport stopped: nothing new, the trend stays on screen
    lastScopeWrite = w;
    std::fill (fftL.begin(), fftL.end(), 0.0f);
    std::fill (fftR.begin(), fftR.end(), 0.0f);
    for (int i = 0; i < 4096; ++i)
    {
        const int idx = (w - 4096 + i) & (dmr::Engine::scopeSize - 1);
        fftL[(size_t) i] = proc.engine.scopeL[idx] * fftWin[(size_t) i];
        fftR[(size_t) i] = proc.engine.scopeR[idx] * fftWin[(size_t) i];
    }
    widthFft.performRealOnlyForwardTransform (fftL.data(), true);
    widthFft.performRealOnlyForwardTransform (fftR.data(), true);

    const double sr = proc.currentSampleRate > 0 ? proc.currentSampleRate : 48000.0;

    // frame level: below about -70 dBFS (silence, reverb tail end, stopped transport) nothing is integrated
    double frameTot = 0;
    for (int i = 1; i < 2048; ++i)
        frameTot += fftL[(size_t) (2 * i)] * fftL[(size_t) (2 * i)] + fftL[(size_t) (2 * i + 1)] * fftL[(size_t) (2 * i + 1)]
                  + fftR[(size_t) (2 * i)] * fftR[(size_t) (2 * i)] + fftR[(size_t) (2 * i + 1)] * fftR[(size_t) (2 * i + 1)];
    constexpr double winPower = 4096.0 * 0.375;   // Hann window, sum of w^2
    if (frameTot / (winPower * 4096.0) < 1e-7) return;

    // trend over ~6 s (at the 30 Hz refresh). Each frame is normalised by the band's own power, so a kick
    // or a loud chorus no longer drags the whole picture for seconds: every moment counts the same.
    const double aTrend = 1.0 - std::exp (-1.0 / (30.0 * 6.0));
    for (int k = 0; k < ribbonBands; ++k)
    {
        const double f0 = 20.0 * std::pow (1000.0, (double) k / ribbonBands), f1 = 20.0 * std::pow (1000.0, (double) (k + 1) / ribbonBands);
        int b0 = (int) std::floor (f0 * 4096.0 / sr), b1 = (int) std::ceil (f1 * 4096.0 / sr);
        b0 = juce::jlimit (1, 2047, b0); b1 = juce::jlimit (b0 + 1, 2048, b1);
        double pl = 0, pr = 0, re = 0, im = 0;
        for (int i = b0; i < b1; ++i)
        {
            const double lr = fftL[(size_t) (2 * i)], li = fftL[(size_t) (2 * i + 1)];
            const double rr = fftR[(size_t) (2 * i)], ri = fftR[(size_t) (2 * i + 1)];
            pl += lr * lr + li * li; pr += rr * rr + ri * ri;
            re += lr * rr + li * ri;           // L . conj(R)
            im += li * rr - lr * ri;
        }
        const double tot = pl + pr;
        if (tot < frameTot * 1e-6) continue;   // band 60 dB under the frame: no information, keep the trend
        pl /= tot; pr /= tot; re /= tot; im /= tot;
        // running mean until ~6 s of material has been seen, then a 6 s exponential trend
        auto& nk = bN[(size_t) k];
        nk = juce::jmin (nk + 1.0, 1.0 / aTrend);
        const double a = 1.0 / nk;
        bPL[(size_t) k] += (pl - bPL[(size_t) k]) * a; bPR[(size_t) k] += (pr - bPR[(size_t) k]) * a;
        bRe[(size_t) k] += (re - bRe[(size_t) k]) * a; bIm[(size_t) k] += (im - bIm[(size_t) k]) * a;
    }
}

void MidRecoverView::drawWidthSpectrum (juce::Graphics& g)
{
    // stereo ribbon: centre = pan (up = left, down = right), thickness = 1 - coherence (wide / decorrelated),
    // colour = phase (cream in phase, red towards opposition)
    auto w = widthArea.toFloat();
    ui::drawDisplay (g, w);
    auto in = w.reduced (16.0f, 6.0f).withTrimmedBottom (10.0f);
    const float y0 = in.getCentreY(), half = in.getHeight() * 0.5f;
    auto xOf = [&] (double f) { return in.getX() + (float) (std::log (f / 20.0) / std::log (1000.0)) * in.getWidth(); };

    g.setColour (ui::dispLine);
    for (double f : { 100.0, 1000.0, 10000.0 }) g.drawVerticalLine ((int) xOf (f), in.getY(), in.getBottom());
    g.drawHorizontalLine ((int) y0, in.getX(), in.getRight());
    g.setColour (ui::dispSub);
    g.setFont (ui::font (9.0f, 2));
    g.drawText ("L", juce::Rectangle<float> (w.getX() + 3, in.getY() - 1, 10, 10), juce::Justification::centred);
    g.drawText ("R", juce::Rectangle<float> (w.getX() + 3, in.getBottom() - 9, 10, 10), juce::Justification::centred);

    if (param ("single") < 0.5f)
    {
        g.setColour (ui::amber.withAlpha (0.5f));
        for (auto id : { "f1", "f2" })
        {
            const float f = id[1] == '1' ? param ("f1") : juce::jmax (param ("f2"), param ("f1") * 2.0f);
            const float x = xOf (f);
            for (float y = in.getY(); y < in.getBottom(); y += 4.0f) g.drawVerticalLine ((int) x, y, juce::jmin (y + 2.0f, in.getBottom()));
        }
    }

    // one continuous ribbon showing the overall tendency across the spectrum, not band-by-band detail.
    // For each display point the band trends are pooled over about one octave either side (Gaussian on
    // log frequency) BEFORE pan / coherence / phase are derived: local fluctuations average out instead of
    // being drawn. Small pan offsets are treated as centred, so a healthy mix gives a calm, straight ribbon.
    constexpr int points = 25;
    constexpr double sigmaOct = 1.0;
    const double bandsPerOct = ribbonBands / (std::log2 (1000.0));
    std::vector<float> xs, cs, ts, phs;
    for (int q = 0; q < points; ++q)
    {
        const double kc = (ribbonBands - 1) * (double) q / (points - 1);
        double pl = 0, pr = 0, re = 0, im = 0, wsum = 0;
        for (int k = 0; k < ribbonBands; ++k)
        {
            if (bPL[(size_t) k] + bPR[(size_t) k] <= 1e-10) continue;
            const double d = (k - kc) / (sigmaOct * bandsPerOct), wk = std::exp (-0.5 * d * d);
            pl += wk * bPL[(size_t) k]; pr += wk * bPR[(size_t) k]; re += wk * bRe[(size_t) k]; im += wk * bIm[(size_t) k]; wsum += wk;
        }
        const double tot = pl + pr;
        float c = y0, t = 0.6f, ph = 1.0f;
        if (wsum > 1e-6 && tot > 1e-10)
        {
            const double cross2 = re * re + im * im;
            const double coh = (pl > 0 && pr > 0) ? juce::jlimit (0.0, 1.0, cross2 / (pl * pr)) : 1.0;
            double pan = (pl - pr) / tot;                                        // +1 left ... -1 right
            const double dead = 0.1;                                             // ~ +-0.9 dB: centred
            pan = pan > 0 ? juce::jmax (0.0, pan - dead) / (1 - dead) : -juce::jmax (0.0, -pan - dead) / (1 - dead);
            c = y0 - (float) pan * half * 0.5f;
            t = juce::jmax (0.6f, (float) std::sqrt (1.0 - coh) * half * 0.48f);
            ph = (float) (2.0 * re / tot);                                      // correlation: 1 in phase, -1 opposed
        }
        xs.push_back (in.getX() + in.getWidth() * (float) ((kc + 0.5) / ribbonBands));
        cs.push_back (c); ts.push_back (t); phs.push_back (ph);
    }

    std::vector<float> top (xs.size()), bot (xs.size());
    for (size_t i = 0; i < xs.size(); ++i) { top[i] = cs[i] - ts[i]; bot[i] = cs[i] + ts[i]; }
    auto curveThrough = [&] (juce::Path& p, const std::vector<float>& y, bool forward)
    {
        const int n = (int) xs.size();
        for (int s = 0; s < n - 1; ++s)
        {
            const int i = forward ? s : n - 1 - s, j = forward ? i + 1 : i - 1;
            const float mx = 0.5f * (xs[(size_t) i] + xs[(size_t) j]), my = 0.5f * (y[(size_t) i] + y[(size_t) j]);
            p.quadraticTo (xs[(size_t) i], y[(size_t) i], mx, my);
        }
        const int last = forward ? n - 1 : 0;
        p.lineTo (xs[(size_t) last], y[(size_t) last]);
    };
    juce::Path ribbon;
    ribbon.startNewSubPath (xs.front(), top.front());
    curveThrough (ribbon, top, true);
    ribbon.lineTo (xs.back(), bot.back());
    curveThrough (ribbon, bot, false);
    ribbon.closeSubPath();

    juce::ColourGradient grad (ui::good, xs.front(), 0, ui::good, xs.back(), 0, false);
    for (size_t i = 0; i < xs.size(); ++i)
    {
        const float redness = juce::jlimit (0.0f, 1.0f, (-phs[i] - 0.08f) * 2.5f);   // only real phase opposition turns red
        grad.addColour ((double) i / (double) (xs.size() - 1), ui::good.interpolatedWith (ui::warn, redness).withAlpha (0.9f));
    }
    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (in.expanded (0, 5).toNearestInt());
        g.setGradientFill (grad);
        g.fillPath (ribbon);
    }

    g.setColour (ui::dispSub);
    g.setFont (ui::font (8.5f, 2));
    for (auto [f, t] : { std::pair<double, const char*> { 100.0, "100" }, { 1000.0, "1k" }, { 10000.0, "10k" } })
        g.drawText (t, juce::Rectangle<float> (xOf (f) - 12.0f, in.getBottom() + 1.0f, 24.0f, 9.0f), juce::Justification::centred);
}

void MidRecoverView::drawAnalysis (juce::Graphics& g)
{
    drawPanel (g, analysisPanel, "ANALYSE", {});

    // ---- vectorscope
    auto s = scopeArea.toFloat();
    ui::drawDisplay (g, s);
    const auto c = s.getCentre();
    const float rad = s.getWidth() * 0.5f;
    g.setColour (ui::dispLine);
    g.drawLine (c.x, s.getY() + 4, c.x, s.getBottom() - 4, 1.0f);
    g.drawLine (s.getX() + 4, c.y, s.getRight() - 4, c.y, 1.0f);
    g.drawLine (c.x - rad * 0.68f, c.y - rad * 0.68f, c.x + rad * 0.68f, c.y + rad * 0.68f, 1.0f);
    g.drawLine (c.x + rad * 0.68f, c.y - rad * 0.68f, c.x - rad * 0.68f, c.y + rad * 0.68f, 1.0f);
    g.setColour (ui::dispSub);
    g.setFont (ui::font (9.5f, 2));
    g.drawText ("M", juce::Rectangle<float> (c.x + 3, s.getY() + 4, 12, 11), juce::Justification::centredLeft);
    g.drawText ("L", juce::Rectangle<float> (c.x - rad * 0.80f - 6, c.y - rad * 0.80f - 6, 12, 12), juce::Justification::centred);
    g.drawText ("R", juce::Rectangle<float> (c.x + rad * 0.80f - 6, c.y - rad * 0.80f - 6, 12, 12), juce::Justification::centred);
    g.drawText ("S", juce::Rectangle<float> (s.getRight() - 15, c.y - 14, 12, 12), juce::Justification::centred);

    const float k = rad * 0.88f / (scopeScale * 1.41421356f);
    g.setColour (ui::good.withAlpha (0.32f));
    for (auto& p : scopePts)
    {
        const float x = juce::jlimit (s.getX() + 2.0f, s.getRight() - 3.5f, c.x + p.x * k);
        const float y = juce::jlimit (s.getY() + 2.0f, s.getBottom() - 3.5f, c.y - p.y * k);
        g.fillRect (x, y, 1.5f, 1.5f);
    }

    // ---- width per frequency
    caption (g, widthArea.withY (widthArea.getY() - 20).withHeight (14), fr ("STÉRÉO — TENDANCE 6 S"), 158);
    drawWidthSpectrum (g);

    // ---- correlation history (5 s)
    auto h = historyArea.toFloat();
    caption (g, historyArea.withY (historyArea.getY() - 20).withHeight (14), fr ("CORRÉLATION — 5 S"), 138, 40);
    g.setColour (corrNow < 0 ? ui::warn.darker (0.2f) : ui::ink);
    g.setFont (ui::font (10.5f, 3));
    g.drawText (juce::String (corrNow, 2), juce::Rectangle<float> (h.getX(), h.getY() - 20, h.getWidth(), 14), juce::Justification::centredRight);

    ui::drawDisplay (g, h);
    auto yOf = [&] (float v) { return h.getY() + 4.0f + (1.0f - juce::jlimit (-1.0f, 1.0f, v)) * 0.5f * (h.getHeight() - 8.0f); };
    g.setColour (ui::dispLine);
    g.drawHorizontalLine ((int) yOf (0), h.getX() + 3, h.getRight() - 3);
    g.setColour (ui::amber.withAlpha (0.8f));
    g.drawHorizontalLine ((int) yOf (param ("thr")), h.getX() + 3, h.getRight() - 3);
    g.setColour (ui::dispSub);
    g.setFont (ui::font (8.5f, 2));
    g.drawText ("+1", juce::Rectangle<float> (h.getX() + 4, h.getY() + 3, 20, 10), juce::Justification::left);
    g.drawText ("-1", juce::Rectangle<float> (h.getX() + 4, h.getBottom() - 13, 20, 10), juce::Justification::left);

    const int n = (int) corrHistory.size();
    for (int i = 1; i < n; ++i)
    {
        const float v0 = corrHistory[(size_t) ((corrPos + i - 1) % n)], v1 = corrHistory[(size_t) ((corrPos + i) % n)];
        const float x0 = h.getX() + 3 + (h.getWidth() - 6) * (float) (i - 1) / (float) (n - 1);
        const float x1 = h.getX() + 3 + (h.getWidth() - 6) * (float) i / (float) (n - 1);
        g.setColour (v1 < 0 ? ui::warn : ui::good);
        g.drawLine (x0, yOf (v0), x1, yOf (v1), 1.5f);
    }
    g.setColour (ui::sub);
    g.setFont (ui::font (10.0f, 1));
    g.drawText (fr ("ce que tu entends, en stéréo"), juce::Rectangle<float> (h.getX(), h.getBottom() + 4, h.getWidth(), 12), juce::Justification::centredLeft);
}
