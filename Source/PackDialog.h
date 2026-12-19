#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "pack/PackFormat.h"

// "Export pack" dialog: tick the rigs to include, give the pack a name, an author and notes, then choose where to save it.
// The Workshop writes "<name>.zip" and, on Windows, "<name> Setup.exe" (a self-extracting installer) next to it.
class WsPackExportDialog : public juce::Component, private juce::ListBoxModel
{
public:
    // onExport (info, rigs, zipFile) does the work and returns a message to show (empty when there is nothing to add)
    using ExportFn = std::function<juce::String (const wspack::Info&, const juce::Array<juce::File>&, const juce::File&)>;

    WsPackExportDialog (juce::Array<juce::File> rigFiles, juce::File rigRootFolder, ExportFn fn)
        : rigs (std::move (rigFiles)), rigRoot (std::move (rigRootFolder)), onExport (std::move (fn))
    {
        ticked.insertMultiple (0, false, rigs.size());

        auto setupLabel = [this] (juce::Label& l, const juce::String& t)
        {
            l.setText (t, juce::dontSendNotification);
            l.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            l.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
            addAndMakeVisible (l);
        };
        setupLabel (nameL, "PACK NAME");
        setupLabel (authorL, "AUTHOR");
        setupLabel (notesL, "NOTES (shown by the installer)");
        setupLabel (rigsL, "RIGS TO INCLUDE");

        for (auto* t : { &name, &author, &notes })
        {
            t->setFont (juce::FontOptions (15.0f));
            t->setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff14161b));
            addAndMakeVisible (*t);
        }
        name.setTextToShowWhenEmpty ("e.g. Blues Room Rigs", juce::Colours::grey);
        author.setTextToShowWhenEmpty ("Your name", juce::Colours::grey);
        author.setText (lastAuthorFile().loadFileAsString().trim(), false);
        notes.setMultiLine (true, true);
        notes.setReturnKeyStartsNewLine (true);
        notes.setTextToShowWhenEmpty ("What the rigs are for, which guitar and pickups, which VST3 plugins they need...", juce::Colours::grey);

        list.setModel (this);
        list.setRowHeight (26);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff14161b));
        addAndMakeVisible (list);

        allBtn.onClick  = [this] { for (int i = 0; i < ticked.size(); ++i) ticked.set (i, true);  refresh(); };
        noneBtn.onClick = [this] { for (int i = 0; i < ticked.size(); ++i) ticked.set (i, false); refresh(); };
        exportBtn.onClick = [this] { chooseAndExport(); };
        cancelBtn.onClick = [this] { close(); };
        for (auto* b : { &allBtn, &noneBtn, &exportBtn, &cancelBtn }) addAndMakeVisible (*b);
        exportBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xfff0a030).withAlpha (0.6f));

        info.setColour (juce::Label::textColourId, juce::Colour (0xffe8b84a));
        info.setFont (juce::FontOptions (13.0f));
        addAndMakeVisible (info);

        setSize (620, 680);
        refresh();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        nameL.setBounds (r.removeFromTop (18));   name.setBounds (r.removeFromTop (28));   r.removeFromTop (8);
        authorL.setBounds (r.removeFromTop (18)); author.setBounds (r.removeFromTop (28)); r.removeFromTop (8);
        notesL.setBounds (r.removeFromTop (18));  notes.setBounds (r.removeFromTop (110)); r.removeFromTop (10);

        auto bottom = r.removeFromBottom (32);
        cancelBtn.setBounds (bottom.removeFromRight (100));
        bottom.removeFromRight (8);
        exportBtn.setBounds (bottom.removeFromRight (150));
        r.removeFromBottom (6);
        info.setBounds (r.removeFromBottom (36));
        r.removeFromBottom (6);

        auto head = r.removeFromTop (26);
        noneBtn.setBounds (head.removeFromRight (70));
        head.removeFromRight (6);
        allBtn.setBounds (head.removeFromRight (70));
        rigsL.setBounds (head);
        r.removeFromTop (4);
        list.setBounds (r);
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1c1f26)); }

