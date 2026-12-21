# Adding GateKeeper and Quiet On The Set to The Workshop

Copy everything in this folder into `Desktop\TheWorkshop`, keeping the folders, and let it replace the files it asks about.

New folders:
- Source/effects/gatekeeper/  (GateKeeper)
- Source/effects/quiet/       (Quiet On The Set)
- tests/GateKeeperDspTest.cpp, tests/QuietDspTest.cpp

Replaced files (your current Desktop versions as of 21 Dec 2026, 01:20 UTC, with only these lines changed):
- CMakeLists.txt: the two effects' sources added after SpaceWheel; GateKeeper and Quiet added to the DSP test loop
- Source/EffectFactory.h: GateKeeper and Quiet added at the end of the list, kNumEffects 23 -> 25
- Source/EffectFactory.cpp: the two includes, menu entries and create lines
- tests/DspCoexistTest.cpp: both DSP headers included
- README.md: twenty-three -> twenty-five, table rows, a section for each, and the list of effects that also come as separate plugins

If you have changed any of those five files since then, merge by hand: each change is listed above and in the effects' own notes.
Saved rigs are not affected (they store each effect by its text id, and the new ones are only added).
Then commit and push; GitHub Actions builds The Workshop and its installer as before.
