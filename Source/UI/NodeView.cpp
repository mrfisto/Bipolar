#include "NodeView.h"
#include "GraphCanvas.h"
#include "Theme.h"

namespace bp
{

NodeView::NodeView (GraphCanvas& c, int nodeId, NodePtr n) : canvas (c), id (nodeId), node (std::move (n))
{
    for (auto& p : node->getParams())
    {
        auto ctl = std::make_unique<Control>();
        ctl->param = p.get();
        NodeParam* param = p.get();
        if (param->toggle)
        {
            ctl->button = std::make_unique<juce::TextButton> (param->name.upToFirstOccurrenceOf (" ", false, false));
            ctl->button->setClickingTogglesState (true);
            ctl->button->setToggleState (param->get() > 0.5f, juce::dontSendNotification);
            ctl->button->onClick = [this, param, b = ctl->button.get()] { canvas.patch.setParam (id, param->id, b->getToggleState() ? 1.0f : 0.0f); };
            addAndMakeVisible (*ctl->button);
        }
        else if (! param->choices.isEmpty())
        {
            ctl->combo = std::make_unique<juce::ComboBox>();
            ctl->combo->addItemList (param->choices, 1);
            ctl->combo->setSelectedItemIndex (juce::roundToInt (param->get()), juce::dontSendNotification);
            ctl->combo->onChange = [this, param, cb = ctl->combo.get()] { canvas.patch.setParam (id, param->id, (float) cb->getSelectedItemIndex()); };
            addAndMakeVisible (*ctl->combo);
        }
        else
        {
            auto s = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
            juce::NormalisableRange<double> range (param->minValue, param->maxValue);
            if (param->skewCentre > param->minValue && param->skewCentre < param->maxValue)
                range.setSkewForCentre (param->skewCentre);
            s->setNormalisableRange (range);
            s->setValue (param->get(), juce::dontSendNotification);
            s->setDoubleClickReturnValue (true, param->defaultValue);
            s->setPopupDisplayEnabled (true, true, nullptr);
            s->setScrollWheelEnabled (false);                       // the wheel zooms the canvas
            s->setColour (juce::Slider::rotarySliderFillColourId, theme::accent);
            s->getProperties().set ("bipolar", param->minValue < 0.0f && std::abs (param->minValue + param->maxValue) < 1.0e-3f);
            s->textFromValueFunction = [unit = param->unit] (double v) { return theme::formatValue ((float) v, unit); };
            s->onValueChange = [this, param, sl = s.get()] { canvas.patch.setParam (id, param->id, (float) sl->getValue()); };
            s->setTooltip (param->name);
            addAndMakeVisible (*s);
            ctl->slider = std::move (s);
        }
        if (ctl->button == nullptr)
        {
            ctl->label = std::make_unique<juce::Label> (juce::String(), param->name);
            ctl->label->setJustificationType (juce::Justification::centred);
            ctl->label->setFont (juce::FontOptions (11.0f));
            ctl->label->setColour (juce::Label::textColourId, theme::textDim);
            ctl->label->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (*ctl->label);
        }
        controls.push_back (std::move (ctl));
    }

    for (int slot = 0; slot < node->getNumFileSlots(); ++slot)
    {
        auto b = std::make_unique<juce::TextButton>();
        b->setButtonText (fileButtonText (slot));
        b->setTooltip ("Load a .wav impulse response");
        b->onClick = [this, slot] { showFileMenu (slot); };
        addAndMakeVisible (*b);
        fileButtons.push_back (std::move (b));
        shownPaths.add (node->getFilePath (slot));
    }

    const int cols = columns();
    const int rows = cols > 0 ? ((int) controls.size() + cols - 1) / cols : 0;
    const int w = juce::jmax (node->getNumAudioIns() == 0 || node->getNumAudioOuts() == 0 ? 110 : 150, cols * cellW + 16) + 2 * margin;
    setSize (w, fileSlotsTop() + (int) fileButtons.size() * fileRowH + (rows > 0 || ! fileButtons.empty() ? 6 : 4));
    shownBypass = node->bypassed.load();
}

NodeView::~NodeView() = default;

int NodeView::columns() const
{
    const int n = (int) controls.size();
    return juce::jmin (n, n > 9 ? 4 : 3);
}

int NodeView::fileSlotsTop() const
{
    const int cols = columns();
    const int rows = cols > 0 ? ((int) controls.size() + cols - 1) / cols : 0;
    return knobsTop() + rows * cellH;
}

juce::String NodeView::fileButtonText (int slot) const
{
    const auto path = node->getFilePath (slot);
    if (path.isEmpty()) return node->getFileSlotName (slot) + ": load...";
    const juce::File f (juce::File::isAbsolutePath (path) ? path : juce::String());
    return node->getFileSlotName (slot) + ": " + (f.existsAsFile() ? f.getFileNameWithoutExtension() : "missing " + path.fromLastOccurrenceOf ("/", false, false));
}

void NodeView::showFileMenu (int slot)
{
    juce::PopupMenu m;
    m.addItem (1, "Load " + node->getFileSlotName (slot) + "...");
    m.addItem (2, "Remove", node->getFilePath (slot).isNotEmpty());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (fileButtons[(size_t) slot].get()),
                     [safe = juce::Component::SafePointer<NodeView> (this), slot] (int r)
    {
        if (safe == nullptr) return;
        if (r == 2) { safe->canvas.patch.clearNodeFile (safe->id, slot); safe->syncFromModel(); }
        if (r != 1) return;
        auto start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Bipolar").getChildFile ("IR");
        if (! start.isDirectory()) start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
        safe->chooser = std::make_unique<juce::FileChooser> ("Load impulse response", start, "*.wav;*.aif;*.aiff");
        safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                    [safe, slot] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == juce::File()) return;
            const auto err = safe->canvas.patch.loadNodeFile (safe->id, slot, fc.getResult());
            safe->canvas.showMessage (err.isEmpty() ? "Loaded " + fc.getResult().getFileName() : err, err.isNotEmpty());
            safe->syncFromModel();
        });
    });
}

