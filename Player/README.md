# NAM Player

A small standalone program to play guitar through `.nam` captures. Umberto, December 25, 2026: "a little standalone app that's just for us to experiment with". No plugin and no release.

It is The Workshop's NAM Input (`Source/effects/nam`) in a window of its own. Changes to NAM Input show up here too.

- **Full, Small, Light, Coded**: the whole capture, the small size inside an A2 file, and our two light copies.
- **Source/DeviceWatch.h** follows the audio interface as it is plugged in and out. Any other standalone program can use it.
- **Source/PlayerApp.cpp** is the shared window (`Source/StandaloneApp.cpp`) with the changes listed at its top.

Build: `cmake -S Player -B build-player && cmake --build build-player --config Release`. GitHub builds the Windows installer from the branch `nam-player`.
