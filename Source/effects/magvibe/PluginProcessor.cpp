#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // component values from the schematic
    constexpr double kC2 = 0.10e-6, kC3 = 0.22e-6, kR6 = 1.5e6;
    constexpr double kRsource = 7.5e3;           // Q1 collector resistor R4 = source impedance seen by C2
    constexpr double kLedSupply = 6.8;           // 9 V minus LED forward drop and Q2 saturation (approx.)
    constexpr double kR11 = 1.8e3, kDepthPot = 25e3;
    constexpr double kGdark = 1.0 / 2.0e6;       // LDR in the dark ~2 Mohm
    constexpr double kLdrGain = 0.224e-3;        // siemens per mA^0.8: ~1.5 kohm at full LED current
    constexpr double kVolts = 1.0;               // plugin full scale = 1 V peak at the input
}

juce::AudioProcessorValueTreeState::ParameterLayout MagVibeProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "speed", 1 }, "Speed",
        NormalisableRange<float> (0.5f, 14.0f, 0.01f, 0.5f), 5.0f, AudioParameterFloatAttributes().withLabel ("Hz")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "depth", 1 }, "Depth",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 70.0f, AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "lag", 1 }, "LDR Lag",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f, AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "squash", 1 }, "Osc Shape",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f, AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "drive", 1 }, "Drive",
        NormalisableRange<float> (-12.0f, 24.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Dry/Wet",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, AudioParameterFloatAttributes().withLabel ("%")));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "level", 1 }, "Level",
        NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 6.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    return { p.begin(), p.end() };
}

MagVibeProcessor::MagVibeProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    pSpeed  = apvts.getRawParameterValue ("speed");
    pDepth  = apvts.getRawParameterValue ("depth");
    pLag    = apvts.getRawParameterValue ("lag");
    pSquash = apvts.getRawParameterValue ("squash");
    pDrive  = apvts.getRawParameterValue ("drive");
    pMix    = apvts.getRawParameterValue ("mix");
    pLevel  = apvts.getRawParameterValue ("level");
}

bool MagVibeProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo()))
        || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());   // mono in, stereo out
}

void MagVibeProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    lfoPhase = 0.0; light = 0.0f;
    for (int c = 0; c < kMaxCh; ++c) { vC2[c] = i2p[c] = vC3[c] = i3p[c] = 0.0; q1[c].reset(); }
    mixSm.reset (sr, 0.03);   mixSm.setCurrentAndTargetValue (*pMix * 0.01f);
    levelSm.reset (sr, 0.03); levelSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain ((float) *pLevel));
    driveSm.reset (sr, 0.03); driveSm.setCurrentAndTargetValue (juce::Decibels::decibelsToGain ((float) *pDrive));
}

void MagVibeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nch = juce::jmin (buffer.getNumChannels(), kMaxCh);
    if (getTotalNumInputChannels() == 1 && nch == 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, n);   // mono in, stereo out: same signal on both sides
    else
        for (int i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i) buffer.clear (i, 0, n);
    if (nch == 0 || n == 0) return;

    mixSm.setTargetValue (pMix->load() * 0.01f);
    levelSm.setTargetValue (juce::Decibels::decibelsToGain (pLevel->load()));
    driveSm.setTargetValue (juce::Decibels::decibelsToGain (pDrive->load()));

    const double T = 1.0 / sr;
    const double inc = (double) pSpeed->load() * T;
    const float lag = pLag->load() * 0.01f;
    const float atk = 1.0f - std::exp (-1.0f / (float) (sr * (0.005 + 0.015 * lag)));    // LDR lights up quickly...
    const float rel = 1.0f - std::exp (-1.0f / (float) (sr * (0.020 + 0.120 * lag)));    // ...and relaxes slowly

    // Depth pot is a rheostat in series with the LED: more depth = less resistance = more LED current
    const double depth = pDepth->load() * 0.01;
    const double iMaxmA = 1000.0 * kLedSupply / (kR11 + kDepthPot * (1.0 - depth));
    const double k = 1.0 + 3.0 * (double) pSquash->load() * 0.01;       // oscillator overdrive: 1 = sine, 4 = nearly square

    // fixed circuit constants
    const double b2 = T / (2.0 * kC2), b3 = T / (2.0 * kC3);
    const double Gs = 1.0 / (kRsource + b2), G3 = 1.0 / b3, G6 = 1.0 / kR6;
    const double Kc = G3 * G6 / (G6 + G3);

    float* data[kMaxCh] = { buffer.getWritePointer (0), nch > 1 ? buffer.getWritePointer (1) : nullptr };

    for (int i = 0; i < n; ++i)
    {
        // Q2 phase-shift oscillator -> LED current -> LDR illumination
        const double s = std::sin (juce::MathConstants<double>::twoPi * lfoPhase);
        lfoPhase += inc;
        if (lfoPhase >= 1.0) lfoPhase -= 1.0;
        const double u = juce::jlimit (0.0, 1.0, 0.5 + 0.5 * k * s);
        const float target = (float) (iMaxmA * u);
        light += (target - light) * (target > light ? atk : rel);
        const double GL = kGdark + kLdrGain * std::pow (juce::jmax (1.0e-6, (double) light), 0.8);

        const double denom = Gs + GL + Kc;
        const float mix = mixSm.getNextValue(), level = levelSm.getNextValue(), drive = driveSm.getNextValue();

        for (int c = 0; c < nch; ++c)
        {
            const float dry = data[c][i];

            // Q1: inverting stage, gain ~1, asymmetric clipping (about +2.7 V up, -6 V down at the collector)
            double col = -(double) dry * drive * kVolts;
            col = q1[c].process (col);       // col > 0 ? 2.7 tanh (col / 2.7) : 6 tanh (col / 6), alias-suppressed

            // C2 / LDR / C3 / R6 network, solved with the trapezoidal rule
            const double a  = vC2[c] + b2 * i2p[c];
            const double a3 = vC3[c] + b3 * i3p[c];
            const double Vx = (Gs * (col - a) + Kc * a3) / denom;
            const double Vo = G3 * (Vx - a3) / (G6 + G3);
            const double i2 = Gs * (col - a - Vx);
            const double i3 = G3 * (Vx - Vo - a3);
            vC2[c] = a + b2 * i2;  i2p[c] = i2;
            vC3[c] = a3 + b3 * i3; i3p[c] = i3;

            const float wet = (float) (-Vo / kVolts) / drive;        // undo the stage inversion; drive only affects the clipping
            data[c][i] = (dry * (1.0f - mix) + wet * mix) * level;
        }
    }
    ledDisplay.store ((float) juce::jlimit (0.0, 1.0, (double) light / 3.9));
}

namespace
{
    struct Preset { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    const std::vector<Preset>& presetTable()
    {
        static const std::vector<Preset> t {
        { "Default", {  } },
        { "Slow Vibrato", { { "speed", 3.0f }, { "depth", 60.0f }, { "lag", 70.0f }, { "squash", 10.0f }, { "drive", 0.0f } } },
        { "Smooth Tremolo", { { "speed", 5.5f }, { "depth", 80.0f }, { "lag", 60.0f }, { "squash", 20.0f } } },
        { "Fast Chop", { { "speed", 10.0f }, { "depth", 90.0f }, { "lag", 15.0f }, { "squash", 80.0f } } },
        { "Squarewave Stutter", { { "speed", 7.0f }, { "depth", 100.0f }, { "lag", 5.0f }, { "squash", 100.0f }, { "drive", 6.0f } } },
        { "Dirty Throb", { { "speed", 4.0f }, { "depth", 85.0f }, { "lag", 40.0f }, { "squash", 40.0f }, { "drive", 12.0f } } },
        { "Subtle Shimmer", { { "speed", 6.0f }, { "depth", 30.0f }, { "lag", 80.0f }, { "squash", 0.0f }, { "mix", 70.0f } } }
        };
        return t;
    }
}

int MagVibeProcessor::getNumPresets() const { return (int) presetTable().size(); }

juce::String MagVibeProcessor::getPresetName (int index) const
{
    const auto& t = presetTable();
    return juce::isPositiveAndBelow (index, (int) t.size()) ? t[(size_t) index].name : juce::String();
}

void MagVibeProcessor::applyPreset (int index)
{
    const auto& t = presetTable();
    if (! juce::isPositiveAndBelow (index, (int) t.size())) return;

    // every parameter goes back to its default first, except the ones a preset should not change
    const juce::StringArray keep { "level" };
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (! keep.contains (p->paramID))
                p->setValueNotifyingHost (p->getDefaultValue());

    for (const auto& kv : t[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
}

juce::AudioProcessorEditor* MagVibeProcessor::createEditor() { return new MagVibeEditor (*this); }

void MagVibeProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}
void MagVibeProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

