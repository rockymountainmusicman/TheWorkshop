#pragma once

#include "PluginProcessor.h"
#include "NamFace.h"
#include "../../ResizingPanel.h"

class NamFxEditor : public juce::AudioProcessorEditor,
                    public ResizingPanel,
                    public NamControls,
                    private juce::ChangeListener
{
public:
    explicit NamFxEditor (NamFxProcessor&);
    ~NamFxEditor() override;

    void resized() override { if (face != nullptr) face->setBounds (getLocalBounds()); }
    int panelWidth() const override  { return NamFace::baseW; }
    int panelHeight() const override { return face->height(); }

protected:                                   // the standalone NAM Player changes a few of these
    float get (int id) const override;
    void set (int id, float) override;
    void begin (int id) override;
    void end (int id) override;
    juce::String captureName() const override { return processor.hasModel() ? processor.getModelName() : juce::String(); }
    juce::String problem() const override     { return failed.isNotEmpty() ? failed : processor.getStatus(); }
    juce::String hint() const override        { return "Captures are made at 48 kHz, so set your audio interface to 48 kHz for the truest tone."; }
    void choose() override;
    void load (const juce::File&) override;
    bool canClear() const override   { return true; }
    void clear() override            { failed = {}; processor.clearModel(); }
    bool hasMatch() const override   { return true; }
    bool isMatching() const override { return processor.isMatching(); }
    bool hasVersions() const override { return true; }
    juce::String versionNote() const override { return processor.versionNote(); }
    float takeInPeak() override      { return processor.inPeak.exchange (0.0f); }
    float takeOutPeak() override     { return processor.outPeak.exchange (0.0f); }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { failed = {}; face->refresh(); }

private:
    juce::RangedAudioParameter* param (int id) const;
    void fit();

    NamFxProcessor& processor;
    juce::String failed;                     // why the last file would not load
    std::unique_ptr<NamFace> face;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NamFxEditor)
};
