# Adding a plugin to The Workshop (and to Modular DAW)

One command, with the plugin's repository next to this one:

    python tools/bundle-effect.py ../PreAmble --blurb "Eleven microphone preamps in one" --category "Preamps and tuner"

It copies the plugin into `Source/effects/<id>` with a small `effect.txt` (id, class, name, description, menu group). The groups are
in signal order and listed in `Source/EffectFactory.h`; without one the effect goes under *Other*. The build
looks for those files, so the effect is in the **Add effect** menu after the next build. There is no list to edit. Commit the new folder.

- **Several plugins in one repository** (UmberfieldPedals): name the plugin's folder and the folder they share, as in
  `--source umber --shared common --id burntumber`. In UmberfieldPreamps each plugin has its own folder with a CMakeLists.txt, so
  give that folder as the repository.
- **Updating** an effect that was added this way: run the same command again, without `--blurb`. Make changes in the plugin's own
  repository, because this overwrites the copy here.
- **The plugin's tests** in its `tests` folder come along when they don't need JUCE, and run with the others.
- **Fonts and pictures** compiled in with `juce_add_binary_data` come along too. They need their own `NAMESPACE`, and `HEADER_NAME`
  must be that name with `.h`.
- **Never change an `id`**: saved rigs and sessions find the effect by it.
- **Modular DAW** builds the same folder in through `cmake/WorkshopChain.cmake`, so it has the new effect once it points at the new
  commit of this repository.

Effects that load an impulse response or a NAM model should implement `Source/AssetUser.h`, so rigs can carry the file.

## Checking a change

    cmake --build build --target WorkshopChainBench

Then run it with `--panels` (every effect's panel shows, also when its window is opened again), without anything for CPU use, or
with `--patchbay` and a folder to check the routing and get pictures of it, or with `--render`, `--effects` or `--rest` and a folder to compare the sound of two builds. See the top of `tests/ChainBench.cpp`.
