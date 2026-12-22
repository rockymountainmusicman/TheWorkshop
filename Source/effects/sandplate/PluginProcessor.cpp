#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
const juce::StringArray divisions { "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/2 T", "1/4 D", "1/4", "1/4 T", "1/8" };
}

juce::AudioProcessorValueTreeState::ParameterLayout SandPlateProcessor::createLayout()
{
    using namespace juce;
    using F = AudioParameterFloat;
    using Range = NormalisableRange<float>;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto add = [&l] (const char* id, const char* name, Range r, float def, std::function<String (float, int)> text)
    {
        l.add (std::make_unique<F> (ParameterID { id, 1 }, name, r, def, AudioParameterFloatAttributes()
            .withStringFromValueFunction (std::move (text)).withValueFromStringFunction ([] (const String& s) { return s.trim().getFloatValue(); })));
    };
    auto hz = [] (float v, int) { return v < 0.005f ? String ("Still") : String (v, 2) + " Hz"; };
    auto pc = [] (float v, int) { return String (roundToInt (v)) + " %"; };
    auto dB = [] (float v, int) { return String (v, 1) + " dB"; };

    for (int side = 0; side < 2; ++side)
    {
        const String id = side ? "r_" : "l_", nm = side ? "Right Horn " : "Left Horn ";
        add ((id + "speed").toRawUTF8(), (nm + "Speed").toRawUTF8(), Range (0.0f, 8.0f, 0.0f, 0.4f), side ? 0.7f : 0.45f, hz);
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { id + "sync", 1 }, nm + "Tempo Sync", StringArray { "Off", "On" }, 0));   // a choice, because it always reads back as exactly 0 or 1
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { id + "div", 1 }, nm + "Division", divisions, side ? 4 : 3));
        add ((id + "x").toRawUTF8(), (nm + "Across").toRawUTF8(), Range (0.0f, 100.0f), side ? 70.0f : 30.0f, pc);
        add ((id + "y").toRawUTF8(), (nm + "Front to Back").toRawUTF8(), Range (0.0f, 100.0f), side ? 60.0f : 36.0f, pc);
    }
    add ("travel", "Travel", Range (0.0f, 100.0f), 60.0f, pc);
    add ("depth", "Depth", Range (0.0f, 100.0f), 100.0f, pc);
    add ("ring", "Ring", Range (0.0f, 100.0f), 12.0f, pc);
    add ("height", "Horn Height", Range (0.0f, 100.0f), 15.0f, pc);
    add ("wheel", "Hidden Wheel", Range (0.0f, 50.0f), 12.0f, [] (float v, int) { return v < 0.5f ? String ("Off") : String (roundToInt (v)) + " %"; });
    add ("mix", "Mix", Range (0.0f, 100.0f), 100.0f, pc);
    add ("output", "Output", Range (-18.0f, 12.0f), 0.0f, dB);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "input", 1 }, "Input", StringArray { "Stereo", "Mono" }, 0));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    return l;
}

SandPlateProcessor::SandPlateProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SANDPLATE", createLayout())
{
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id); };
    pSpeedL = p ("l_speed"); pSyncL = p ("l_sync"); pDivL = p ("l_div"); pLx = p ("l_x"); pLy = p ("l_y");
    pSpeedR = p ("r_speed"); pSyncR = p ("r_sync"); pDivR = p ("r_div"); pRx = p ("r_x"); pRy = p ("r_y");
    pTravel = p ("travel"); pDepth = p ("depth"); pRing = p ("ring"); pHeight = p ("height"); pWheel = p ("wheel");
    pMix = p ("mix"); pOut = p ("output"); pInput = p ("input"); pBypass = p ("bypass");
}

bool SandPlateProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), out = b.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && out == mono) || (in == mono && out == stereo) || (in == stereo && out == stereo);
}

void SandPlateProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    wetL.assign (1024, 0.0f); wetR.assign (1024, 0.0f);
    const bool off = pBypass->load() > 0.5f;
    mix.reset (sampleRate, 0.02); mix.setCurrentAndTargetValue (off ? 0.0f : pMix->load() * 0.01f);
    gain.reset (sampleRate, 0.02); gain.setCurrentAndTargetValue (off ? 1.0f : juce::Decibels::decibelsToGain (pOut->load()));
}

// How long one trip of the horn lasts, in quarter notes.
double SandPlateProcessor::divisionBeats (int i, double bar) const
{
    const double beats[] = { bar * 8, bar * 4, bar * 2, bar, 2.0, 4.0 / 3.0, 1.5, 1.0, 2.0 / 3.0, 0.5 };
    return beats[juce::jlimit (0, 9, i)];
}

void SandPlateProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples(), ins = getMainBusNumInputChannels(), outs = juce::jmin (2, getMainBusNumOutputChannels(), buffer.getNumChannels());
    if (n == 0 || outs == 0) return;
    if (ins == 1 && outs == 2) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    double bpm = 120.0, ppq = 0.0, bar = 4.0; bool rolling = false;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            if (auto b = pos->getBpm()) if (*b > 0.0) bpm = *b;
            if (auto t = pos->getTimeSignature()) if (t->numerator > 0 && t->denominator > 0) bar = 4.0 * t->numerator / t->denominator;
            if (auto q = pos->getPpqPosition()) { ppq = *q; rolling = pos->getIsPlaying(); }
        }

    plate::Params p;
    auto horn = [&] (std::atomic<float>* sync, std::atomic<float>* div, std::atomic<float>* speed, double& s, bool& lock, double& phase, double offset)
    {
        if (sync->load() < 0.5f) { s = speed->load(); return; }
        const double beats = divisionBeats ((int) div->load(), bar);
        s = bpm / 60.0 / beats; lock = rolling; phase = ppq / beats + offset;
    };
    horn (pSyncL, pDivL, pSpeedL, p.speedL, p.lockL, p.phaseL, 0.0);
    horn (pSyncR, pDivR, pSpeedR, p.speedR, p.lockR, p.phaseR, 0.5);
    p.travel = pTravel->load() * 0.005; p.depth = pDepth->load() * 0.01; p.ring = pRing->load() * 0.01; p.height = pHeight->load() * 0.01;
    p.wheel = pWheel->load() * 0.01; if (p.wheel < 0.005) p.wheel = 0.0;
    p.lx = pLx->load() * 0.01; p.ly = pLy->load() * 0.01; p.rx = pRx->load() * 0.01; p.ry = pRy->load() * 0.01;

    const bool off = pBypass->load() > 0.5f, sum = pInput->load() > 0.5f;
    mix.setTargetValue (off ? 0.0f : pMix->load() * 0.01f);
    gain.setTargetValue (off ? 1.0f : juce::Decibels::decibelsToGain (pOut->load()));

    float* a = buffer.getWritePointer (0); float* b = outs > 1 ? buffer.getWritePointer (1) : a;
    const double perSample = 1.0 / getSampleRate(), l0 = p.phaseL, r0 = p.phaseR;
    for (int at = 0; at < n; at += (int) wetL.size())
    {
        const int len = juce::jmin ((int) wetL.size(), n - at);
        for (int i = 0; i < len; ++i)
        {
            const float x = a[at + i], y = b[at + i];
            wetL[(size_t) i] = sum ? 0.5f * (x + y) : x; wetR[(size_t) i] = sum ? 0.5f * (x + y) : y;
        }
        p.phaseL = l0 + at * perSample * p.speedL; p.phaseR = r0 + at * perSample * p.speedR;
        engine.process (wetL.data(), wetR.data(), len, p);
        for (int i = 0; i < len; ++i)
        {
            const float m = mix.getNextValue(), g = gain.getNextValue();
            float dry = 1.0f, wet = 0.0f;
            if (m >= 1.0f) { dry = 0.0f; wet = 1.0f; }
            else if (m > 0.0f) { dry = std::cos (m * juce::MathConstants<float>::halfPi); wet = std::sin (m * juce::MathConstants<float>::halfPi); }
            const float wl = wetL[(size_t) i], wr = wetR[(size_t) i];
            if (outs > 1) { a[at + i] = (a[at + i] * dry + wl * wet) * g; b[at + i] = (b[at + i] * dry + wr * wet) * g; }
            else a[at + i] = (a[at + i] * dry + 0.5f * (wl + wr) * wet) * g;
        }
    }
    const auto h = engine.horns();
    for (size_t i = 0; i < 4; ++i) picture.horn[i].store ((float) h[i], std::memory_order_relaxed);
    for (size_t i = 0; i < picture.level.size(); ++i) picture.level[i].store (engine.levels()[i], std::memory_order_relaxed);
}

