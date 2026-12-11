#pragma once
// The node canvas: pan (drag the background), zoom (mouse wheel), double-click to add a node,
// drag from a port to another port to draw a cable, right-click on a cable to remove it,
// Delete key to remove the selected node.
#include "NodeView.h"
#include <map>

namespace bp
{

class GraphCanvas : public juce::Component, private juce::ChangeListener
{
public:
    explicit GraphCanvas (PatchModel&);
    ~GraphCanvas() override;

    PatchModel& patch;

    void tick();                                    // ~30 Hz from the editor: meters, knobs, cable pulse
    void syncViews();                               // rebuild/move node views after a patch change
    void fitAll();                                  // zoom/pan so that every node is visible

    // Used by NodeView
    void select (int id);
    bool isSelected (int id) const { return selected == id; }
    bool isPortConnected (const PortRef&) const;
    void beginCable (const PortRef& from);
    void dragCable (juce::Point<float> worldPos);
    void endCable (juce::Point<float> worldPos);
    void removeNode (int id);
    void repaintCables() { world.repaint(); }

    // Connects two ports in either order; returns the message shown to the user (empty = ok).
    juce::String connectPorts (const PortRef& a, const PortRef& b);
    void showMessage (const juce::String& msg, bool isError);
    void addNodeMenu (juce::Point<float> worldPos);

    NodeView* viewFor (int id) const;
    juce::Point<float> portInWorld (const PortRef&) const;

    void resized() override;
    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    class World : public juce::Component
    {
    public:
        explicit World (GraphCanvas& c) : canvas (c) { setInterceptsMouseClicks (true, true); }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    private:
        GraphCanvas& canvas;
        juce::Point<float> panStart, offsetStart;
        bool panning = false;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override { syncViews(); }
    void applyTransform();
    int cableAt (juce::Point<float> worldPos) const;
    static juce::Path cablePath (juce::Point<float> from, juce::Point<float> to);

    World world { *this };
    std::map<int, std::unique_ptr<NodeView>> views;
    juce::Label status;
    int statusTicks = 0;
    int selected = -1;
    float zoom = 1.0f;
    bool pendingFit = false;
    juce::Point<float> offset { 0.0f, 0.0f };

    // Cable being drawn
    bool dragging = false;
    PortRef dragFrom;
    juce::Point<float> dragTo;

    friend class World;
};

} // namespace bp
