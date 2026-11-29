#include "PluginEditor.h"

namespace
{
juce::String fr (const char* s) { return juce::String::fromUTF8 (s); }

const char* bandId[3] = { "low", "mid", "high" };
const char* bandTitle[3] = { "LOW", "MID", "HIGH" };
const char* bandFr[3] = { "Grave", "Médium", "Aigu" };

const juce::Colour bg (0xff151517), panel (0xff1f1f23), accent (0xff4fd1a1), warn (0xffe0443a),
                   amber (0xffd9902a), textCol (0xffe6e6e6), dim (0xff8a8a90);

constexpr int W = 1020, H = 712;
const float tolValue[3] = { 0.5f, 0.3f, 0.0f };
const char* tolName[3] = { "Strict", "Équilibré", "Large" };
const char* reacName[3] = { "Lente", "Moyenne", "Rapide" };

juce::String hzText (float f) { return f >= 1000.0f ? juce::String (f / 1000.0f, 1).replaceCharacter ('.', ',') + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; }
}

MidRecoverEditor::MidRecoverEditor (MidRecoverProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    lnf.setColourScheme (juce::LookAndFeel_V4::getMidnightColourScheme());
    lnf.setColour (juce::Slider::rotarySliderFillColourId, accent);
    lnf.setColour (juce::Slider::thumbColourId, textCol);
    lnf.setColour (juce::ResizableWindow::backgroundColourId, bg);
    setLookAndFeel (&lnf);

    const char* knobId[4] = { "width", "recover", "center", "phantom" };
    const char* knobTitle[4] = { "Width", "Recover", "Center", "Phantom" };
    const char* knobTip[4] = {
        "Largeur de la bande. Sous 100 %, le Side est réduit ; au-dessus, la bande est élargie.",
        "Jusqu'à 100 % : replie dans le Mid le Side retiré par Width ou Guard. Au-delà (jusqu'à 200 %) : renforce en mono ce qui s'y annule, même à Width 100 %. Une source simplement pannée ne prend jamais de niveau.",
        "Gain du Mid de la bande, façon Waves Center : avance ou recule ce qui est commun aux deux canaux.",
        "Gain du centre fantôme : ne touche que ce qui arrive au même niveau et en phase des deux côtés (voix, kick, snare, basse). Actif en mode Linear phase. Mastering : 0,3 à 1,5 dB."
    };

    for (int b = 0; b < 3; ++b)
    {
        for (int k = 0; k < 4; ++k)
            setupKnob (bandKnobs[b][k], juce::String (knobId[k]) + "_" + bandId[b], knobTitle[k], fr (knobTip[k]));

        autoBtn[b].setButtonText ("Guard");
        autoBtn[b].setTooltip (fr ("Mono Guard : protège la bande contre les pertes en mono. Si sa compatibilité passe sous la tolérance (trait orange), elle est rétrécie et repliée dans le centre automatiquement."));
        addAndMakeVisible (autoBtn[b]);
        autoAtt[b] = std::make_unique<ButtonAtt> (proc.apvts, juce::String ("auto_") + bandId[b], autoBtn[b]);
    }

    setupKnob (globalKnobs[0], "f1", "Low/Mid", fr ("Fréquence de séparation grave / médium."));
    setupKnob (globalKnobs[1], "f2", "Mid/High", fr ("Fréquence de séparation médium / aigu."));
    setupKnob (globalKnobs[2], "focus", "Focus", fr ("Sélectivité du phantom center. Monte-le si des éléments latéraux s'entendent en Monitor > Phantom center only."));
    setupKnob (globalKnobs[3], "transient", "Transients", fr ("Transient protect : empêche le phantom center d'accentuer les attaques (consonnes, plosives, frappes). Le gain suit le niveau tenu de la voix au lieu de ses crêtes. 0 % : comportement brut ; 50 à 100 % recommandé en mastering."));
    setupKnob (globalKnobs[4], "out", "Output", fr ("Gain de sortie."));

    const char* tolTip[3] = {
        "Strict : protège tôt et garde une image serrée (radio, club, vinyle).",
        "Équilibré : n'intervient que sur ce qui pose vraiment problème en mono.",
        "Large : laisse beaucoup de liberté, ne rattrape que les annulations franches." };
    const char* reacTip[3] = {
        "Lente : correction invisible qui suit le morceau. Idéal en mastering.",
        "Moyenne : bon compromis en mix.",
        "Rapide : attrape les effets stéréo ponctuels ; l'image peut bouger." };
    for (int i = 0; i < 3; ++i)
    {
        tolBtn[i].setButtonText (fr (tolName[i]));
        tolBtn[i].setTooltip (fr (tolTip[i]) + fr (" Réglage fin : fais glisser le trait orange d'un vumètre."));
        tolBtn[i].onClick = [this, i] { setParam ("thr", tolValue[i]); };
        reacBtn[i].setButtonText (fr (reacName[i]));
        reacBtn[i].setTooltip (fr (reacTip[i]));
        reacBtn[i].onClick = [this, i] { setParam ("reaction", (float) i); };
        for (auto* btn : { &tolBtn[i], &reacBtn[i] })
        {
            btn->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a2a30));
            btn->setColour (juce::TextButton::buttonOnColourId, amber.withAlpha (0.85f));
            btn->setColour (juce::TextButton::textColourOnId, juce::Colours::black);
            btn->setColour (juce::TextButton::textColourOffId, textCol);
            addAndMakeVisible (*btn);
        }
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

    setSize (W, H);
    startTimerHz (30);
}

