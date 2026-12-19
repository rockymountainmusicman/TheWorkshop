#pragma once

// Workshop packs: rigs bundled with their IRs and NAM models, to give to other people. Plugin files (VST3s in Common Files)
// are never included. Used by The Workshop (export and import) and by TheWorkshopPackInstaller (needs juce_core only).
//
// A pack is a zip file:
//     pack.xml          name, author, notes and the list of rigs
//     Rigs/<rig>.wrig   the rig files as they were saved (they also carry their IRs and models inside)
//     IRs/<file>        the impulse responses the rigs use
//     NAMs/<file>       the NAM models the rigs use
//
// The self-extracting installer is a copy of TheWorkshopPackInstaller.exe with the zip added to its end, followed by the
// zip's start position (8 bytes, little-endian) and the 8 characters "WSPACK01".
//
// Installing puts the rigs in Documents / The Workshop / <pack name>, and the IRs and models in
// AppData / Roaming / The Workshop / IRs and NAMs. A different file with the same name is never overwritten: the pack's
// file is stored beside it as "name (2)", and the rig picks the right one when it loads.
#include <juce_core/juce_core.h>
#include <cstring>

namespace wspack
{
    constexpr const char* kManifest = "pack.xml";
    constexpr const char* kMagic = "WSPACK01";          // exactly 8 characters
    constexpr int kTrailerSize = 16;

