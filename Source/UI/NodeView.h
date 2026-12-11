#pragma once
// One node on the canvas: a card with title, bypass, level meter, ports on the sides and the
// node's knobs inside (ComfyUI style). Talks to the patch only through GraphCanvas.
#include <juce_gui_basics/juce_gui_basics.h>
#include "Engine/PatchModel.h"

namespace bp
{
class GraphCanvas;

struct PortRef
{
    int nodeId = -1, port = 0;
    bool cv = false, output = false;
    bool valid() const { return nodeId >= 0; }
};

class NodeView : public juce::Component
{
public:
    // Layout (pixels at zoom 1)
    static constexpr int margin = 7;      // room for the port circles outside the card
    static constexpr int titleH = 26;
    static constexpr int rowH = 18;       // one port row
    static constexpr int cellW = 56, cellH = 64;
    static constexpr int fileRowH = 28;

    NodeView (GraphCanvas&, int nodeId, NodePtr node);
    ~NodeView() override;

    int getNodeId() const { return id; }
    DSPNode& getNode() const { return *node; }
    bool isMoving() const { return moving; }

    juce::Point<float> getPortPosition (const PortRef&) const;   // in this component's coordinates
    PortRef portAt (juce::Point<float> local) const;
    void syncFromModel();                                         // knob values, bypass, meter

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    struct Control
    {
        NodeParam* param = nullptr;
        std::unique_ptr<juce::Slider> slider;
        std::unique_ptr<juce::ComboBox> combo;
        std::unique_ptr<juce::TextButton> button;
        std::unique_ptr<juce::Label> label;
    };

    int inRows() const  { return node->getNumAudioIns() + node->getNumCVIns(); }
    int outRows() const { return node->getNumAudioOuts() + node->getNumCVOuts(); }
    int columns() const;
    int knobsTop() const;
    juce::Rectangle<float> body() const { return getLocalBounds().toFloat().reduced ((float) margin, 0.0f); }
    juce::Rectangle<float> bypassArea() const;
    void showMenu();
    void showFileMenu (int slot);
    juce::String fileButtonText (int slot) const;
    int fileSlotsTop() const;

    GraphCanvas& canvas;
    const int id;
    NodePtr node;
    std::vector<std::unique_ptr<Control>> controls;
    std::vector<std::unique_ptr<juce::TextButton>> fileButtons;   // IR slots...
    juce::StringArray shownPaths;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ComponentDragger dragger;
    bool moving = false, cabling = false, shownBypass = false;
    float shownMeter = 0.0f;
};

} // namespace bp