MidRecoverEditor::~MidRecoverEditor()
{
    stopTimer();
    tooltipWindow.reset();
    setLookAndFeel (nullptr);
}

void MidRecoverEditor::setupKnob (Knob& k, const juce::String& paramId, const juce::String& title, const juce::String& tip)
{
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    k.slider.setTooltip (tip);
    addAndMakeVisible (k.slider);
    k.label.setText (title, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setColour (juce::Label::textColourId, dim);
    k.label.setFont (juce::FontOptions (13.0f));
    addAndMakeVisible (k.label);
    k.att = std::make_unique<SliderAtt> (proc.apvts, paramId, k.slider);
}

float MidRecoverEditor::param (const juce::String& id) const
{
    return proc.apvts.getRawParameterValue (id)->load();
}

void MidRecoverEditor::setParam (const juce::String& id, float value)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
    }
}

juce::String MidRecoverEditor::toleranceName() const
{
    const float t = param ("thr");
    for (int i = 0; i < 3; ++i)
        if (std::abs (t - tolValue[i]) < 0.005f) return fr (tolName[i]);
    return fr ("Perso");
}

juce::Rectangle<float> MidRecoverEditor::barFor (int b) const
{
    auto area = meterArea[b];
    area.removeFromBottom (32);
    return area.withSizeKeepingCentre (26.0f, area.getHeight() - 8.0f);
}

void MidRecoverEditor::setThrFromY (float y, int b)
{
    const auto bar = barFor (b);
    const float corr = juce::jlimit (-0.5f, 0.9f, 1.0f - 2.0f * (y - bar.getY()) / bar.getHeight());
    if (auto* prm = proc.apvts.getParameter ("thr"))
        prm->setValueNotifyingHost (prm->convertTo0to1 (std::round (corr * 100.0f) / 100.0f));
}

