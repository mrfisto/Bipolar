#include "GraphCanvas.h"
#include "Theme.h"
#include "Nodes/NodeFactory.h"

namespace bp
{

static constexpr int worldW = 6000, worldH = 4000;
static const char* hint = "Double-click: add a node  -  Drag from an output to an input: cable  -  Right-click: menu  -  Wheel: zoom";

GraphCanvas::GraphCanvas (PatchModel& p) : patch (p)
{
    world.setBounds (0, 0, worldW, worldH);
    addAndMakeVisible (world);
    status.setFont (juce::FontOptions (12.0f));
    status.setColour (juce::Label::textColourId, theme::textDim);
    status.setText (hint, juce::dontSendNotification);
    status.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (status);
    setWantsKeyboardFocus (true);
    patch.addChangeListener (this);
    syncViews();
}

GraphCanvas::~GraphCanvas() { patch.removeChangeListener (this); }

void GraphCanvas::applyTransform()
{
    world.setTransform (juce::AffineTransform::scale (zoom).translated (offset.x, offset.y));
}

void GraphCanvas::resized()
{
    if (pendingFit) fitAll();
    applyTransform();
    status.setBounds (getLocalBounds().removeFromBottom (24).reduced (10, 2));
}

void GraphCanvas::paint (juce::Graphics& g) { g.fillAll (theme::background); }

NodeView* GraphCanvas::viewFor (int id) const
{
    auto it = views.find (id);
    return it == views.end() ? nullptr : it->second.get();
}

void GraphCanvas::syncViews()
{
    std::map<int, bool> present;
    int created = 0;
    for (auto& e : patch.getNodes())
    {
        present[e.id] = true;
        auto* v = viewFor (e.id);
        if (v != nullptr && &v->getNode() != e.node.get())     // patch reloaded: new node object
        {
            world.removeChildComponent (v);
            views.erase (e.id);
            v = nullptr;
        }
        if (v == nullptr)
        {
            auto nv = std::make_unique<NodeView> (*this, e.id, e.node);
            world.addAndMakeVisible (*nv);
            v = nv.get();
            views[e.id] = std::move (nv);
            ++created;
        }
        if (! v->isMoving()) v->setTopLeftPosition ((int) e.x, (int) e.y);
    }
    for (auto it = views.begin(); it != views.end();)
    {
        if (! present.count (it->first)) { world.removeChildComponent (it->second.get()); it = views.erase (it); }
        else ++it;
    }
    if (! present.count (selected)) selected = -1;
    for (auto& [id, v] : views) { v->syncFromModel(); v->repaint(); }
    if (created >= 2) { pendingFit = true; fitAll(); }   // a new / loaded patch: show all of it
    world.repaint();
}

void GraphCanvas::fitAll()
{
    if (getWidth() <= 0 || getHeight() <= 0 || views.empty()) return;
    pendingFit = false;
    juce::Rectangle<int> box;
    for (auto& [id, v] : views) box = box.isEmpty() ? v->getBounds() : box.getUnion (v->getBounds());
    const float avW = (float) getWidth() - 40.0f, avH = (float) getHeight() - 64.0f;
    zoom = juce::jlimit (0.4f, 1.0f, juce::jmin (avW / (float) box.getWidth(), avH / (float) box.getHeight()));
    offset = { ((float) getWidth() - (float) box.getWidth() * zoom) * 0.5f - (float) box.getX() * zoom,
               (avH - (float) box.getHeight() * zoom) * 0.5f + 20.0f - (float) box.getY() * zoom };
    applyTransform();
}

void GraphCanvas::tick()
{
    for (auto& [id, v] : views) v->syncFromModel();
    world.repaint();
    if (statusTicks > 0 && --statusTicks == 0)
    {
        status.setColour (juce::Label::textColourId, theme::textDim);
        status.setText (hint, juce::dontSendNotification);
    }
}

void GraphCanvas::showMessage (const juce::String& msg, bool isError)
{
    status.setColour (juce::Label::textColourId, isError ? theme::error : theme::text);
    status.setText (msg, juce::dontSendNotification);
    statusTicks = 30 * 5;
}

void GraphCanvas::select (int id)
{
    if (selected == id) return;
    if (auto* old = viewFor (selected)) old->repaint();
    selected = id;
    if (auto* v = viewFor (id)) v->repaint();
    grabKeyboardFocus();
}

bool GraphCanvas::isPortConnected (const PortRef& p) const
{
    for (auto& c : patch.getCables())
        if (c.cv == p.cv && (p.output ? (c.srcNode == p.nodeId && c.srcPort == p.port) : (c.dstNode == p.nodeId && c.dstPort == p.port)))
            return true;
    return false;
}

juce::Point<float> GraphCanvas::portInWorld (const PortRef& p) const
{
    auto* v = viewFor (p.nodeId);
    return v == nullptr ? juce::Point<float>() : v->getPosition().toFloat() + v->getPortPosition (p);
}

void GraphCanvas::beginCable (const PortRef& from)
{
    dragFrom = from;
    // Grabbing an input that already has a cable picks that cable up (to move or remove it).
    if (! from.output)
        for (auto& c : patch.getCables())
            if (c.dstNode == from.nodeId && c.dstPort == from.port && c.cv == from.cv)
            {
                const Cable old = c;
                dragFrom = { old.srcNode, old.srcPort, old.cv, true };
                patch.disconnect (old);
                break;
            }
    dragging = true;
    dragTo = portInWorld (from);
    world.repaint();
}

void GraphCanvas::dragCable (juce::Point<float> p) { dragTo = p; world.repaint(); }

void GraphCanvas::endCable (juce::Point<float> p)
{
    dragging = false;
    world.repaint();
    for (auto& [id, v] : views)
    {
        const auto target = v->portAt (p - v->getPosition().toFloat());
        if (! target.valid()) continue;
        auto msg = connectPorts (dragFrom, target);
        if (msg.isNotEmpty()) showMessage (msg, true);
        return;
    }
}

juce::String GraphCanvas::connectPorts (const PortRef& a, const PortRef& b)
{
    if (a.output == b.output) return a.output ? "Connect an output to an input (not two outputs)" : "Connect an output to an input (not two inputs)";
    if (a.cv != b.cv) return a.cv ? "A CV cable (orange) can only go into a CV input"
                                  : "An audio cable (blue) can only go into an audio input";
    const auto& src = a.output ? a : b;
    const auto& dst = a.output ? b : a;
    return patch.connect ({ src.nodeId, src.port, dst.nodeId, dst.port, src.cv });
}

void GraphCanvas::removeNode (int id)
{
    if (auto err = patch.removeNode (id); err.isNotEmpty()) showMessage (err, true);
}

bool GraphCanvas::keyPressed (const juce::KeyPress& k)
{
    if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && selected >= 0)
    {
        removeNode (selected);
        return true;
    }
    return false;
}