private:
    int getNumRows() override { return rigs.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (! juce::isPositiveAndBelow (row, rigs.size())) return;
        const bool on = ticked[row];
        auto box = juce::Rectangle<float> (8.0f, (float) h * 0.5f - 8.0f, 16.0f, 16.0f);
        g.setColour (on ? juce::Colour (0xfff0a030) : juce::Colour (0xff3a3d42));
        g.fillRoundedRectangle (box, 3.0f);
        if (on)
        {
            juce::Path tick;
            tick.startNewSubPath (box.getX() + 3.5f, box.getCentreY());
            tick.lineTo (box.getX() + 7.0f, box.getBottom() - 4.0f);
            tick.lineTo (box.getRight() - 3.0f, box.getY() + 4.0f);
            g.setColour (juce::Colours::black);
            g.strokePath (tick, juce::PathStrokeType (2.0f));
        }
        g.setColour (on ? juce::Colours::white : juce::Colours::lightgrey);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (displayName (rigs[row]), 34, 0, w - 40, h, juce::Justification::centredLeft);
    }

    void listBoxItemClicked (int row, const juce::MouseEvent&) override
    {
        if (! juce::isPositiveAndBelow (row, rigs.size())) return;
        ticked.set (row, ! ticked[row]);
        refresh();
    }

    juce::String displayName (const juce::File& f) const
    {
        const auto rel = f.isAChildOf (rigRoot) ? f.getRelativePathFrom (rigRoot) : f.getFileName();
        return rel.upToLastOccurrenceOf (".", false, false).replaceCharacter ('\\', '/').replace ("/", "  /  ");
    }

    juce::Array<juce::File> chosen() const
    {
        juce::Array<juce::File> out;
        for (int i = 0; i < rigs.size(); ++i)
            if (ticked[i]) out.add (rigs[i]);
        return out;
    }

    void refresh()
    {
        list.updateContent();
        list.repaint();
        const int n = chosen().size();
        exportBtn.setEnabled (n > 0);
        if (rigs.isEmpty()) info.setText ("No rigs saved yet. Save a rig first (Save rig), then export it here.", juce::dontSendNotification);
        else info.setText (juce::String (n) + (n == 1 ? " rig" : " rigs") + " chosen. Their IRs and NAM models are added automatically; "
                           "VST3 plugins are never included.", juce::dontSendNotification);
    }

    static juce::File lastAuthorFile() { return wspack::dataFolder().getChildFile ("pack-author.txt"); }

    void chooseAndExport()
    {
        const auto picked = chosen();
        if (picked.isEmpty()) return;
        const auto packName = name.getText().trim();
        if (packName.isEmpty()) { info.setText ("Give the pack a name first.", juce::dontSendNotification); name.grabKeyboardFocus(); return; }

        const auto exports = wspack::rigFolder().getChildFile ("Exports");
        exports.createDirectory();
        chooser = std::make_unique<juce::FileChooser> ("Save the pack", exports.getChildFile (wspack::folderNameFor (packName) + ".zip"), "*.zip");
        juce::Component::SafePointer<WsPackExportDialog> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe, picked, packName] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr) return;
                                  auto f = fc.getResult();
                                  if (f == juce::File()) return;
                                  f = f.withFileExtension ("zip");

                                  wspack::Info inf;
                                  inf.name = packName;
                                  inf.author = safe->author.getText().trim();
                                  inf.notes = safe->notes.getText();
                                  lastAuthorFile().getParentDirectory().createDirectory();
                                  lastAuthorFile().replaceWithText (inf.author);

                                  safe->info.setText ("Exporting...", juce::dontSendNotification);
                                  const auto message = safe->onExport ? safe->onExport (inf, picked, f) : juce::String();
                                  if (safe == nullptr) return;
                                  safe->info.setText (message, juce::dontSendNotification);
                              });
    }

    void close()
    {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->exitModalState (0);
    }

    juce::Array<juce::File> rigs;
    juce::File rigRoot;
    ExportFn onExport;
    juce::Array<bool> ticked;

    juce::Label nameL, authorL, notesL, rigsL, info;
    juce::TextEditor name, author, notes;
    juce::ListBox list;
    juce::TextButton allBtn { "All" }, noneBtn { "None" }, exportBtn { "Export pack..." }, cancelBtn { "Close" };
    std::unique_ptr<juce::FileChooser> chooser;
};