void MidRecoverEditor::mouseMove (const juce::MouseEvent& e)
{
    bool over = false;
    for (int b = 0; b < 3; ++b)
        if (barFor (b).expanded (10.0f, 4.0f).contains (e.position)) over = true;
    setMouseCursor (over ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

void MidRecoverEditor::mouseDown (const juce::MouseEvent& e)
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

void MidRecoverEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (dragBand >= 0) setThrFromY (e.position.y, dragBand);
}

void MidRecoverEditor::mouseUp (const juce::MouseEvent&)
{
    if (dragBand >= 0)
        if (auto* prm = proc.apvts.getParameter ("thr")) prm->endChangeGesture();
    dragBand = -1;
}

void MidRecoverEditor::timerCallback()
{
    for (int b = 0; b < 3; ++b)
    {
        meterIn[b] = proc.engine.meterIn[b].load();
        meterOut[b] = proc.engine.meterOut[b].load();
        meterAuto[b] = proc.engine.meterAuto[b].load();
    }

    gainMatchDb = proc.engine.meterGainMatchDb.load();

    const bool single = param ("single") > 0.5f;
    for (int b : { 0, 2 })
    {
        for (auto& k : bandKnobs[b]) { k.slider.setEnabled (! single); k.label.setEnabled (! single); k.slider.setAlpha (single ? 0.25f : 1.0f); k.label.setAlpha (single ? 0.25f : 1.0f); }
        autoBtn[b].setEnabled (! single); autoBtn[b].setAlpha (single ? 0.25f : 1.0f);
    }
    for (int k = 0; k < 2; ++k) { globalKnobs[k].slider.setEnabled (! single); globalKnobs[k].slider.setAlpha (single ? 0.25f : 1.0f); globalKnobs[k].label.setAlpha (single ? 0.25f : 1.0f); }
    const float phantomAlpha = param ("mode") > 0.5f ? 1.0f : 0.35f;
    for (int b = 0; b < 3; ++b) { bandKnobs[b][3].slider.setAlpha (phantomAlpha); bandKnobs[b][3].label.setAlpha (phantomAlpha); }
    for (int k = 2; k <= 3; ++k) { globalKnobs[k].slider.setAlpha (phantomAlpha); globalKnobs[k].label.setAlpha (phantomAlpha); }

    const float thr = param ("thr");
    const int reaction = (int) param ("reaction");
    for (int i = 0; i < 3; ++i)
    {
        tolBtn[i].setToggleState (std::abs (thr - tolValue[i]) < 0.005f, juce::dontSendNotification);
        reacBtn[i].setToggleState (reaction == i, juce::dontSendNotification);
    }

    const bool tips = param ("tips") > 0.5f;
    if (tips && tooltipWindow == nullptr) tooltipWindow = std::make_unique<juce::TooltipWindow> (this, 500);
    if (! tips && tooltipWindow != nullptr) tooltipWindow.reset();

    repaint();
}

juce::String MidRecoverEditor::bandRange (int b) const
{
    const float f1 = param ("f1"), f2 = juce::jmax (param ("f2"), f1 * 2.0f);
    if (b == 0) return fr ("sous ") + hzText (f1);
    if (b == 1) return hzText (f1) + fr (" – ") + hzText (f2);
    return fr ("au-dessus de ") + hzText (f2);
}

void MidRecoverEditor::resized()
{
    auto area = getLocalBounds().reduced (12, 0);
    auto header = area.removeFromTop (48).reduced (0, 10);
    tipsBtn.setBounds (header.removeFromRight (64));
    header.removeFromRight (10);
    monitorBox.setBounds (header.removeFromRight (180));
    header.removeFromRight (10);
    modeBox.setBounds (header.removeFromRight (140));
    header.removeFromRight (14);
    singleBtn.setBounds (header.removeFromRight (120));

    tipsArea = area.removeFromBottom (126).withTrimmedBottom (10);
    area.removeFromBottom (8);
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
            for (int k = 0; k < 2; ++k)
            {
                auto cell = row.removeFromLeft (kw).reduced (4, 0);
                auto& kn = bandKnobs[b][r * 2 + k];
                kn.label.setBounds (cell.removeFromTop (15));
                kn.slider.setBounds (cell);
            }
        }
    }

    // ---- global panel: Crossover (2) | Mono Guard (3) | Phantom (1) | Sortie (1)
    auto g = globalPanel.reduced (14, 8);
    g.removeFromTop (22);
    const int unit = (g.getWidth() - 3 * gap) / 9;
    const int span[4] = { 2, 3, 2, 2 };
    int knob = 0;
    for (int grp = 0; grp < 4; ++grp)
    {
        globalGroup[grp] = g.removeFromLeft (unit * span[grp]);
        if (grp < 3) g.removeFromLeft (gap);
        auto cell = globalGroup[grp].withTrimmedTop (16);
        if (grp == 1)
        {
            cell.removeFromTop (8);
            for (int r = 0; r < 2; ++r)
            {
                auto row = cell.removeFromTop (34).reduced (0, 3);
                guardRow[r] = row;
                row.removeFromLeft (78);
                const int bw = row.getWidth() / 3;
                for (int i = 0; i < 3; ++i)
                    (r == 0 ? tolBtn[i] : reacBtn[i]).setBounds (row.removeFromLeft (bw).reduced (2, 0));
                cell.removeFromTop (6);
            }
            continue;
        }
        if (grp == 3)
        {
            auto c = cell.removeFromLeft (unit).reduced (6, 0);
            globalKnobs[knob].label.setBounds (c.removeFromTop (15));
            globalKnobs[knob].slider.setBounds (c);
            ++knob;
            auto side = cell.reduced (4, 0);
            side.removeFromTop (22);
            gainMatchBtn.setBounds (side.removeFromTop (26));
            gainMatchText = side.removeFromTop (20);
            continue;
        }
        for (int k = 0; k < span[grp]; ++k, ++knob)
        {
            auto c = cell.removeFromLeft (unit).reduced (6, 0);
            globalKnobs[knob].label.setBounds (c.removeFromTop (15));
            globalKnobs[knob].slider.setBounds (c);
        }
    }

    for (auto& row : bandKnobs) for (auto& k : row) k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 16);
    for (auto& k : globalKnobs) k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 16);
}