void GraphCanvas::addNodeMenu (juce::Point<float> worldPos)
{
    juce::PopupMenu m;
    juce::String lastCat;
    const auto& types = availableNodeTypes();
    for (size_t i = 0; i < types.size(); ++i)
    {
        if (lastCat != types[i].category) { m.addSectionHeader (types[i].category); lastCat = types[i].category; }
        m.addItem ((int) i + 1, types[i].name);
    }
    m.showMenuAsync (juce::PopupMenu::Options(), [this, worldPos] (int r)
    {
        if (r <= 0) return;
        const int id = patch.addNode (availableNodeTypes()[(size_t) r - 1].typeId, juce::jmax (0.0f, worldPos.x), juce::jmax (0.0f, worldPos.y));
        if (id >= 0) { syncViews(); select (id); }
    });
}

juce::Path GraphCanvas::cablePath (juce::Point<float> a, juce::Point<float> b)
{
    const float dx = juce::jmax (40.0f, std::abs (b.x - a.x) * 0.5f);
    juce::Path p;
    p.startNewSubPath (a);
    p.cubicTo (a.translated (dx, 0.0f), b.translated (-dx, 0.0f), b);
    return p;
}

int GraphCanvas::cableAt (juce::Point<float> pos) const
{
    const auto& cs = patch.getCables();
    for (int i = (int) cs.size() - 1; i >= 0; --i)
    {
        const auto& c = cs[(size_t) i];
        const auto path = cablePath (portInWorld ({ c.srcNode, c.srcPort, c.cv, true }), portInWorld ({ c.dstNode, c.dstPort, c.cv, false }));
        juce::Point<float> nearest;
        path.getNearestPoint (pos, nearest);
        if (nearest.getDistanceFrom (pos) < 7.0f) return i;
    }
    return -1;
}

