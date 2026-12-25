#include "PluginEditor.h"

NamFxEditor::NamFxEditor (NamFxProcessor& p) : AudioProcessorEditor (&p), processor (p)
{
    setResizable (true, true);
    face = std::make_unique<NamFace> (*this, 1.0f, [this] { if (face != nullptr) fit(); });
    addAndMakeVisible (*face);
    face->toBack();                          // under the window's resize corner
    fit();
    processor.addChangeListener (this);
}

NamFxEditor::~NamFxEditor() { processor.removeChangeListener (this); }

// The panel has a new height: a section was folded away or opened.
void NamFxEditor::fit()
{
    if (onPanelResized) { onPanelResized(); return; }
    const int w = NamFace::baseW, h = face->height();
    const float scale = getWidth() > 0 ? (float) getWidth() / (float) w : 1.0f;
    getConstrainer()->setFixedAspectRatio ((double) w / (double) h);
    setResizeLimits (w / 2, h / 2, w * 3, h * 3);
    setSize (juce::roundToInt ((float) w * scale), juce::roundToInt ((float) h * scale));
}

juce::RangedAudioParameter* NamFxEditor::param (int id) const
{
    static constexpr const char* ids[] = { "ingain", "outgain", "eqplace", "prebass", "premid", "pretreble", "postbass", "postmid", "posttreble", "match" };
    if (id == version) return processor.apvts.getParameter ("version");
    return juce::isPositiveAndBelow (id, juce::numElementsInArray (ids)) ? processor.apvts.getParameter (ids[id]) : nullptr;
}

float NamFxEditor::get (int id) const
{
    if (id == levelsFolded) return processor.levelsFolded ? 1.0f : 0.0f;
    if (id == eqFolded)     return processor.eqFolded ? 1.0f : 0.0f;
    auto* p = param (id);
    return p != nullptr ? p->convertFrom0to1 (p->getValue()) : 0.0f;
}

void NamFxEditor::set (int id, float v)
{
    if (id == levelsFolded)  processor.levelsFolded = v > 0.5f;
    else if (id == eqFolded) processor.eqFolded = v > 0.5f;
    else if (auto* p = param (id))
        if (const float to = p->convertTo0to1 (v); ! juce::approximatelyEqual (to, p->getValue())) p->setValueNotifyingHost (to);
}

void NamFxEditor::begin (int id) { if (auto* p = param (id)) p->beginChangeGesture(); }
void NamFxEditor::end (int id)   { if (auto* p = param (id)) p->endChangeGesture(); }

void NamFxEditor::choose()
{
    chooser = std::make_unique<juce::FileChooser> ("Load a NAM capture", processor.getLastFolder(), "*.nam");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) load (fc.getResult()); });
}

void NamFxEditor::load (const juce::File& f)
{
    juce::String err;
    failed = processor.loadModel (f, err) ? juce::String() : err;
    face->refresh();
}
