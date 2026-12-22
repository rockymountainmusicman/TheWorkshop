#include "PluginProcessor.h"

juce::AudioProcessorValueTreeState::ParameterLayout TheDynamoProcessor::layout()
{
    using namespace dynamo;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (int i = 0; i < kParams; ++i)
    {
        const auto& p = paramInfo()[(size_t) i];
        const juce::ParameterID id { p.id, 1 };
        if (i == pStyle)
        {
            juce::StringArray names;
            for (auto& v : voices()) names.add (v.name);
            l.add (std::make_unique<juce::AudioParameterChoice> (id, p.name, names, (int) p.def));
        }
        else if (i == pMode) l.add (std::make_unique<juce::AudioParameterInt> (id, p.name, 0, 3, 0));
        else if (i == pAutoRelease) l.add (std::make_unique<juce::AudioParameterBool> (id, p.name, false));
        else
        {
            juce::NormalisableRange<float> r (p.lo, p.hi);
            if (p.centre > p.lo && p.centre < p.hi && i != pMix && i != pLink && i != pCharacter && i != pAttackAmt && i != pSustainAmt && i != pInput && i != pOutput && i != pMakeup)
                r.setSkewForCentre (p.centre);
            l.add (std::make_unique<juce::AudioParameterFloat> (id, p.name, r, p.def, juce::AudioParameterFloatAttributes().withLabel (p.unit)));
        }
    }
    return l;
}

TheDynamoProcessor::TheDynamoProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "TheDynamo", layout())
{
    for (int i = 0; i < dynamo::kParams; ++i) params[(size_t) i] = state.getParameter (dynamo::paramInfo()[(size_t) i].id);
    pull();
}

void TheDynamoProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    pull();
    const int n = b.getNumSamples();
    if (b.getNumChannels() >= 2) engine.process (b.getWritePointer (0), b.getWritePointer (1), n);
    else if (b.getNumChannels() == 1)
    {
        // mono: run it as a linked pair and keep the left
        juce::HeapBlock<float> copy ((size_t) n);
        std::memcpy (copy.get(), b.getReadPointer (0), sizeof (float) * (size_t) n);
        engine.process (b.getWritePointer (0), copy.get(), n);
    }
}

void TheDynamoProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto x = state.copyState().createXml()) copyXmlToBinary (*x, dest);
}
void TheDynamoProcessor::setStateInformation (const void* data, int size)
{
    if (auto x = getXmlFromBinary (data, size)) if (x->hasTagName (state.state.getType())) state.replaceState (juce::ValueTree::fromXml (*x));
}

// the editor drives the host parameters, so automation and undo in the host see every move
namespace
{
struct DynamoHostControls final : dynamo::DynamoControls
{
    explicit DynamoHostControls (TheDynamoProcessor& p) : plugin (p) {}
    float get (int id) override { auto* q = plugin.params[(size_t) id]; return q->convertFrom0to1 (q->getValue()); }
    void set (int id, float v) override { auto* q = plugin.params[(size_t) id]; q->setValueNotifyingHost (q->convertTo0to1 (v)); plugin.pull(); }
    void begin (int id) override { plugin.params[(size_t) id]->beginChangeGesture(); }
    void end (int id) override { plugin.params[(size_t) id]->endChangeGesture(); }
    void pickStyle (int s) override
    {
        // the style's starting settings, written through the host parameters
        dynamo::Processor scratch; scratch.loadStyleDefaults (s);
        for (int i = 0; i < dynamo::kParams; ++i)
        {
            auto* q = plugin.params[(size_t) i];
            q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (dynamo::getParam (scratch, i))); q->endChangeGesture();
        }
        plugin.pull();
    }
    TheDynamoProcessor& plugin;
};

struct DynamoEditor final : juce::AudioProcessorEditor
{
    explicit DynamoEditor (TheDynamoProcessor& p) : AudioProcessorEditor (p), controls (p), face (p.engine, controls)
    {
        addAndMakeVisible (face);
        setSize (face.getWidth(), face.getHeight());
        setResizable (true, true);
        setResizeLimits (face.getWidth() / 2, face.getHeight() / 2, face.getWidth() * 3, face.getHeight() * 3);
        getConstrainer()->setFixedAspectRatio ((double) face.getWidth() / face.getHeight());
    }
    void resized() override
    {
        const float s = (float) getWidth() / 780.0f;
        face.setTransform (juce::AffineTransform::scale (s));
    }
    DynamoHostControls controls;
    dynamo::DynamoFace face;
};
}

juce::AudioProcessorEditor* TheDynamoProcessor::createEditor() { return new DynamoEditor (*this); }

