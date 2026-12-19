# The Workshop: design notes

* Each effect is a normal juce::AudioProcessor from its own plugin, compiled in. The chain calls prepareToPlay,
  processBlock and createEditor on them directly (no VST3 hosting), so there is no extra plugin boundary.
* Each effect lives in its own folder so the identically named PluginProcessor/PluginEditor/Look files do not clash; quoted
  includes resolve inside the folder. Their only global entry point, createPluginFilter(), was removed from each copy.
* The chain runs stereo. Blocks are cut into pieces no larger than the size announced in prepareToPlay before they reach
  the effects (a lesson from a Pro Tools crash caused by oversized blocks).
* Editing the chain takes a lock; the audio thread uses a try-lock and passes audio through for a block if an edit is in
  progress. New effects are built and prepared before the lock is taken.
* Loading a session or rig rebuilds the chain on the message thread; the editor is told first so it can close the effect
  window it is showing. Effect windows are embedded and scaled to fit, keeping their aspect ratio.
* Saved state: a WorkshopState XML with the master/bypass parameters and, per slot, the effect id, bypass flag and the
  effect's own state (base64). Effect ids in EffectFactory.cpp must never change.
* Side / Pan per slot (dsp/SlotRouting.h): Left only / Right only / Mono to pan feed the effect a copy of one side (or the mono sum)
  in a scratch buffer and write its output back. The untouched side goes through a hold line set to the slot's latency, so a
  Left only slot followed by a Right only slot stays time-aligned. The hold line's memory is set aside on the message thread.
  Stereo with Pan centred leaves the audio bit-for-bit as before.
* Packs (pack/PackFormat.h, shared with PackInstaller/PackInstaller.cpp): a zip with pack.xml, Rigs/, IRs/ and NAMs/. The
  installer .exe is TheWorkshopPackInstaller.exe with the zip appended, then the zip's start (int64, little-endian) and
  "WSPACK01". Unpacking only accepts .wrig files under Rigs/ and single files under IRs/ and NAMs/ with safe names. Assets are
  never overwritten: placeAsset reuses an identical file or writes "name (n)"; restoreAsset uses the same rule with the copy
  embedded in the rig, so the rig always gets the file it was saved with.
