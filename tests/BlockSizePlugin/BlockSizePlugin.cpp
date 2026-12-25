// A tiny VST3 effect for BlockSizeTest: every sample it puts out is the block size it was last prepared for / 65536.
#include <juce_audio_processors/juce_audio_processors.h>

struct BlockSizePlugin final : juce::AudioProcessor
{
    BlockSizePlugin() : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                                         .withOutput ("Output", juce::AudioChannelSet::stereo(), true)) {}
    void prepareToPlay (double, int samples) override { prepared = samples; }
    void releaseResources() override {}
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, (float) prepared / 65536.0f);
    }
    bool isBusesLayoutSupported (const BusesLayout& l) const override { return l.getMainInputChannelSet() == l.getMainOutputChannelSet(); }
    const juce::String getName() const override { return "BlockSizePlugin"; }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
    int prepared = 0;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BlockSizePlugin(); }
