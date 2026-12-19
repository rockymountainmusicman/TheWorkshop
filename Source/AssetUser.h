#pragma once

#include <juce_core/juce_core.h>

// Implemented by effects that load a file (an impulse response or a NAM model). The Workshop uses it to keep a copy of that file in
// its own library folder (AppData / Roaming / The Workshop / IRs or NAMs) and to point the effect at the copy when a rig is loaded.
struct AssetUser
{
    virtual ~AssetUser() = default;
    virtual const char* assetKind() const = 0;               // "ir" or "nam"
    virtual juce::File getAssetFile() const = 0;             // the file currently loaded, or an empty File
    virtual bool loadAssetFile (const juce::File&) = 0;      // message thread
};
