#include "PluginEditor.h"

using namespace bp;

// ---------------------------------------------------------------------------------------------
GlobalBar::GlobalBar (BipolarProcessor& p, GraphCanvas& c) : proc (p), canvas (c)
{
    addKnob (inGain, "inGain", "Gain");
    addKnob (gateThr, "gateThr", "Gate");
    addKnob (gateHold, "gateHold", "Hold");
    addKnob (gateRel, "gateRel", "Release");
    addKnob (slam, "slam", "Slam");
    addKnob (outLevel, "outLevel", "Level");
    gateThr.slider.textFromValueFunction = [] (double v) { return v <= -95.9 ? juce::String ("Off") : juce::String (v, 1) + " dB"; };

    for (int i = 0; i < PatchModel::numScenes; ++i)
    {
        scenes[i].setButtonText (juce::String (i + 1));
        scenes[i].setTooltip ("Scene " + juce::String (i + 1));
        scenes[i].onClick = [this, i] { selectScene (i); };
        addAndMakeVisible (scenes[i]);
    }
    storeScene.setTooltip ("Stores the knobs and bypass of every node in the selected scene");
    storeScene.onClick = [this]
    {
        const int s = (int) proc.apvts.getRawParameterValue ("scene")->load();
        proc.patch.storeScene (s);
        canvas.showMessage ("Scene " + juce::String (s + 1) + " stored", false);
    };
    tunerButton.setClickingTogglesState (true);
    tunerButton.setTooltip ("Tuner on/off");
    tunerButton.onStateChange = [this] { tunerButton.setButtonText (tunerButton.getToggleState() ? "ON" : "OFF"); repaint (tunerArea); };
    tunerAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "tunerOn", tunerButton);
    addAndMakeVisible (tunerButton);

    newPatch.onClick = [this] { proc.patch.loadDefault(); canvas.showMessage ("New patch", false); };
    openBtn.onClick = [this] { openPatch(); };
    saveBtn.onClick = [this] { savePatch(); };
    for (auto* b : { &storeScene, &newPatch, &openBtn, &saveBtn }) addAndMakeVisible (*b);
    patchName.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    patchName.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (patchName);
}

GlobalBar::~GlobalBar() = default;

void GlobalBar::addKnob (Knob& k, const juce::String& paramId, const juce::String& name)
{
    k.slider.setPopupDisplayEnabled (true, true, nullptr);
    k.slider.setColour (juce::Slider::rotarySliderFillColourId, theme::accent);
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, k.slider);
    k.label.setText (name, juce::dontSendNotification);
    k.label.setFont (juce::FontOptions (11.0f));
    k.label.setColour (juce::Label::textColourId, theme::textDim);
    k.label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
}

void GlobalBar::selectScene (int i)
{
    auto* p = proc.apvts.getParameter ("scene");
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 ((float) i));
    p->endChangeGesture();
    if (! proc.patch.isSceneStored (i))
        canvas.showMessage ("Scene " + juce::String (i + 1) + " is empty: set the knobs and press \"Store scene\"", false);
}

void GlobalBar::savePatch()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Bipolar").getChildFile ("Patches");
    dir.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save patch", dir.getChildFile (proc.patch.name + ".bpatch"), "*.bpatch");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == juce::File()) return;
        f = f.withFileExtension ("bpatch");
        proc.patch.name = f.getFileNameWithoutExtension();
        if (f.replaceWithText (proc.patch.toValueTree().toXmlString())) canvas.showMessage ("Patch saved: " + f.getFileName(), false);
        else canvas.showMessage ("Could not save the file", true);
    });
}

void GlobalBar::openPatch()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Bipolar").getChildFile ("Patches");
    chooser = std::make_unique<juce::FileChooser> ("Open patch", dir, "*.bpatch");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        auto xml = juce::XmlDocument::parse (f);
        auto err = xml == nullptr ? juce::String ("The file cannot be read") : proc.patch.fromValueTree (juce::ValueTree::fromXml (*xml));
        if (err.isNotEmpty()) canvas.showMessage (err, true);
        else canvas.showMessage ("Patch loaded: " + f.getFileName(), false);
    });
}