int NodeView::knobsTop() const
{
    const int rows = juce::jmax (inRows(), outRows());
    return titleH + 4 + rows * rowH + (rows > 0 ? 4 : 0);
}

juce::Rectangle<float> NodeView::bypassArea() const
{
    auto b = body();
    return { b.getRight() - 24.0f, 4.0f, 18.0f, 18.0f };
}

juce::Point<float> NodeView::getPortPosition (const PortRef& p) const
{
    const int row = p.output ? (p.cv ? node->getNumAudioOuts() + p.port : p.port)
                             : (p.cv ? node->getNumAudioIns() + p.port : p.port);
    const float x = p.output ? (float) getWidth() - (float) margin : (float) margin;
    return { x, (float) (titleH + 4 + row * rowH + rowH / 2) };
}

PortRef NodeView::portAt (juce::Point<float> pos) const
{
    for (int out = 0; out < 2; ++out)
    {
        const int na = out ? node->getNumAudioOuts() : node->getNumAudioIns();
        const int nc = out ? node->getNumCVOuts() : node->getNumCVIns();
        for (int i = 0; i < na + nc; ++i)
        {
            PortRef r { id, i < na ? i : i - na, i >= na, out == 1 };
            if (getPortPosition (r).getDistanceFrom (pos) <= 9.0f) return r;
        }
    }
    return {};
}

