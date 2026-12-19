// TheWorkshopScanner: tiny helper program. Usage: TheWorkshopScanner <plugin.vst3> <output.xml>
// It loads ONE plugin file and writes its description. If the plugin crashes or hangs, only this helper dies:
// The Workshop kills it after 60 seconds and drops that plugin from the list.
#include <juce_audio_processors/juce_audio_processors.h>

class ScannerApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "TheWorkshopScanner"; }
    const juce::String getApplicationVersion() override { return "1.0"; }
    bool moreThanOneInstanceAllowed() override          { return true; }

    void initialise (const juce::String&) override
    {
        const auto args = getCommandLineParameterArray();
        if (args.size() < 2) { setApplicationReturnValue (2); quit(); return; }

        const juce::String pluginPath = args[0].unquoted();
        const juce::File outFile (args[1].unquoted());

        juce::VST3PluginFormat fmt;
        juce::OwnedArray<juce::PluginDescription> found;
        fmt.findAllTypesForFile (found, pluginPath);

        juce::XmlElement root ("Found");
        for (auto* d : found)
            if (auto x = d->createXml()) root.addChildElement (x.release());

        const bool ok = root.writeTo (outFile);
        setApplicationReturnValue (ok ? 0 : 3);
        quit();
    }
    void shutdown() override {}
};

START_JUCE_APPLICATION (ScannerApp)