void GlobalBar::tick()
{
    const int cur = (int) proc.apvts.getRawParameterValue ("scene")->load();
    for (int i = 0; i < PatchModel::numScenes; ++i)
    {
        scenes[i].setToggleState (i == cur, juce::dontSendNotification);
        scenes[i].setColour (juce::TextButton::textColourOffId, proc.patch.isSceneStored (i) ? theme::text : theme::textDim.darker (0.3f));
    }
    if (patchName.getText() != proc.patch.name) patchName.setText (proc.patch.name, juce::dontSendNotification);

    // Tuner: nearest note and cents
    const float hz = proc.inputStage.tunerHz.load();
    const bool valid = hz > 20.0f;
    juce::String note, hzText;
    float cents = 0.0f;
    if (valid)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const float midi = 69.0f + 12.0f * std::log2 (hz / 440.0f);
        const int n = juce::roundToInt (midi);
        cents = (midi - (float) n) * 100.0f;
        note = juce::String (names[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
        hzText = juce::String (hz, 1) + " Hz";
    }
    if (valid != tunerValid || note != tunerNote || std::abs (cents - tunerCents) > 0.5f)
    {
        tunerValid = valid; tunerNote = note; tunerHz = hzText; tunerCents = cents;
        repaint (tunerArea);
    }
}

void GlobalBar::paint (juce::Graphics& g)
{
    g.fillAll (theme::panel);
    g.setColour (theme::border);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    auto section = [&g] (juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (theme::textDim);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (title, r.removeFromTop (14), juce::Justification::centredLeft);
    };
    g.setColour (theme::text);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("BIPOLAR", 14, 0, 120, getHeight(), juce::Justification::centredLeft);
    section (inputArea, "INPUT");
    section (outputArea, "OUTPUT");
    section (sceneArea, "SCENE");
    section (patchArea, "PATCH");

    // Tuner
    auto t = tunerArea;
    section (t, "TUNER");
    t.removeFromTop (14);
    g.setColour (theme::nodeBody);
    g.fillRoundedRectangle (t.toFloat(), 5.0f);
    auto bar = t.reduced (10, 0).removeFromBottom (14).toFloat().withTrimmedBottom (4.0f);
    g.setColour (theme::border);
    g.fillRect (bar.withSizeKeepingCentre (bar.getWidth(), 2.0f));
    g.fillRect (bar.withSizeKeepingCentre (2.0f, bar.getHeight()));
    if (tunerValid)
    {
        const bool inTune = std::abs (tunerCents) < 3.0f;
        const auto col = inTune ? theme::on : theme::cv;
        g.setColour (col);
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText (tunerNote, t.withTrimmedBottom (14).removeFromLeft (t.getWidth() / 2), juce::Justification::centred);
        g.setFont (juce::FontOptions (11.0f));
        g.setColour (theme::textDim);
        g.drawText ((tunerCents >= 0 ? "+" : "") + juce::String (juce::roundToInt (tunerCents)) + " c\n" + tunerHz,
                    t.withTrimmedBottom (14).removeFromRight (t.getWidth() / 2), juce::Justification::centredLeft);
        const float x = bar.getCentreX() + bar.getWidth() * 0.5f * juce::jlimit (-1.0f, 1.0f, tunerCents / 50.0f);
        g.setColour (col);
        g.fillRoundedRectangle (juce::Rectangle<float> (4.0f, bar.getHeight() + 2.0f).withCentre ({ x, bar.getCentreY() }), 2.0f);
    }
    else
    {
        g.setColour (theme::textDim);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (tunerButton.getToggleState() ? "--" : "Tuner off", t.withTrimmedBottom (14), juce::Justification::centred);
    }
}

void GlobalBar::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    r.removeFromLeft (130);
    auto place = [] (Knob& k, juce::Rectangle<int> cell)
    {
        k.label.setBounds (cell.removeFromBottom (14));
        k.slider.setBounds (cell);
    };
    const int kw = 54;
    inputArea = r.removeFromLeft (kw * 4);
    { auto a = inputArea.withTrimmedTop (14); for (auto* k : { &inGain, &gateThr, &gateHold, &gateRel }) place (*k, a.removeFromLeft (kw)); }
    r.removeFromLeft (14);
    tunerArea = r.removeFromLeft (150);
    tunerButton.setBounds (tunerArea.getRight() - 38, tunerArea.getY() - 1, 38, 15);
    r.removeFromLeft (14);
    outputArea = r.removeFromLeft (kw * 2);
    { auto a = outputArea.withTrimmedTop (14); place (slam, a.removeFromLeft (kw)); place (outLevel, a.removeFromLeft (kw)); }
    r.removeFromLeft (20);

    patchArea = r.removeFromRight (230);
    { auto a = patchArea.withTrimmedTop (14); patchName.setBounds (a.removeFromTop (22));
      a.removeFromTop (4); auto row = a.removeFromTop (26);
      for (auto* b : { &newPatch, &openBtn, &saveBtn }) b->setBounds (row.removeFromLeft (row.getWidth() / ((b == &newPatch) ? 3 : (b == &openBtn ? 2 : 1))).reduced (2, 0)); }
    r.removeFromRight (14);
    sceneArea = r;
    { auto a = sceneArea.withTrimmedTop (14);
      auto row = a.removeFromTop (30);
      const int w = juce::jmin (34, row.getWidth() / PatchModel::numScenes);
      for (auto& b : scenes) b.setBounds (row.removeFromLeft (w).reduced (2, 0));
      a.removeFromTop (6);
      storeScene.setBounds (a.removeFromTop (24).removeFromLeft (w * PatchModel::numScenes).reduced (2, 0)); }
}

// ---------------------------------------------------------------------------------------------
BipolarEditor::BipolarEditor (BipolarProcessor& p) : juce::AudioProcessorEditor (p), canvas (p.patch), bar (p, canvas)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (bar);
    addAndMakeVisible (canvas);
    setResizable (true, true);
    setResizeLimits (900, 560, 3000, 2000);
    setSize (1200, 760);
    startTimerHz (30);
}

BipolarEditor::~BipolarEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void BipolarEditor::paint (juce::Graphics& g) { g.fillAll (theme::background); }

void BipolarEditor::resized()
{
    auto r = getLocalBounds();
    bar.setBounds (r.removeFromTop (92));
    canvas.setBounds (r);
}

juce::AudioProcessorEditor* BipolarProcessor::createEditor() { return new BipolarEditor (*this); }