void NodeView::resized()
{
    const int cols = columns();
    const int x0 = (getWidth() - cols * cellW) / 2;
    for (size_t i = 0; i < controls.size(); ++i)
    {
        auto& c = *controls[i];
        juce::Rectangle<int> cell (x0 + (int) (i % (size_t) cols) * cellW, knobsTop() + (int) (i / (size_t) cols) * cellH, cellW, cellH);
        if (c.slider) { c.slider->setBounds (cell.withHeight (46).reduced (4, 0)); }
        if (c.combo)  { c.combo->setBounds (cell.withHeight (46).withSizeKeepingCentre (cellW, 22)); }
        if (c.button) { c.button->setBounds (cell.withSizeKeepingCentre (cellW - 8, 22)); }
        if (c.label)  { c.label->setBounds (cell.withTrimmedTop (44).withHeight (16)); }
    }
    for (size_t i = 0; i < fileButtons.size(); ++i)
        fileButtons[i]->setBounds (margin + 8, fileSlotsTop() + (int) i * fileRowH + 2, getWidth() - 2 * margin - 16, fileRowH - 6);
}

void NodeView::paint (juce::Graphics& g)
{
    const auto b = body();
    const bool io = node->getTypeId().startsWith ("graph_");
    g.setColour (theme::nodeBody);
    g.fillRoundedRectangle (b, 6.0f);

    // Title bar
    auto title = b.withHeight ((float) titleH);
    g.setColour (io ? theme::accent.withAlpha (0.35f) : theme::nodeTitle);
    g.fillRoundedRectangle (title, 6.0f);
    g.fillRect (title.withTrimmedTop (8.0f));
    g.setColour (theme::text);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (node->getDisplayName(), title.reduced (9.0f, 0.0f).withTrimmedRight (io ? 0.0f : 22.0f), juce::Justification::centredLeft, true);

    // Level meter under the title (-60..0 dB)
    const float lvl = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (shownMeter, -60.0f) + 60.0f) / 60.0f);
    g.setColour (theme::border);
    g.fillRect (title.getX() + 6.0f, title.getBottom() - 3.0f, title.getWidth() - 12.0f, 2.0f);
    g.setColour (lvl > 0.97f ? theme::error : theme::on);
    g.fillRect (title.getX() + 6.0f, title.getBottom() - 3.0f, (title.getWidth() - 12.0f) * lvl, 2.0f);

    // Bypass switch (power icon): green = active
    if (! io)
    {
        auto r = bypassArea().reduced (2.0f);
        const auto col = shownBypass ? theme::textDim : theme::on;
        g.setColour (col);
        juce::Path arc; arc.addCentredArc (r.getCentreX(), r.getCentreY() + 0.5f, r.getWidth() * 0.4f, r.getWidth() * 0.4f, 0.0f, 0.6f, juce::MathConstants<float>::twoPi - 0.6f, true);
        g.strokePath (arc, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.drawLine (r.getCentreX(), r.getY(), r.getCentreX(), r.getCentreY(), 1.8f);
    }

    // Ports and their names
    g.setFont (juce::FontOptions (11.0f));
    for (int out = 0; out < 2; ++out)
    {
        const int na = out ? node->getNumAudioOuts() : node->getNumAudioIns();
        const int nc = out ? node->getNumCVOuts() : node->getNumCVIns();
        for (int i = 0; i < na + nc; ++i)
        {
            PortRef r { id, i < na ? i : i - na, i >= na, out == 1 };
            const auto p = getPortPosition (r);
            const auto col = r.cv ? theme::cv : theme::audio;
            const auto dot = juce::Rectangle<float> (12.0f, 12.0f).withCentre (p);
            g.setColour (theme::nodeBody); g.fillEllipse (dot);
            g.setColour (col);
            if (canvas.isPortConnected (r)) g.fillEllipse (dot.reduced (2.0f));
            g.drawEllipse (dot.reduced (1.0f), 1.6f);
            const juce::String name = r.output ? (r.cv ? node->getCVOutName (r.port) : node->getAudioOutName (r.port))
                                               : (r.cv ? node->getCVInName (r.port) : node->getAudioInName (r.port));
            g.setColour (theme::textDim);
            auto tr = juce::Rectangle<float> (b.getX() + 10.0f, p.y - 8.0f, b.getWidth() - 20.0f, 16.0f);
            g.drawText (name, tr, r.output ? juce::Justification::centredRight : juce::Justification::centredLeft, true);
        }
    }

    g.setColour (canvas.isSelected (id) ? theme::accent : theme::border);
    g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, canvas.isSelected (id) ? 2.0f : 1.0f);
}

