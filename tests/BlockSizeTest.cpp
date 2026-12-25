// The host changes its buffer size while a VST3 is loaded in The Workshop: the plugin must be prepared again for the
// new size. If it isn't, it is handed blocks bigger than the buffers it made, writes past their end, and the host crashes.
//
//   WorkshopBlockSizeTest                 with the small test plugin (its output says which size it was prepared for)
//   WorkshopBlockSizeTest file.vst3       any other plugin, to run under a memory checker
#include <TheWorkshop.h>
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const bool own = argc < 2;
    const juce::String path (own ? WORKSHOP_TEST_PLUGIN : argv[1]);
    int fails = 0;

    juce::OwnedArray<juce::PluginDescription> found;
    juce::VST3PluginFormat().findAllTypesForFile (found, path);
    if (found.isEmpty()) { std::printf ("FAIL: no plugin in %s\n", path.toRawUTF8()); return 1; }

    WorkshopProcessor w;
    w.setPlayConfigDetails (2, 2, 44100.0, 128);
    w.prepareToPlay (44100.0, 128);
    bool finished = false;
    w.addVst3 (0, *found[0], [&] (juce::String err)
    {
        finished = true;
        if (err.isNotEmpty()) { std::printf ("FAIL: %s\n", err.toRawUTF8()); ++fails; }
    });
    for (int i = 0; i < 500 && ! finished; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    if (! finished) { std::printf ("FAIL: the plugin did not load\n"); return 1; }

    double rate = 44100.0;
    for (int size : { 128, 1024, 64, 2048, 256, 512 })
    {
        if (size == 512) rate = 48000.0;                       // and the sample rate with it
        w.setPlayConfigDetails (2, 2, rate, size);
        w.prepareToPlay (rate, size);
        juce::AudioBuffer<float> b (2, size);
        juce::MidiBuffer midi;
        for (int k = 0; k < 60; ++k)
        {
            for (int i = 0; i < size; ++i) { b.setSample (0, i, 0.25f); b.setSample (1, i, 0.25f); }
            w.processBlock (b, midi);
        }
        const int prepared = juce::roundToInt (b.getSample (0, size - 1) * 65536.0f);
        std::printf ("buffer %d at %.0f Hz: %s\n", size, rate, own ? ("prepared for " + juce::String (prepared)).toRawUTF8() : "played");
        if (own && prepared != size) { std::printf ("FAIL: the plugin was left prepared for %d samples\n", prepared); ++fails; }
    }
    if (fails == 0) std::printf ("BlockSizeTest passed\n");
    return fails == 0 ? 0 : 1;
}
