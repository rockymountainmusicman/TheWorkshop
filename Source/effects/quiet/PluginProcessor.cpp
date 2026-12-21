#include "PluginProcessor.h"
#include "PluginEditor.h"

using APF = juce::AudioParameterFloat;

namespace
{
    std::unique_ptr<APF> fl (const char* id, const char* name, juce::NormalisableRange<float> range, float def, int decimals)
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, range, def,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([decimals] (float v, int) { return juce::String (v, decimals); })
                .withValueFromStringFunction ([] (const juce::String& t) { return t.getFloatValue(); }));
    }
    juce::NormalisableRange<float> logRange (float lo, float hi)
    {
        juce::NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (std::sqrt (lo * hi));
        return r;
    }
    std::unique_ptr<APF> hz (const char* id, const char* name, float def)
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, logRange (20.f, 20000.f), def,
            juce::AudioParameterFloatAttributes()
                .withStringFromValueFunction ([] (float v, int) { return v >= 1000.f ? juce::String (v / 1000.f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; })
                .withValueFromStringFunction ([] (const juce::String& t)
                {
                    const auto s = t.trim().toLowerCase();
                    return s.containsChar ('k') ? s.getFloatValue() * 1000.f : s.getFloatValue();
                }));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout QuietProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    juce::StringArray modes;
    for (int i = 0; i < quiet::kNumModes; ++i) modes.add (quiet::modeName (i));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "mode", 1 }, "Noise Source", modes, quiet::modeBoth));
    l.add (fl ("reduction",   "Reduction",   { 0.f, 60.f, 0.1f }, 18.f, 1));
    l.add (fl ("sensitivity", "Sensitivity", { -12.f, 24.f, 0.1f }, 6.f, 1));
    l.add (std::make_unique<APF> (juce::ParameterID { "release", 1 }, "Release", logRange (10.f, 1000.f), 150.f,
               juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v)); })));
    l.add (fl ("smoothing",   "Smoothing",   { 0.f, 100.f, 0.1f }, 50.f, 0));
    l.add (hz ("low",  "Low",  20.f));
    l.add (hz ("high", "High", 20000.f));
    l.add (fl ("mix",    "Mix",    { 0.f, 100.f, 0.1f }, 100.f, 0));
    l.add (fl ("output", "Output", { -24.f, 24.f, 0.1f }, 0.f, 1));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "link", 1 }, "Stereo Link", true));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "listen", 1 }, "Listen To Noise", false));
    return l;
}

QuietProcessor::QuietProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    denoiser.prepare (48000.0);
    setLatencySamples (denoiser.latencySamples());
}

bool QuietProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono()) && in == out;
}

quiet::Params QuietProcessor::readParams() const
{
    auto v = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    quiet::Params p;
    p.mode = (int) v ("mode");
    p.reductionDb = v ("reduction");
    p.sensitivityDb = v ("sensitivity");
    p.releaseMs = v ("release");
    p.smoothing = v ("smoothing") / 100.0;
    p.lowHz = v ("low");
    p.highHz = v ("high");
    p.mix = v ("mix") / 100.0;
    p.outputDb = v ("output");
    p.link = v ("link") > 0.5;
    p.listenNoise = v ("listen") > 0.5;
    return p;
}

void QuietProcessor::prepareToPlay (double sampleRate, int)
{
    denoiser.prepare (sampleRate);   // the noise print is kept (it is stored by frequency, so it fits any sample rate)
    denoiser.update (readParams());
    setLatencySamples (denoiser.latencySamples());
}

void QuietProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), nch = buffer.getNumChannels();
    if (n == 0 || nch == 0) return;
    denoiser.update (readParams());

    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (nch > 1 ? 1 : 0);
    float pin = 0.0f, pout = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float a = l[i], b = nch > 1 ? r[i] : l[i];
        pin = juce::jmax (pin, std::abs (a), std::abs (b));
        denoiser.process (a, b);
        l[i] = a;
        if (nch > 1) r[i] = b;
        pout = juce::jmax (pout, std::abs (a), std::abs (b));
    }
    inPeak.store (juce::jmax (inPeak.load(), pin));
    outPeak.store (juce::jmax (outPeak.load(), pout));
}

//==============================================================================
namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    // mode: 0 = noise print, 1 = adaptive, 2 = print + adaptive
    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
            { "Default",                 {} },
            { "Gentle Clean-up",         { { "reduction", 9.f }, { "sensitivity", 3.f }, { "smoothing", 70.f } } },
            { "Dialogue / Podcast",      { { "reduction", 15.f }, { "sensitivity", 6.f }, { "release", 120.f }, { "low", 60.f } } },
            { "Vocal Booth Room Tone",   { { "reduction", 12.f }, { "sensitivity", 4.f }, { "release", 200.f }, { "smoothing", 60.f } } },
            { "Guitar Amp Hiss",         { { "reduction", 20.f }, { "sensitivity", 6.f }, { "release", 250.f }, { "low", 2500.f } } },
            { "Tape Hiss",               { { "reduction", 14.f }, { "sensitivity", 3.f }, { "release", 300.f }, { "low", 3000.f }, { "smoothing", 70.f } } },
            { "Hum And Rumble",          { { "mode", 0.f }, { "reduction", 30.f }, { "sensitivity", 6.f }, { "high", 400.f } } },
            { "Air Con / Fan",           { { "mode", 0.f }, { "reduction", 20.f }, { "sensitivity", 6.f }, { "release", 150.f } } },
            { "Field Recording (Adaptive)", { { "mode", 1.f }, { "reduction", 14.f }, { "sensitivity", 5.f }, { "release", 180.f } } },
            { "Heavy Restoration",       { { "mode", 2.f }, { "reduction", 36.f }, { "sensitivity", 9.f }, { "release", 90.f }, { "smoothing", 80.f } } },
        };
        return t;
    }
}

int QuietProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String QuietProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void QuietProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (p->paramID != "output") p->setValueNotifyingHost (p->getDefaultValue());
    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
    // the noise print is kept: a factory preset changes the settings, not what your noise sounds like
}

juce::AudioProcessorEditor* QuietProcessor::createEditor() { return new QuietEditor (*this); }

void QuietProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("PRINT"), nullptr);
    const auto print = denoiser.getPrint();
    if (print.valid())
    {
        juce::ValueTree pt ("PRINT");
        pt.setProperty ("nyquist", print.nyquist, nullptr);
        juce::MemoryBlock mb (print.power.data(), print.power.size() * sizeof (float));
        pt.setProperty ("power", mb.toBase64Encoding(), nullptr);
        state.appendChild (pt, nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void QuietProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            quiet::NoisePrint print;
            const auto pt = tree.getChildWithName ("PRINT");
            if (pt.isValid())
            {
                juce::MemoryBlock mb;
                if (mb.fromBase64Encoding (pt.getProperty ("power").toString()) && mb.getSize() == (size_t) quiet::kGrid * sizeof (float))
                {
                    std::memcpy (print.power.data(), mb.getData(), mb.getSize());
                    print.nyquist = (double) pt.getProperty ("nyquist", 0.0);
                }
                tree.removeChild (pt, nullptr);
            }
            apvts.replaceState (tree);
            denoiser.setPrint (print);   // a state without a print clears it (so presets and sessions match what you saved)
        }
}

