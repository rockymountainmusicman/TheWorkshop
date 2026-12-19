// TheWorkshopPackInstaller: the self-extracting installer for Workshop packs.
// The Workshop makes "<pack> Setup.exe" by copying this program and adding a pack (zip) to its end. When it runs it shows the
// pack's name, author, notes and rigs, and on Install puts the rigs in Documents / The Workshop / <pack name> and the IRs and
// NAM models in AppData / Roaming / The Workshop. It never installs or touches plugin files (VST3s).
#include <juce_gui_basics/juce_gui_basics.h>
#include "pack/PackFormat.h"

namespace
{
    const juce::Colour accent { 0xfff0a030 };
    const juce::Colour background { 0xff1c1f26 };
}

class InstallerComponent : public juce::Component
{
public:
    InstallerComponent()
    {
        const auto self = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        zip = wspack::openPack (self);
        hasPack = zip != nullptr && wspack::readInfo (*zip, info);

        title.setFont (juce::FontOptions (26.0f, juce::Font::bold));
        title.setColour (juce::Label::textColourId, accent);
        by.setFont (juce::FontOptions (15.0f));
        by.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
        for (auto* l : { &title, &by }) addAndMakeVisible (*l);

        text.setMultiLine (true, true);
        text.setReadOnly (true);
        text.setScrollbarsShown (true);
        text.setFont (juce::FontOptions (15.0f));
        text.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff14161b));
        text.setColour (juce::TextEditor::textColourId, juce::Colours::white);
        text.setColour (juce::TextEditor::outlineColourId, accent.withAlpha (0.3f));
        addAndMakeVisible (text);

        installBtn.setColour (juce::TextButton::buttonColourId, accent.withAlpha (0.6f));
        installBtn.onClick = [this] { runInstall(); };
        closeBtn.onClick = [] { juce::JUCEApplication::getInstance()->systemRequestedQuit(); };
        addAndMakeVisible (installBtn);
        addAndMakeVisible (closeBtn);

        if (hasPack)
        {
            title.setText (info.name.isNotEmpty() ? info.name : juce::String ("Workshop pack"), juce::dontSendNotification);
            by.setText (info.author.isNotEmpty() ? "by " + info.author : juce::String ("A pack for The Workshop"), juce::dontSendNotification);

            juce::String t;
            if (info.notes.trim().isNotEmpty()) t << info.notes.trim() << "\n\n";
            t << "Rigs (" << info.rigs.size() << "):\n";
            for (auto& r : info.rigs) t << "   " << r.upToLastOccurrenceOf (".wrig", false, true) << "\n";
            if (info.irs.size() + info.nams.size() > 0)
                t << "\nIncludes " << info.irs.size() << " IR and " << info.nams.size() << " NAM model files.\n";
            t << "\nInstall puts the rigs in:\n   " << wspack::rigFolder().getChildFile (wspack::folderNameFor (info.name)).getFullPathName()
              << "\nand the IRs and models in the library:\n   " << wspack::dataFolder().getFullPathName()
              << "\n\nPlugins (VST3) are not part of packs. If a rig uses one, install that plugin yourself.";
            text.setText (t, false);
        }
        else
        {
            title.setText ("Workshop pack installer", juce::dontSendNotification);
            by.setText ({}, juce::dontSendNotification);
            text.setText ("No pack is attached to this program.\n\nThe Workshop uses it to make pack installers: in The Workshop, "
                          "click Packs, then Export pack.", false);
            installBtn.setEnabled (false);
        }
        setSize (600, 560);
    }

    void paint (juce::Graphics& g) override { g.fillAll (background); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (18);
        title.setBounds (r.removeFromTop (36));
        by.setBounds (r.removeFromTop (24));
        r.removeFromTop (10);
        auto buttons = r.removeFromBottom (36);
        closeBtn.setBounds (buttons.removeFromRight (110));
        buttons.removeFromRight (10);
        installBtn.setBounds (buttons.removeFromRight (140));
        r.removeFromBottom (12);
        text.setBounds (r);
    }

private:
    void runInstall()
    {
        if (zip == nullptr) return;
        installBtn.setEnabled (false);
        const auto result = wspack::install (*zip, info);
        text.setText (result.summary() + "\n\nOpen The Workshop and click Rigs to load them.", false);
        closeBtn.setButtonText ("Done");
        if (result.rigDir.isDirectory()) result.rigDir.revealToUser();
    }

    std::unique_ptr<juce::ZipFile> zip;
    wspack::Info info;
    bool hasPack = false;

    juce::Label title, by;
    juce::TextEditor text;
    juce::TextButton installBtn { "Install" }, closeBtn { "Close" };
};

class PackInstallerApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "The Workshop pack installer"; }
    const juce::String getApplicationVersion() override { return "1.0"; }
    bool moreThanOneInstanceAllowed() override          { return true; }

    void initialise (const juce::String&) override { window = std::make_unique<Window>(); }
    void shutdown() override { window = nullptr; }

private:
    struct Window : public juce::DocumentWindow
    {
        Window() : juce::DocumentWindow ("The Workshop - pack installer", background, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new InstallerComponent(), true);
            setResizable (true, false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (PackInstallerApp)
