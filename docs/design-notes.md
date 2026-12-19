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