// ---------------------------------------------------------------------------------------------
void GraphCanvas::World::paint (juce::Graphics& g)
{
    // Dot grid
    const auto clip = g.getClipBounds();
    g.setColour (theme::grid);
    for (int x = (clip.getX() / 24) * 24; x < clip.getRight(); x += 24)
        for (int y = (clip.getY() / 24) * 24; y < clip.getBottom(); y += 24)
            g.fillRect ((float) x, (float) y, 1.5f, 1.5f);

    // Cables: colour by type, thickness and brightness follow the signal of the source node
    for (auto& c : canvas.patch.getCables())
    {
        auto* sv = canvas.viewFor (c.srcNode);
        if (sv == nullptr || canvas.viewFor (c.dstNode) == nullptr) continue;
        const float m = sv->getNode().meter.load();
        const float lvl = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (m, -60.0f) + 60.0f) / 60.0f);
        const auto path = cablePath (canvas.portInWorld ({ c.srcNode, c.srcPort, c.cv, true }), canvas.portInWorld ({ c.dstNode, c.dstPort, c.cv, false }));
        const auto col = c.cv ? theme::cv : theme::audio;
        g.setColour (col.withAlpha (0.18f + 0.25f * lvl));
        g.strokePath (path, juce::PathStrokeType (5.0f + 4.0f * lvl));
        g.setColour (col.withAlpha (0.55f + 0.45f * lvl));
        g.strokePath (path, juce::PathStrokeType (2.2f));
    }

    if (canvas.dragging)
    {
        const auto from = canvas.portInWorld (canvas.dragFrom);
        const auto path = canvas.dragFrom.output ? cablePath (from, canvas.dragTo) : cablePath (canvas.dragTo, from);
        juce::Path dashed;
        const float dash[] = { 6.0f, 4.0f };
        juce::PathStrokeType (2.0f).createDashedStroke (dashed, path, dash, 2);
        g.setColour (canvas.dragFrom.cv ? theme::cv : theme::audio);
        g.fillPath (dashed);
    }
}

void GraphCanvas::World::mouseDown (const juce::MouseEvent& e)
{
    canvas.select (-1);
    if (e.mods.isPopupMenu())
    {
        const int ci = canvas.cableAt (e.position);
        if (ci >= 0)
        {
            juce::PopupMenu m;
            m.addItem (1, "Disconnect cable");
            const Cable c = canvas.patch.getCables()[(size_t) ci];
            m.showMenuAsync (juce::PopupMenu::Options(), [this, c] (int r) { if (r == 1) canvas.patch.disconnect (c); });
        }
        else canvas.addNodeMenu (e.position);
        return;
    }
    panning = true;
    panStart = e.getEventRelativeTo (&canvas).position;
    offsetStart = canvas.offset;
}

void GraphCanvas::World::mouseDrag (const juce::MouseEvent& e)
{
    if (! panning) return;
    canvas.offset = offsetStart + (e.getEventRelativeTo (&canvas).position - panStart);
    canvas.offset.x = juce::jmin (0.0f, canvas.offset.x);
    canvas.offset.y = juce::jmin (0.0f, canvas.offset.y);
    canvas.applyTransform();
}

void GraphCanvas::World::mouseUp (const juce::MouseEvent&) { panning = false; }

void GraphCanvas::World::mouseDoubleClick (const juce::MouseEvent& e) { canvas.addNodeMenu (e.position); }

void GraphCanvas::World::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto pc = e.getEventRelativeTo (&canvas).position;          // point under the mouse stays put
    const auto pw = (pc - canvas.offset) / canvas.zoom;
    canvas.zoom = juce::jlimit (0.4f, 1.6f, canvas.zoom * (1.0f + w.deltaY * 0.6f));
    canvas.offset = pc - pw * canvas.zoom;
    canvas.offset.x = juce::jmin (0.0f, canvas.offset.x);
    canvas.offset.y = juce::jmin (0.0f, canvas.offset.y);
    canvas.applyTransform();
}

} // namespace bp
