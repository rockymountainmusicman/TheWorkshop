#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout TremProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    const StringArray shapes { "Sine", "Triangle", "Square", "Saw Up", "Saw Down", "Free (draw)" };
    const StringArray divs   { "4/1", "2/1", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32" };
    const StringArray feels  { "Straight", "Triplet", "Dotted" };

    for (int k = 0; k < 2; ++k)
    {
        const String id = k == 0 ? "a_" : "b_";
        const String nm = k == 0 ? "A " : "B ";
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id + "rate", 1 }, nm + "Rate",
            NormalisableRange<float> (0.05f, 20.0f, 0.01f, 0.4f), k == 0 ? 3.0f : 6.0f,
            AudioParameterFloatAttributes().withLabel ("Hz")));
        p.push_back (std::make_unique<AudioParameterBool>   (ParameterID { id + "sync", 1 }, nm + "Sync", true));
        p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id + "div", 1 }, nm + "Division", divs, k == 0 ? 4 : 5));
        p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id + "feel", 1 }, nm + "Feel", feels, 0));
        p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id + "shape", 1 }, nm + "Shape", shapes, 0));
        p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { id + "depth", 1 }, nm + "Depth",
            NormalisableRange<float> (0.0f, 100.0f, 0.1f), 80.0f, AudioParameterFloatAttributes().withLabel ("%")));
        p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { id + "phase", 1 }, nm + "Phase",
            NormalisableRange<float> (0.0f, 360.0f, 1.0f), 0.0f, AudioParameterFloatAttributes().withLabel ("deg")));
        p.push_back (std::make_unique<AudioParameterFloat>  (ParameterID { id + "pan", 1 }, nm + "Pan",
            NormalisableRange<float> (-100.0f, 100.0f, 1.0f), k == 0 ? -100.0f : 100.0f));
    }

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Dry/Wet",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { "autogain", 1 }, "Auto Gain", true));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "xmod", 1 }, "Cross Mod",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "smooth", 1 }, "Smooth",
        NormalisableRange<float> (0.0f, 50.0f, 0.1f, 0.5f), 2.0f, AudioParameterFloatAttributes().withLabel ("ms")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output",
        NormalisableRange<float> (-18.0f, 12.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));

    return { p.begin(), p.end() };
}

TremProcessor::TremProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (int k = 0; k < 2; ++k)
    {
        const juce::String id = k == 0 ? "a_" : "b_";
        lfo[k] = { apvts.getRawParameterValue (id + "rate"),  apvts.getRawParameterValue (id + "sync"),
                   apvts.getRawParameterValue (id + "div"),   apvts.getRawParameterValue (id + "feel"),
                   apvts.getRawParameterValue (id + "shape"), apvts.getRawParameterValue (id + "depth"),
                   apvts.getRawParameterValue (id + "phase"), apvts.getRawParameterValue (id + "pan") };
        for (int i = 0; i < tg::kTable; ++i)
            freeTable[(size_t) k][(size_t) i] = tg::evalShape (tg::Sine, (float) i / (float) tg::kTable, nullptr);
    }
    pMix = apvts.getRawParameterValue ("mix");
    pAuto = apvts.getRawParameterValue ("autogain");
    pXmod = apvts.getRawParameterValue ("xmod");
    pSmooth = apvts.getRawParameterValue ("smooth");
    pOut = apvts.getRawParameterValue ("output");
}

bool TremProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo()))
        || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());   // mono in, stereo out
}

void TremProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    for (int k = 0; k < 2; ++k)
    {
        phase[k] = 0.0; uPrev[k] = 1.0f; smoothGain[k] = 1.0f;
        makeup[k].reset (sr, 0.05);
        makeup[k].setCurrentAndTargetValue (1.0f);
    }
    wasPlaying = false;
}

void TremProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nch = juce::jmin (buffer.getNumChannels(), 2);
    if (getTotalNumInputChannels() == 1 && nch == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);   // mono in, stereo out: same signal on both sides
    else
        for (int i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
            buffer.clear (i, 0, n);
    if (nch == 0 || n == 0) return;

    // ---- host tempo / position
    double bpm = 120.0, ppq = 0.0;
    bool playing = false, hasPpq = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = juce::jmax (20.0, *b);
            playing = pos->getIsPlaying();
            if (auto q = pos->getPpqPosition()) { ppq = *q; hasPpq = true; }
        }

    // ---- per-block LFO settings
    int shape[2];
    double inc[2];
    float depth[2], offset[2], infl[2][2], meanU[2];
    float table[2][tg::kTable];

    for (int k = 0; k < 2; ++k)
    {
        const bool sync = lfo[k].sync->load() > 0.5f;
        shape[k] = (int) lfo[k].shape->load();
        depth[k] = lfo[k].depth->load() * 0.01f;
        offset[k] = lfo[k].phase->load() / 360.0f;

        for (int i = 0; i < tg::kTable; ++i) table[k][i] = freeTable[(size_t) k][(size_t) i].load();
        if (shape[k] == tg::Free)
        {
            float s = 0.0f;
            for (int i = 0; i < tg::kTable; ++i) s += table[k][i];
            meanU[k] = s / (float) tg::kTable;
        }
        else meanU[k] = 0.5f;

        const float pan = lfo[k].pan->load() * 0.01f;       // -1 = left only ... +1 = right only
        infl[k][0] = juce::jmin (1.0f, 1.0f - pan);
        infl[k][1] = juce::jmin (1.0f, 1.0f + pan);
        if (nch == 1) infl[k][0] = 1.0f;                    // mono: no side to choose, tremolo the whole signal

        if (sync)
        {
            const double len = tg::noteBeats ((int) lfo[k].div->load(), (int) lfo[k].feel->load());
            inc[k] = bpm / 60.0 / len / sr;
            if (playing && hasPpq)
            {
                const double target = std::fmod (ppq / len, 1.0);
                double diff = target - phase[k];
                diff -= std::floor (diff + 0.5);               // wrap to -0.5..0.5
                if (std::abs (diff) > 0.01 || ! wasPlaying) phase[k] = target < 0 ? target + 1.0 : target;
            }
        }
        else inc[k] = (double) lfo[k].rate->load() / sr;
    }
    wasPlaying = playing;

    const float mix = pMix->load() * 0.01f;
    const bool autoGain = pAuto->load() > 0.5f;
    const float xm = pXmod->load() * 0.01f;
    const float out = juce::Decibels::decibelsToGain (pOut->load());
    const float smoothMs = juce::jmax (0.2f, pSmooth->load());
    const float coef = 1.0f - std::exp (-1.0f / (float) (sr * smoothMs * 0.001));

    // auto gain: bring the average level of the tremolo'd signal back up (max +12 dB)
    for (int c = 0; c < nch; ++c)
    {
        float m = 1.0f;
        for (int k = 0; k < 2; ++k)
            m *= 1.0f - depth[k] * infl[k][c] * (1.0f - meanU[k]);
        makeup[c].setTargetValue (autoGain ? juce::jmin (4.0f, 1.0f / juce::jmax (0.05f, m)) : 1.0f);
    }

    // ---- audio
    float* ch0 = buffer.getWritePointer (0);
    float* ch1 = nch > 1 ? buffer.getWritePointer (1) : nullptr;
    float lastGain[2] { 1.0f, 1.0f };

    for (int i = 0; i < n; ++i)
    {
        float pa = (float) phase[0] + offset[0] + xm * (uPrev[1] - 0.5f);
        const float uA = tg::evalShapeBl (shape[0], pa, (float) inc[0], table[0]);
        float pb = (float) phase[1] + offset[1] + xm * (uA - 0.5f);
        const float uB = tg::evalShapeBl (shape[1], pb, (float) inc[1], table[1]);
        uPrev[0] = uA; uPrev[1] = uB;

        for (int k = 0; k < 2; ++k)
        {
            phase[k] += inc[k];
            if (phase[k] >= 1.0) phase[k] -= std::floor (phase[k]);
        }

        for (int c = 0; c < nch; ++c)
        {
            const float gA = 1.0f - depth[0] * infl[0][c] * (1.0f - uA);
            const float gB = 1.0f - depth[1] * infl[1][c] * (1.0f - uB);
            const float target = gA * gB * makeup[c].getNextValue();
            smoothGain[c] += (target - smoothGain[c]) * coef;
            lastGain[c] = smoothGain[c];

            float* d = c == 0 ? ch0 : ch1;
            const float dry = d[i];
            d[i] = (dry * (1.0f - mix) + dry * smoothGain[c] * mix) * out;
        }
    }

    for (int k = 0; k < 2; ++k) phaseDisp[k].store ((float) phase[k]);
    gainDisp[0].store (lastGain[0]);
    gainDisp[1].store (nch > 1 ? lastGain[1] : lastGain[0]);
}

namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
        { "Default", {  } },
        { "Classic Amp Trem", { { "a_sync", 0.0f }, { "a_rate", 4.0f }, { "a_depth", 70.0f }, { "a_pan", 0.0f }, { "b_depth", 0.0f } } },
        { "Stereo Auto-Pan", { { "a_sync", 1.0f }, { "a_div", 4.0f }, { "a_depth", 100.0f }, { "a_pan", -100.0f }, { "b_sync", 1.0f }, { "b_div", 4.0f }, { "b_depth", 100.0f }, { "b_pan", 100.0f }, { "b_phase", 180.0f }, { "smooth", 4.0f } } },
        { "Helicopter", { { "a_shape", 2.0f }, { "a_div", 5.0f }, { "a_depth", 100.0f }, { "a_pan", 0.0f }, { "b_depth", 0.0f }, { "smooth", 3.0f } } },
        { "Slow Swell", { { "a_shape", 3.0f }, { "a_div", 2.0f }, { "a_depth", 90.0f }, { "a_pan", 0.0f }, { "b_depth", 0.0f }, { "smooth", 8.0f } } },
        { "Dotted Pulse", { { "a_shape", 2.0f }, { "a_div", 5.0f }, { "a_feel", 2.0f }, { "a_depth", 60.0f }, { "a_pan", -60.0f }, { "b_shape", 1.0f }, { "b_div", 6.0f }, { "b_depth", 60.0f }, { "b_pan", 60.0f }, { "xmod", 20.0f } } },
        { "Beating Wobble", { { "a_sync", 0.0f }, { "a_rate", 4.5f }, { "a_depth", 60.0f }, { "a_pan", 0.0f }, { "b_sync", 0.0f }, { "b_rate", 5.5f }, { "b_depth", 60.0f }, { "b_pan", 0.0f } } }
        };
        return t;
    }
}

int TremProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String TremProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void TremProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;

    // every parameter goes back to its default first, except the ones a preset should not change
    const juce::StringArray keep { "output" };
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (! keep.contains (p->paramID))
                p->setValueNotifyingHost (p->getDefaultValue());

    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
}

juce::AudioProcessorEditor* TremProcessor::createEditor() { return new TremEditor (*this); }

void TremProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto xml = apvts.copyState().createXml();
    if (xml == nullptr) return;
    for (int k = 0; k < 2; ++k)
    {
        juce::StringArray v;
        for (int i = 0; i < tg::kTable; ++i) v.add (juce::String (freeTable[(size_t) k][(size_t) i].load(), 4));
        auto* e = xml->createNewChildElement ("FREE");
        e->setAttribute ("lfo", k);
        e->setAttribute ("v", v.joinIntoString (","));
    }
    copyXmlToBinary (*xml, dest);
}

void TremProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    for (auto* e : xml->getChildWithTagNameIterator ("FREE"))
    {
        const int k = e->getIntAttribute ("lfo", -1);
        if (k < 0 || k > 1) continue;
        juce::StringArray v;
        v.addTokens (e->getStringAttribute ("v"), ",", "");
        for (int i = 0; i < tg::kTable && i < v.size(); ++i)
            freeTable[(size_t) k][(size_t) i] = juce::jlimit (0.0f, 1.0f, v[i].getFloatValue());
    }
    while (auto* e = xml->getChildByName ("FREE")) xml->removeChildElement (e, true);
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

