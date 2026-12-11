// Renders the editor with an example patch to a PNG (needs a display: run with xvfb-run on Linux)
// and exercises the canvas cable logic. Usage: BipolarUISnapshot out.png
#include "PluginEditor.h"
#include <cstdio>

using namespace bp;

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what, const juce::String& d = {})
    { std::printf ("[%s] %s %s\n", ok ? " OK " : "FAIL", what, d.toRawUTF8()); if (! ok) ++failures; };

    BipolarProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000.0, 256);
    proc.prepareToPlay (48000.0, 256);

    auto& m = proc.patch;
    juce::File out (argc > 1 ? juce::String (argv[1]) : juce::String ("ui.png"));
    auto writePng = [] (const juce::Image& img, const juce::File& f)
    {
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("Image: %s\n", f.getFullPathName().toRawUTF8());
    };

    // 1. The default rig, as a new user sees it (zoomed to fit)
    {
        std::unique_ptr<BipolarEditor> ed (dynamic_cast<BipolarEditor*> (proc.createEditor()));
        ed->setSize (1280, 760);
        juce::AudioBuffer<float> buf (2, 256); juce::MidiBuffer midi;
        for (int b = 0; b < 100; ++b)
        {
            for (int i = 0; i < 256; ++i)
            {
                const float v = 0.4f * std::sin (2.0f * juce::MathConstants<float>::pi * 41.2f * (float) (b * 256 + i) / 48000.0f);
                buf.setSample (0, i, v); buf.setSample (1, i, v);
            }
            proc.processBlock (buf, midi);
        }
        ed->getCanvas().syncViews();
        ed->getCanvas().fitAll();
        ed->getCanvas().tick();
        writePng (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), out.getSiblingFile (out.getFileNameWithoutExtension() + "-default.png"));
        check (m.getNodes().size() == 9, "Default rig shown (9 nodes)");
    }

    // 2. Example patch + canvas cable logic
    m.loadMinimal();
    for (auto& c : std::vector<Cable> (m.getCables())) m.disconnect (c);
    const int di = m.getNodes()[2].id;
    m.moveNode (PatchModel::inputId, 30, 240);
    m.moveNode (di, 470, 60);
    const int sp = m.addNode ("splitter", 220, 200);
    const int vca = m.addNode ("gain_vca", 470, 300);
    const int fb = m.addNode ("feedback", 470, 480);
    const int mx = m.addNode ("mixer", 740, 140);
    m.moveNode (PatchModel::outputId, 1040, 260);
    m.setParam (sp, "mode", 2);
    m.setParam (vca, "gain", -4.0f);
    m.setBypass (fb, true);
    m.connect ({ PatchModel::inputId, 0, sp, 0 });
    m.connect ({ sp, 0, di, 0 });
    m.connect ({ sp, 1, vca, 0 });
    m.connect ({ sp, 2, fb, 0 });
    m.connect ({ di, 0, mx, 0 });
    m.connect ({ vca, 0, mx, 1 });
    m.connect ({ fb, 0, mx, 2 });
    m.name = "Example 3-band";
    m.storeScene (0); m.storeScene (2);

    std::unique_ptr<BipolarEditor> ed (dynamic_cast<BipolarEditor*> (proc.createEditor()));
    ed->setSize (1280, 760);
    auto& canvas = ed->getCanvas();
    canvas.syncViews();

    // Cable drawn with the mouse logic: from Mixer output to the Output input
    auto target = canvas.portInWorld ({ PatchModel::outputId, 0, false, false });
    canvas.beginCable ({ mx, 0, false, true });
    canvas.dragCable (target);
    canvas.endCable (target);
    check (std::find (m.getCables().begin(), m.getCables().end(), Cable { mx, 0, PatchModel::outputId, 0, false }) != m.getCables().end(),
           "Cable drawn by dragging from port to port");
    auto err = canvas.connectPorts ({ mx, 0, false, true }, { vca, 0, true, false });
    check (err.isNotEmpty(), "Audio cable on CV input refused:", err);
    err = canvas.connectPorts ({ mx, 0, false, true }, { sp, 0, false, false });
    check (err.isNotEmpty(), "Loop refused:", err);
    canvas.showMessage (err, true);

    // Picking up a connected input moves its cable
    const auto vin = canvas.portInWorld ({ vca, 0, false, false });
    canvas.beginCable ({ vca, 0, false, false });
    canvas.endCable (vin);
    check (std::find (m.getCables().begin(), m.getCables().end(), Cable { sp, 1, vca, 0, false }) != m.getCables().end(),
           "Input grabbed and dropped on the same port: cable reconnected");

    // Some sound so meters and cables light up
    juce::AudioBuffer<float> buf (2, 256); juce::MidiBuffer midi;
    for (int b = 0; b < 200; ++b)
    {
        for (int i = 0; i < 256; ++i)
        {
            const float v = 0.4f * std::sin (2.0f * juce::MathConstants<float>::pi * 41.2f * (float) (b * 256 + i) / 48000.0f)
                          + 0.1f * std::sin (2.0f * juce::MathConstants<float>::pi * 1500.0f * (float) (b * 256 + i) / 48000.0f);
            buf.setSample (0, i, v); buf.setSample (1, i, v);
        }
        proc.processBlock (buf, midi);
    }
    canvas.syncViews();
    canvas.tick();
    ed->resized();

    writePng (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), out);

    // Save the example patch for the repository
    if (argc > 2) juce::File (argv[2]).replaceWithText (m.toValueTree().toXmlString());

    ed.reset();
    return failures == 0 ? 0 : 1;
}