    // the same folders The Workshop uses
    inline juce::File rigFolder()  { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("The Workshop"); }
    inline juce::File dataFolder() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("The Workshop"); }
    inline juce::File assetFolder (const juce::String& kind) { return dataFolder().getChildFile (kind == "nam" ? "NAMs" : "IRs"); }

    struct Info
    {
        juce::String name, author, notes, created;
        juce::StringArray rigs;          // as stored, e.g. "Clean Room.wrig"
        juce::StringArray irs, nams;     // file names
    };

    inline juce::String folderNameFor (const juce::String& packName)
    {
        auto n = juce::File::createLegalFileName (packName.trim()).trim();
        return n.isEmpty() ? juce::String ("Workshop Pack") : n;
    }

    // One file or folder name that can be written on Windows, macOS and Linux without leaving its folder.
    inline bool isSafePart (const juce::String& part)
    {
        if (part.isEmpty() || part == "." || part == ".." || part.length() > 200) return false;
        if (part.endsWithChar ('.') || part.endsWithChar (' ') || part.startsWithChar (' ')) return false;
        const juce::String forbidden ("<>:\"/\\|?*");
        for (auto p = part.getCharPointer(); ! p.isEmpty(); ++p)
            if (*p < 32 || forbidden.containsChar (*p)) return false;
        return true;
    }

    inline juce::String safeFileName (const juce::String& name)
    {
        if (isSafePart (name)) return name;
        auto n = juce::File::createLegalFileName (name).trim();
        return isSafePart (n) ? n : juce::String ("file");
    }

    // A path stored in the zip that is safe to unpack: relative, forward slashes, no ".." and no drive letters.
    inline bool isSafeEntryName (const juce::String& p)
    {
        if (p.isEmpty() || p.startsWithChar ('/') || p.containsChar ('\\')) return false;
        for (auto& part : juce::StringArray::fromTokens (p, "/", ""))
            if (! isSafePart (part)) return false;
        return true;
    }

    inline juce::File childFromEntryPath (juce::File dir, const juce::String& relative)
    {
        for (auto& part : juce::StringArray::fromTokens (relative, "/", ""))
            dir = dir.getChildFile (part);
        return dir;
    }

    inline bool fileHoldsData (const juce::File& f, const juce::MemoryBlock& data)
    {
        if (! f.existsAsFile() || f.getSize() != (juce::int64) data.getSize()) return false;
        juce::MemoryBlock existing;
        return f.loadFileAsData (existing) && existing == data;
    }

    // Stores 'data' in 'folder' as 'fileName', unless that name is taken by a different file: then as "name (2)", "name (3)"...
    // A file that already holds the same data is reused. Returns the file, or an empty File if it could not be written.
    inline juce::File placeAsset (const juce::File& folder, const juce::String& fileName, const juce::MemoryBlock& data, bool& wrote)
    {
        wrote = false;
        folder.createDirectory();
        const auto base = folder.getChildFile (safeFileName (fileName));
        for (int n = 1; n < 1000; ++n)
        {
            const auto f = n == 1 ? base
                                  : folder.getChildFile (base.getFileNameWithoutExtension() + " (" + juce::String (n) + ")" + base.getFileExtension());
            if (fileHoldsData (f, data)) return f;
            if (! f.exists())
            {
                if (! f.replaceWithData (data.getData(), data.getSize())) return {};
                wrote = true;
                return f;
            }
        }
        return {};
    }

    //==============================================================================
    // Writing a pack

    // Builds the pack zip from the chosen rig files. Their IRs and models come from the copies inside each rig, or from the
    // library folders for any file too big to have been put inside the rig.
    inline bool writeZip (const juce::Array<juce::File>& rigFiles, const juce::File& rigRoot, Info info,
                          const juce::File& zipOut, juce::String& error)
    {
        if (rigFiles.isEmpty()) { error = "No rigs were chosen"; return false; }

        juce::ZipFile::Builder zip;
        juce::StringArray stored;
        info.rigs.clear(); info.irs.clear(); info.nams.clear();

        auto addAsset = [&] (const juce::String& kind, const juce::String& rawName, const juce::MemoryBlock& data)
        {
            const auto name = safeFileName (rawName);
            const auto path = juce::String (kind == "nam" ? "NAMs/" : "IRs/") + name;
            if (name.isEmpty() || data.getSize() == 0 || stored.contains (path, true)) return;
            stored.add (path);
            (kind == "nam" ? info.nams : info.irs).add (name);
            zip.addEntry (new juce::MemoryInputStream (data, true), 9, path, juce::Time::getCurrentTime());
        };

        for (auto& rig : rigFiles)
        {
            auto xml = juce::XmlDocument::parse (rig);
            if (xml == nullptr || ! xml->hasTagName ("WorkshopState")) { error = rig.getFileName() + " is not a Workshop rig"; return false; }

            auto rel = rig.isAChildOf (rigRoot) ? rig.getRelativePathFrom (rigRoot) : rig.getFileName();
            rel = rel.replaceCharacter ('\\', '/');
            if (! isSafeEntryName (rel)) rel = safeFileName (rig.getFileName());
            const auto path = "Rigs/" + rel;
            if (stored.contains (path, true)) continue;
            stored.add (path);
            info.rigs.add (rel);
            zip.addFile (rig, 9, path);

            juce::StringArray embedded;
            for (auto* a : xml->getChildWithTagNameIterator ("Asset"))
            {
                juce::MemoryBlock mb;
                const auto kind = a->getStringAttribute ("kind");
                if ((kind == "ir" || kind == "nam") && mb.fromBase64Encoding (a->getStringAttribute ("data")))
                {
                    addAsset (kind, a->getStringAttribute ("name"), mb);
                    embedded.add (a->getStringAttribute ("name"));
                }
            }
            // files that were too big to go inside the rig: take them from the library
            for (auto* s : xml->getChildWithTagNameIterator ("Slot"))
            {
                const auto name = s->getStringAttribute ("asset");
                if (name.isEmpty() || embedded.contains (name)) continue;
                for (auto kind : { "ir", "nam" })
                {
                    const auto f = assetFolder (kind).getChildFile (safeFileName (name));
                    juce::MemoryBlock mb;
                    if (f.existsAsFile() && f.loadFileAsData (mb)) { addAsset (kind, name, mb); break; }
                }
            }
        }

        juce::XmlElement man ("WorkshopPack");
        man.setAttribute ("version", 1);
        man.setAttribute ("name", info.name);
        man.setAttribute ("author", info.author);
        man.setAttribute ("created", juce::Time::getCurrentTime().toISO8601 (true));
        man.createNewChildElement ("Notes")->addTextElement (info.notes);
        for (auto& r : info.rigs) man.createNewChildElement ("Rig")->setAttribute ("file", r);
        for (auto& f : info.irs)  man.createNewChildElement ("IR")->setAttribute ("file", f);
        for (auto& f : info.nams) man.createNewChildElement ("NAM")->setAttribute ("file", f);
        const auto text = man.toString();
        zip.addEntry (new juce::MemoryInputStream (text.toRawUTF8(), text.getNumBytesAsUTF8(), true), 9, kManifest,
                      juce::Time::getCurrentTime());

        zipOut.getParentDirectory().createDirectory();
        zipOut.deleteFile();
        {
            juce::FileOutputStream out (zipOut);
            if (out.failedToOpen()) { error = "Could not write " + zipOut.getFullPathName(); return false; }
            if (! zip.writeToStream (out, nullptr)) { error = "Could not build the zip file"; return false; }
            out.flush();
            if (out.getStatus().failed()) { error = out.getStatus().getErrorMessage(); return false; }
        }
        return true;
    }

    // Makes the self-extracting installer: a copy of the installer program with the pack added to its end.
    inline bool writeInstaller (const juce::File& installerProgram, const juce::File& zipFile, const juce::File& exeOut, juce::String& error)
    {
        if (! installerProgram.existsAsFile()) { error = "The pack installer program was not found"; return false; }
        exeOut.deleteFile();
        if (! installerProgram.copyFileTo (exeOut)) { error = "Could not write " + exeOut.getFullPathName(); return false; }

        juce::FileOutputStream out (exeOut);       // opens at the end of the copied program
        juce::FileInputStream in (zipFile);
        if (out.failedToOpen() || in.failedToOpen()) { error = "Could not write " + exeOut.getFullPathName(); exeOut.deleteFile(); return false; }
        const juce::int64 start = out.getPosition();
        if (out.writeFromInputStream (in, -1) != zipFile.getSize()) { error = "Could not copy the pack into the installer"; return false; }
        out.writeInt64 (start);                   // little-endian
        out.write (kMagic, 8);
        out.flush();
        if (out.getStatus().failed()) { error = out.getStatus().getErrorMessage(); return false; }
        return true;
    }

    //==============================================================================
    // Reading a pack: a .zip, or an installer .exe with a pack at its end

    inline std::unique_ptr<juce::ZipFile> openPack (const juce::File& f)
    {
        if (! f.existsAsFile()) return nullptr;
        const auto size = f.getSize();
        if (size > kTrailerSize)
        {
            juce::FileInputStream in (f);
            if (in.openedOk() && in.setPosition (size - kTrailerSize))
            {
                const juce::int64 start = in.readInt64();
                char magic[8] = {};
                if (in.read (magic, 8) == 8 && std::memcmp (magic, kMagic, 8) == 0 && start > 0 && start < size - kTrailerSize)
                {
                    auto* file = new juce::FileInputStream (f);
                    if (! file->openedOk()) { delete file; return nullptr; }
                    auto* part = new juce::SubregionStream (file, start, size - kTrailerSize - start, true);
                    auto zip = std::make_unique<juce::ZipFile> (part, true);
                    return zip->getNumEntries() > 0 ? std::move (zip) : nullptr;
                }
            }
        }
        auto zip = std::make_unique<juce::ZipFile> (f);   // a plain zip
        return zip->getNumEntries() > 0 ? std::move (zip) : nullptr;
    }

    inline bool readEntry (juce::ZipFile& zip, int index, juce::MemoryBlock& out)
    {
        std::unique_ptr<juce::InputStream> s (zip.createStreamForEntry (index));
        if (s == nullptr) return false;
        out.reset();
        s->readIntoMemoryBlock (out);
        return true;
    }

    inline bool readInfo (juce::ZipFile& zip, Info& info)
    {
        const int idx = zip.getIndexOfFileName (kManifest);
        juce::MemoryBlock mb;
        if (idx < 0 || ! readEntry (zip, idx, mb)) return false;
        auto xml = juce::XmlDocument::parse (mb.toString());
        if (xml == nullptr || ! xml->hasTagName ("WorkshopPack")) return false;

        info = {};
        info.name    = xml->getStringAttribute ("name");
        info.author  = xml->getStringAttribute ("author");
        info.created = xml->getStringAttribute ("created");
        if (auto* n = xml->getChildByName ("Notes")) info.notes = n->getAllSubText();
        for (auto* e : xml->getChildWithTagNameIterator ("Rig")) info.rigs.add (e->getStringAttribute ("file"));
        for (auto* e : xml->getChildWithTagNameIterator ("IR"))  info.irs.add (e->getStringAttribute ("file"));
        for (auto* e : xml->getChildWithTagNameIterator ("NAM")) info.nams.add (e->getStringAttribute ("file"));
        return true;
    }

    struct InstallResult
    {
        int rigs = 0, assetsWritten = 0, assetsAlreadyThere = 0, assetsRenamed = 0, skipped = 0;
        juce::File rigDir;
        juce::StringArray problems;

        juce::String summary() const
        {
            juce::String s;
            s << rigs << (rigs == 1 ? " rig" : " rigs") << " installed in " << rigDir.getFullPathName() << ".\n";
            s << (assetsWritten + assetsRenamed) << " IR / NAM files added to the library";
            if (assetsAlreadyThere > 0) s << ", " << assetsAlreadyThere << " were already there";
            if (assetsRenamed > 0) s << " (" << assetsRenamed << " stored as \"name (2)\" because a different file had the same name)";
            s << ".";
            if (skipped > 0) s << "\n" << skipped << " other files in the pack were ignored.";
            if (! problems.isEmpty()) s << "\nProblems: " << problems.joinIntoString ("; ");
            return s;
        }
    };

    inline InstallResult install (juce::ZipFile& zip, const Info& info)
    {
        InstallResult r;
        r.rigDir = rigFolder().getChildFile (folderNameFor (info.name));

        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            const auto* e = zip.getEntry (i);
            if (e == nullptr || e->isSymbolicLink) { ++r.skipped; continue; }
            const auto name = e->filename;
            if (name.endsWithChar ('/') || name == kManifest) continue;
            if (! isSafeEntryName (name)) { ++r.skipped; continue; }

            const bool isRig = name.startsWith ("Rigs/") && name.endsWithIgnoreCase (".wrig");
            const bool isIr  = name.startsWith ("IRs/")  && ! name.substring (4).containsChar ('/');
            const bool isNam = name.startsWith ("NAMs/") && ! name.substring (5).containsChar ('/');
            if (! (isRig || isIr || isNam)) { ++r.skipped; continue; }

            juce::MemoryBlock data;
            if (! readEntry (zip, i, data)) { r.problems.add ("could not read " + name); continue; }

            if (isRig)
            {
                const auto dest = childFromEntryPath (r.rigDir, name.substring (5));
                dest.getParentDirectory().createDirectory();
                if (dest.replaceWithData (data.getData(), data.getSize())) ++r.rigs;
                else r.problems.add ("could not write " + dest.getFullPathName());
            }
            else
            {
                const auto fileName = name.fromLastOccurrenceOf ("/", false, false);
                const auto folder = assetFolder (isNam ? "nam" : "ir");
                bool wrote = false;
                const auto placed = placeAsset (folder, fileName, data, wrote);
                if (placed == juce::File())           r.problems.add ("could not write " + fileName);
                else if (! wrote)                     ++r.assetsAlreadyThere;
                else if (placed.getFileName() != safeFileName (fileName)) ++r.assetsRenamed;
                else                                  ++r.assetsWritten;
            }
        }
        return r;
    }
}