void MidRecoverEditor::drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, const juce::String& sub)
{
    g.setColour (panel);
    g.fillRoundedRectangle (r.toFloat(), 8.0f);
    g.setColour (juce::Colour (0xff2c2c33));
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
    auto t = r.reduced (12, 8);
    g.setColour (textCol);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText (title, t.removeFromTop (18), juce::Justification::topLeft);
    if (sub.isNotEmpty())
    {
        g.setColour (dim);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (sub, t.removeFromTop (16), juce::Justification::topLeft);
    }
}

void MidRecoverEditor::drawMeter (juce::Graphics& g, juce::Rectangle<float> r, int b)
{
    auto area = r;
    auto nums = area.removeFromBottom (32);
    auto bar = area.withSizeKeepingCentre (26.0f, area.getHeight() - 8.0f);
    auto yOf = [&] (float corr) { return bar.getY() + (1.0f - juce::jlimit (-1.0f, 1.0f, corr)) * 0.5f * bar.getHeight(); };

    g.setColour (juce::Colour (0xff131316));
    g.fillRect (bar);
    g.setColour (juce::Colour (0xff3a3a42));
    g.drawRect (bar, 1.0f);

    g.setFont (juce::FontOptions (10.0f));
    g.setColour (dim);
    g.drawText ("+1", juce::Rectangle<float> (r.getX(), bar.getY() - 6, bar.getX() - r.getX() - 3, 12), juce::Justification::right);
    g.drawText ("0",  juce::Rectangle<float> (r.getX(), yOf (0) - 6, bar.getX() - r.getX() - 3, 12), juce::Justification::right);
    g.drawText ("-1", juce::Rectangle<float> (r.getX(), bar.getBottom() - 6, bar.getX() - r.getX() - 3, 12), juce::Justification::right);

    const float yc = yOf (0.0f);
    g.setColour (juce::Colour (0xff3a3a42));
    g.drawHorizontalLine ((int) yc, bar.getX(), bar.getRight());

    const float yo = yOf (meterOut[b]);
    g.setColour (meterOut[b] < 0 ? warn : accent);
    g.fillRect (juce::Rectangle<float> (bar.getX() + 4, juce::jmin (yc, yo), bar.getWidth() - 8, std::abs (yo - yc) + 1.0f));

    g.setColour (amber);
    const float yt = yOf (param ("thr"));
    g.drawLine (bar.getX() - 4, yt, bar.getRight() + 4, yt, 1.5f);

    g.setColour (juce::Colours::white);
    const float yi = yOf (meterIn[b]);
    g.drawLine (bar.getX() - 6, yi, bar.getRight() + 6, yi, 2.0f);

    g.setFont (juce::FontOptions (11.0f));
    g.setColour (dim);
    g.drawText (juce::String ("in ") + juce::String (meterIn[b], 2), nums.removeFromTop (15), juce::Justification::centred);
    g.setColour (meterOut[b] < 0 ? warn : accent);
    g.drawText (juce::String ("out ") + juce::String (meterOut[b], 2), nums.removeFromTop (15), juce::Justification::centred);

    // Mono Guard reduction gauge (grows downward, like gain reduction)
    auto gr = juce::Rectangle<float> (bar.getRight() + 7.0f, bar.getY(), 6.0f, bar.getHeight());
    g.setColour (juce::Colour (0xff131316));
    g.fillRect (gr);
    if (meterAuto[b] > 0.002f)
    {
        g.setColour (amber);
        g.fillRect (gr.withHeight (gr.getHeight() * juce::jlimit (0.0f, 1.0f, meterAuto[b])));
    }
    if (param (juce::String ("auto_") + bandId[b]) > 0.5f)
    {
        g.setColour (meterAuto[b] > 0.005f ? amber : dim);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (meterAuto[b] > 0.005f ? juce::String ("-") + juce::String (juce::roundToInt (meterAuto[b] * 100)) + "%" : juce::String ("G"),
                    juce::Rectangle<float> (gr.getCentreX() - 15.0f, gr.getY() - 14.0f, 30.0f, 12.0f), juce::Justification::centred);
    }
}

