#include "PluginProcessor.h"
#include "RaqFace.h"

juce::AudioProcessorValueTreeState::ParameterLayout RaqProcessor::layout()
{
    using namespace raq;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto make = [] (const Control& c) -> std::unique_ptr<juce::RangedAudioParameter>
    {
        const juce::ParameterID id { c.id, 1 };
        if (c.kind == Kind::toggle) return std::make_unique<juce::AudioParameterBool> (id, c.name, c.def > 0.5f);
        if (c.kind == Kind::step)
        {
            juce::StringArray names; for (auto& s : c.steps) names.add (s);
            return std::make_unique<juce::AudioParameterChoice> (id, c.name, names, (int) c.def);
        }
        juce::NormalisableRange<float> r (c.lo, c.hi);
        if (c.log) r.setSkewForCentre (std::sqrt (c.lo * c.hi));
        return std::make_unique<juce::AudioParameterFloat> (id, c.name, r, c.def, juce::AudioParameterFloatAttributes().withLabel (c.unit));
    };
    for (int i = 0; i < kGlobals; ++i) l.add (make (table().c[(size_t) i]));
    for (int u = 0; u < kUnits; ++u)       // a folder per unit in hosts that show them
    {
        auto g = std::make_unique<juce::AudioProcessorParameterGroup> (units()[(size_t) u].id, units()[(size_t) u].name, " | ");
        for (int i = 0; i < table().count (u); ++i) g->addChild (make (table().c[(size_t) param (u, i)]));
        l.add (std::move (g));
    }
    return l;
}

RaqProcessor::RaqProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "RaQ", layout())
{
    for (auto& c : raq::table().c) params.push_back (state.getParameter (c.id));
    pull();
}

void RaqProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    pull();
    const int n = b.getNumSamples();
    if (b.getNumChannels() >= 2) engine.process (b.getWritePointer (0), b.getWritePointer (1), n);
    else if (b.getNumChannels() == 1)
        for (int at = 0; at < n;)      // mono: run it as a pair and keep the left
        {
            const int m = std::min (n - at, (int) right.size());
            if (m <= 0) break;
            std::copy_n (b.getReadPointer (0, at), m, right.data());
            engine.process (b.getWritePointer (0, at), right.data(), m);
            at += m;
        }
}

void RaqProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto x = state.copyState().createXml()) copyXmlToBinary (*x, dest);
}
void RaqProcessor::setStateInformation (const void* data, int size)
{
    if (auto x = getXmlFromBinary (data, size)) if (x->hasTagName (state.state.getType())) state.replaceState (juce::ValueTree::fromXml (*x));
}

// the editor drives the host parameters, so automation and undo in the host see every move
namespace
{
struct RaqHostControls final : raq::RaqControls
{
    explicit RaqHostControls (RaqProcessor& p) : plugin (p) {}
    float get (int id) override { auto* q = plugin.params[(size_t) id]; return q->convertFrom0to1 (q->getValue()); }
    void set (int id, float v) override { auto* q = plugin.params[(size_t) id]; q->setValueNotifyingHost (q->convertTo0to1 (v)); plugin.engine.set (id, v); }
    void begin (int id) override { plugin.params[(size_t) id]->beginChangeGesture(); }
    void end (int id) override { plugin.params[(size_t) id]->endChangeGesture(); }
    RaqProcessor& plugin;
};

struct RaqEditor final : juce::AudioProcessorEditor, private juce::Timer
{
    explicit RaqEditor (RaqProcessor& p) : AudioProcessorEditor (p), plugin (p), controls (p), face (p.engine, controls)
    {
        addAndMakeVisible (face);
        setResizable (true, true);
        setResizeLimits (raq::RaqFace::W / 2, raq::RaqFace::H / 2, raq::RaqFace::W * 2, raq::RaqFace::H * 2);
        getConstrainer()->setFixedAspectRatio ((double) raq::RaqFace::W / raq::RaqFace::H);
        // start at a size that fits the screen
        double s = 1.0;
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) s = std::min (1.0, (d->userArea.getHeight() - 120) / (double) raq::RaqFace::H);
        s = std::max (0.5, s);
        setSize ((int) std::lround (raq::RaqFace::W * s), (int) std::lround (raq::RaqFace::H * s));
        startTimerHz (30);
    }
    void resized() override { face.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) raq::RaqFace::W)); }
    // with the transport stopped some hosts don't call processBlock: keep the engine (and the drawn curve) in step
    void timerCallback() override { plugin.pull(); }
    RaqProcessor& plugin; RaqHostControls controls; raq::RaqFace face;
};
}

juce::AudioProcessorEditor* RaqProcessor::createEditor() { return new RaqEditor (*this); }