//==============================================================================
namespace
{
struct Factory { const char* name; std::vector<std::pair<const char*, float>> v; };
const std::vector<Factory>& factory()
{
    static const std::vector<Factory> f {
        { "Drifting", {} },
        { "Amp Shimmer", { { "l_speed", 4.2f }, { "r_speed", 4.2f }, { "travel", 44 }, { "depth", 75 }, { "ring", 0 }, { "height", 10 } } },
        { "Two Against Three", { { "l_speed", 2 }, { "r_speed", 3 }, { "travel", 80 }, { "ring", 10 }, { "height", 0 } } },
        { "Singing Metal", { { "l_speed", 0.2f }, { "r_speed", 0.3f }, { "travel", 70 }, { "ring", 75 }, { "height", 40 } } },
        { "Slow Tide", { { "l_sync", 1 }, { "l_div", 1 }, { "r_sync", 1 }, { "r_div", 2 }, { "travel", 90 }, { "depth", 90 }, { "ring", 8 }, { "height", 30 } } },
        { "Bar Lines", { { "l_sync", 1 }, { "l_div", 3 }, { "r_sync", 1 }, { "r_div", 4 }, { "travel", 70 }, { "ring", 5 }, { "height", 5 } } },
        { "Dotted Pulse", { { "l_sync", 1 }, { "l_div", 6 }, { "r_sync", 1 }, { "r_div", 7 }, { "travel", 55 }, { "depth", 85 }, { "ring", 0 }, { "height", 0 } } },
        { "Fast Flutter", { { "l_speed", 6.3f }, { "r_speed", 7.1f }, { "travel", 30 }, { "depth", 60 }, { "ring", 0 }, { "height", 20 } } },
        { "Horns Overhead", { { "l_speed", 0.35f }, { "r_speed", 0.5f }, { "travel", 85 }, { "ring", 25 }, { "height", 100 } } },
        { "Bronze Drone", { { "l_speed", 0.08f }, { "r_speed", 0.11f }, { "travel", 100 }, { "ring", 100 }, { "height", 55 }, { "mix", 60 } } },
        { "Just a Breeze", { { "l_speed", 0.25f }, { "r_speed", 0.4f }, { "travel", 45 }, { "depth", 35 }, { "ring", 0 }, { "height", 0 }, { "wheel", 18 } } },
    };
    return f;
}
}

juce::StringArray SandPlateProcessor::factoryNames()
{
    juce::StringArray n; for (auto& f : factory()) n.add (f.name); return n;
}

void SandPlateProcessor::applyFactory (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) factory().size())) return;
    const juce::StringArray keep { "output", "input", "bypass" };
    for (auto* q : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (q))
            if (! keep.contains (r->paramID))
            {
                float v = r->getDefaultValue();
                for (auto& kv : factory()[(size_t) index].v) if (r->paramID == kv.first) v = r->convertTo0to1 (kv.second);
                r->beginChangeGesture(); r->setValueNotifyingHost (v); r->endChangeGesture();
            }
}

void SandPlateProcessor::getStateInformation (juce::MemoryBlock& d)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, d);
}

void SandPlateProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* SandPlateProcessor::createEditor() { return new SandPlateEditor (*this); }
