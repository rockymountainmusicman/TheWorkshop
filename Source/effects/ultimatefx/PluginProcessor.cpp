#include "PluginProcessor.h"

juce::AudioProcessorValueTreeState::ParameterLayout UltimateFXProcessor::layout()
{
    using namespace ufx;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (int i = 0; i < kParams; ++i)
    {
        const auto& p = paramInfo()[(size_t) i];
        const juce::ParameterID id { p.id, 1 };
        if (i == pStyle)
        {
            juce::StringArray names;
            for (auto& m : machines()) names.add (m.name);
            l.add (std::make_unique<juce::AudioParameterChoice> (id, p.name, names, (int) p.def));
        }
        else if (i == pProgram) l.add (std::make_unique<juce::AudioParameterInt> (id, p.name, 0, kPrograms - 1, 0));
        else if (i == pFreeze) l.add (std::make_unique<juce::AudioParameterBool> (id, p.name, false));
        else
        {
            juce::NormalisableRange<float> r (p.lo, p.hi);
            if (p.centre > p.lo && p.centre < p.hi && i != pMix && i != pOutput && i != pPitchA && i != pPitchB && i != pFine)
                r.setSkewForCentre (p.centre);
            l.add (std::make_unique<juce::AudioParameterFloat> (id, p.name, r, p.def, juce::AudioParameterFloatAttributes().withLabel (p.unit)));
        }
    }
    return l;
}

UltimateFXProcessor::UltimateFXProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "UltimateFX", layout())
{
    for (int i = 0; i < ufx::kParams; ++i) params[(size_t) i] = state.getParameter (ufx::paramInfo()[(size_t) i].id);
    // the first machine's own starting settings
    ufx::Processor scratch;
    for (int i = 0; i < ufx::kParams; ++i) params[(size_t) i]->setValueNotifyingHost (params[(size_t) i]->convertTo0to1 (scratch.get (i)));
    pull();
}

void UltimateFXProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    pull();
    const int n = b.getNumSamples();
    for (int c = b.getNumChannels(); c < getTotalNumOutputChannels(); ++c) b.clear (c, 0, n);
    if (b.getNumChannels() >= 2) engine.process (b.getWritePointer (0), b.getWritePointer (1), n);
    else if (b.getNumChannels() == 1)
    {
        // mono: run it as a pair and fold the two sides back together
        juce::HeapBlock<float> copy ((size_t) n);
        std::memcpy (copy.get(), b.getReadPointer (0), sizeof (float) * (size_t) n);
        auto* l = b.getWritePointer (0);
        engine.process (l, copy.get(), n);
        for (int i = 0; i < n; ++i) l[i] = 0.5f * (l[i] + copy[i]);
    }
}

void UltimateFXProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto x = state.copyState().createXml()) copyXmlToBinary (*x, dest);
}
void UltimateFXProcessor::setStateInformation (const void* data, int size)
{
    if (auto x = getXmlFromBinary (data, size)) if (x->hasTagName (state.state.getType())) state.replaceState (juce::ValueTree::fromXml (*x));
}

// the editor drives the host parameters, so automation and undo in the host see every move
namespace
{
struct UltimateHostControls final : ufx::UltimateControls
{
    explicit UltimateHostControls (UltimateFXProcessor& p) : plugin (p) {}
    float get (int id) override { auto* q = plugin.params[(size_t) id]; return q->convertFrom0to1 (q->getValue()); }
    void set (int id, float v) override { auto* q = plugin.params[(size_t) id]; q->setValueNotifyingHost (q->convertTo0to1 (v)); plugin.pull(); }
    void begin (int id) override { plugin.params[(size_t) id]->beginChangeGesture(); }
    void end (int id) override { plugin.params[(size_t) id]->endChangeGesture(); }
    void pickStyle (int s) override
    {
        // the machine's starting settings, written through the host parameters
        ufx::Processor scratch; scratch.loadStyleDefaults (s);
        for (int i = 0; i < ufx::kParams; ++i)
        {
            auto* q = plugin.params[(size_t) i];
            q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (scratch.get (i))); q->endChangeGesture();
        }
        plugin.pull();
    }
    UltimateFXProcessor& plugin;
};

struct UltimateEditor final : juce::AudioProcessorEditor
{
    explicit UltimateEditor (UltimateFXProcessor& p) : AudioProcessorEditor (p), controls (p), face (p.engine, controls)
    {
        addAndMakeVisible (face);
        setSize (face.getWidth(), face.getHeight());
        setResizable (true, true);
        setResizeLimits (face.getWidth() / 2, face.getHeight() / 2, face.getWidth() * 3, face.getHeight() * 3);
        getConstrainer()->setFixedAspectRatio ((double) face.getWidth() / face.getHeight());
    }
    void resized() override { face.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) ufx::UltimateFace::W)); }
    UltimateHostControls controls;
    ufx::UltimateFace face;
};
}

juce::AudioProcessorEditor* UltimateFXProcessor::createEditor() { return new UltimateEditor (*this); }