void NodeView::paintOverChildren (juce::Graphics& g)
{
    if (! shownBypass) return;
    // Bypassed: everything under the title is dimmed
    auto b = body().withTrimmedTop ((float) titleH);
    g.setColour (theme::background.withAlpha (0.55f));
    g.fillRect (b.reduced (1.0f, 0.0f).withTrimmedBottom (6.0f));
}

void NodeView::syncFromModel()
{
    for (auto& c : controls)
    {
        const float v = c->param->get();
        if (c->slider && ! c->slider->isMouseButtonDown() && std::abs (c->slider->getValue() - v) > 1.0e-6)
            c->slider->setValue (v, juce::dontSendNotification);
        if (c->combo && c->combo->getSelectedItemIndex() != juce::roundToInt (v))
            c->combo->setSelectedItemIndex (juce::roundToInt (v), juce::dontSendNotification);
        if (c->button && c->button->getToggleState() != (v > 0.5f))
            c->button->setToggleState (v > 0.5f, juce::dontSendNotification);
    }
    for (int slot = 0; slot < (int) fileButtons.size(); ++slot)
        if (node->getFilePath (slot) != shownPaths[slot])
        {
            shownPaths.set (slot, node->getFilePath (slot));
            fileButtons[(size_t) slot]->setButtonText (fileButtonText (slot));
        }
    const bool b = node->bypassed.load();
    const float m = node->meter.load();
    if (b != shownBypass) { shownBypass = b; repaint(); }
    if (std::abs (m - shownMeter) > 1.0e-4f) { shownMeter = m; repaint (0, titleH - 4, getWidth(), 4); }
}

void NodeView::showMenu()
{
    if (node->getTypeId().startsWith ("graph_")) return;
    juce::PopupMenu m;
    m.addItem (1, node->bypassed.load() ? "Enable" : "Bypass");
    m.addItem (2, "Delete");
    m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<NodeView> (this), nodeId = id, &cv = canvas] (int r)
    {
        if (r == 1 && safe != nullptr) cv.patch.setBypass (nodeId, ! safe->getNode().bypassed.load());
        if (r == 2) cv.removeNode (nodeId);
    });
}

void NodeView::mouseDown (const juce::MouseEvent& e)
{
    canvas.select (id);
    toFront (false);
    if (e.mods.isPopupMenu()) { showMenu(); return; }

    if (auto p = portAt (e.position); p.valid())
    {
        cabling = true;
        canvas.beginCable (p);
        return;
    }
    if (bypassArea().contains (e.position) && ! node->getTypeId().startsWith ("graph_"))
    {
        canvas.patch.setBypass (id, ! node->bypassed.load());
        syncFromModel();
        return;
    }
    moving = true;
    dragger.startDraggingComponent (this, e);
}

void NodeView::mouseDrag (const juce::MouseEvent& e)
{
    if (cabling) { canvas.dragCable (e.getEventRelativeTo (getParentComponent()).position); return; }
    if (moving)
    {
        dragger.dragComponent (this, e, nullptr);
        if (getX() < 0 || getY() < 0) setTopLeftPosition (juce::jmax (0, getX()), juce::jmax (0, getY()));
        canvas.repaintCables();
    }
}

void NodeView::mouseUp (const juce::MouseEvent& e)
{
    if (cabling) { cabling = false; canvas.endCable (e.getEventRelativeTo (getParentComponent()).position); }
    if (moving) { moving = false; canvas.patch.moveNode (id, (float) getX(), (float) getY()); }
}

} // namespace bp