void MidRecoverEditor::drawTips (juce::Graphics& g, juce::Rectangle<int> r)
{
    g.setColour (panel);
    g.fillRoundedRectangle (r.toFloat(), 6.0f);
    r = r.reduced (12, 8);
    g.setFont (juce::FontOptions (13.0f));

    if (param ("tips") < 0.5f)
    {
        g.setColour (dim);
        g.drawText (fr ("Tips désactivés."), r, juce::Justification::centredLeft);
        return;
    }

    auto line = [&] (const juce::String& s, juce::Colour c)
    {
        g.setColour (c);
        g.drawText (s, r.removeFromTop (19), juce::Justification::centredLeft);
    };

    const bool single = param ("single") > 0.5f;
    int db = single ? 1 : 0;
    if (! single) for (int b = 1; b < 3; ++b) if (meterIn[b] < meterIn[db]) db = b;
    const float ci = meterIn[db];
    const float thr = param ("thr");
    const juce::String ciTxt = juce::String (ci, 2);
    const juce::String dName = single ? fr ("Spectre complet") : fr (bandFr[db]);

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
        const juce::Colour gc = amber.brighter (0.2f);
        if (gb >= 0 && meterAuto[gb] > 0.01f)
            line ((single ? fr ("Spectre complet") : fr (bandFr[gb])) + fr (" : Guard rétrécit de ") + juce::String (juce::roundToInt (meterAuto[gb] * 100))
                  + fr (" % pour tenir la tolérance ") + toleranceName() + ".", gc);
        else if (anyGuard)
            line (fr ("Mono Guard actif (tolérance ") + toleranceName() + fr (", réaction ") + fr (reacName[juce::jlimit (0, 2, (int) param ("reaction"))])
                  + fr (") : rien à corriger pour l'instant."), gc);
        else
            line (fr ("Mono Guard : coche Guard sur une bande pour la protéger. Fais glisser le trait orange d'un vumètre pour la tolérance."), gc);
    }

    const bool linear = param ("mode") > 0.5f;
    const bool phantomUsed = param ("phantom_low") != 0 || param ("phantom_mid") != 0 || param ("phantom_high") != 0 || (int) param ("monitor") == 3;
    if (! linear && phantomUsed)
        line (fr ("Phantom center : actif uniquement en mode Linear phase."), juce::Colour (0xff8cc4f0));
    else
        line (fr ("Phantom center : contrôle l'extraction en Monitor > Phantom center only, monte Focus si des côtés s'y entendent."), juce::Colour (0xff8cc4f0));

    line (linear ? fr ("Linear phase : latence ") + juce::String (1000.0 * proc.engine.latency() / proc.currentSampleRate, 1)
                       + fr (" ms compensée par le DAW, léger pré-écho possible sur les transitoires.")
                 : fr ("Zero latency : sortie identique au bit près quand tous les réglages sont au neutre."), dim);
}

void MidRecoverEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (textCol);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText ("DVIANCE", 14, 12, 90, 24, juce::Justification::centredLeft);
    g.setColour (accent);
    g.drawText ("MID RECOVER", 96, 12, 160, 24, juce::Justification::centredLeft);

    const char* sectionName[2] = { "IMAGE", "CENTRE" };
    for (int b = 0; b < 3; ++b)
    {
        const bool single = param ("single") > 0.5f;
        if (single && b != 1)
        {
            drawPanel (g, bandPanel[b], bandTitle[b], fr ("inactif en single band"));
            g.setColour (bg.withAlpha (0.55f));
            g.fillRoundedRectangle (bandPanel[b].toFloat(), 8.0f);
            continue;
        }
        drawPanel (g, bandPanel[b], single ? juce::String ("FULL") : juce::String (bandTitle[b]), single ? fr ("spectre complet") : bandRange (b));
        for (int r = 0; r < 2; ++r)
        {
            auto sec = bandSection[b][r];
            g.setColour (juce::Colour (0xff2c2c33));
            g.drawHorizontalLine (sec.getY() + 7, (float) sec.getX() + 52.0f, (float) sec.getRight());
            g.setColour (dim);
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            g.drawText (sectionName[r], sec.getX(), sec.getY(), 50, 14, juce::Justification::centredLeft);
        }
        drawMeter (g, meterArea[b], b);
    }

    drawPanel (g, globalPanel, "GLOBAL", {});
    const char* groupName[4] = { "CROSSOVER", "MONO GUARD", "PHANTOM", "SORTIE" };
    for (int grp = 0; grp < 4; ++grp)
    {
        auto r = globalGroup[grp];
        g.setColour (juce::Colour (0xff2c2c33));
        g.drawHorizontalLine (r.getY() + 7, (float) r.getX() + 82.0f, (float) r.getRight());
        g.setColour (dim);
        g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        g.drawText (groupName[grp], r.getX(), r.getY(), 80, 14, juce::Justification::centredLeft);
    }
    g.setFont (juce::FontOptions (12.5f));
    g.setColour (textCol);
    g.drawText (fr ("Tolérance"), guardRow[0].withWidth (76), juce::Justification::centredLeft);
    g.drawText (fr ("Réaction"), guardRow[1].withWidth (76), juce::Justification::centredLeft);
    if (param ("gainmatch") > 0.5f)
    {
        g.setColour (std::abs (gainMatchDb) > 0.05f ? amber : dim);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (juce::String (gainMatchDb, 1).replaceCharacter ('.', ',') + " dB", gainMatchText.withTrimmedLeft (4), juce::Justification::centredLeft);
    }
    if (toleranceName() == fr ("Perso"))
    {
        g.setColour (amber);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (fr ("Perso ") + juce::String (param ("thr"), 2).replaceCharacter ('.', ','),
                    globalGroup[1].getRight() - 90, globalGroup[1].getY(), 90, 14, juce::Justification::centredRight);
    }

    drawTips (g, tipsArea);
}
