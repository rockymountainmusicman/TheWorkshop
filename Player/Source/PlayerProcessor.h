#pragma once

#include "effects/nam/PluginProcessor.h"

// NAM Player: The Workshop's NAM Input as a small program of its own, with what a guitarist needs around it: which socket
// the guitar is in, a mute, and a switch to hear the guitar without the capture.
class PlayerProcessor final : public NamFxProcessor
{
public:
    enum GuitarIn { socket1, socket2, bothSockets };

    PlayerProcessor() { opensSmall = true; }
    juce::AudioProcessorEditor* createEditor() override;         // in PluginEntry.cpp
    const juce::String getName() const override { return "NAM Player"; }

    void prepareToPlay (double sampleRate, int block) override
    {
        NamFxProcessor::prepareToPlay (sampleRate, block);
        dry.setSize (2, juce::jmax (64, block));
        gate.reset (sampleRate, 0.02); wet.reset (sampleRate, 0.02);
        gate.setCurrentAndTargetValue (0.0f);                    // every start fades in
        wet.setCurrentAndTargetValue (bypassed ? 0.0f : 1.0f);
    }

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi) override
    {
        blocks.fetch_add (1, std::memory_order_relaxed);
        const juce::ScopedNoDenormals quick;
        for (int at = 0; at < b.getNumSamples(); at += dry.getNumSamples())
        {
            float* side[2] = { b.getWritePointer (0, at), b.getNumChannels() > 1 ? b.getWritePointer (1, at) : nullptr };
            juce::AudioBuffer<float> part (side, side[1] != nullptr ? 2 : 1, juce::jmin (dry.getNumSamples(), b.getNumSamples() - at));
            playPart (part, midi);
        }
    }

    bool isPlayingSmall() const { return playSmall.load(); }
    void setPlayingSmall (bool on) { playSmall = on; }

    // The captures next to the one that is loaded, in the order a person would list them.
    juce::Array<juce::File> neighbours() const
    {
        const auto f = getAssetFile();
        if (f == juce::File()) return {};
        auto all = f.getParentDirectory().findChildFiles (juce::File::findFiles, false, "*.nam");
        std::sort (all.begin(), all.end(), [] (const juce::File& a, const juce::File& c) { return a.getFileName().compareNatural (c.getFileName()) < 0; });
        return all;
    }

    void getStateInformation (juce::MemoryBlock& d) override
    {
        apvts.state.setProperty ("guitarIn", guitarIn.load(), nullptr);
        apvts.state.setProperty ("muted", muted.load(), nullptr);
        apvts.state.setProperty ("small", playSmall.load(), nullptr);
        NamFxProcessor::getStateInformation (d);
    }
    void setStateInformation (const void* d, int size) override
    {
        NamFxProcessor::setStateInformation (d, size);
        guitarIn = juce::jlimit (0, 2, (int) apvts.state.getProperty ("guitarIn", (int) socket1));
        muted = apvts.state.getProperty ("muted", true);
        playSmall = apvts.state.getProperty ("small", false);
    }

    std::atomic<int> guitarIn { socket1 };
    std::atomic<bool> muted { true };                            // the very first start is silent, in case the input is a laptop's own mic
    std::atomic<bool> away { false };                            // the chosen interface is unplugged: silent until it is back
    std::atomic<bool> bypassed { false };
    std::atomic<juce::uint32> blocks { 0 };                      // counts up while the interface runs

private:
    void playPart (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi)
    {
        const int n = b.getNumSamples(), nch = b.getNumChannels();
        if (nch > 1)
        {
            const int in = guitarIn.load();
            if (in == socket1) b.copyFrom (1, 0, b, 0, 0, n);
            if (in == socket2) b.copyFrom (0, 0, b, 1, 0, n);
        }
        for (int c = 0; c < nch; ++c) dry.copyFrom (c, 0, b, c, 0, n);

        NamFxProcessor::processBlock (b, midi);

        gate.setTargetValue (muted.load() || away.load() ? 0.0f : 1.0f);
        wet.setTargetValue (bypassed.load() ? 0.0f : 1.0f);
        for (int i = 0; i < n; ++i)
        {
            const float g = gate.getNextValue(), w = wet.getNextValue();
            for (int c = 0; c < nch; ++c)
            {
                auto& s = b.getWritePointer (c)[i];
                const float d = dry.getReadPointer (c)[i];
                s = g * (d + w * (s - d));
            }
        }
    }

    juce::AudioBuffer<float> dry { 2, 512 };
    juce::SmoothedValue<float> gate, wet;
};
