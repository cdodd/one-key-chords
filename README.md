# One Key Chords

A MIDI plugin that plays a whole chord when you press one key. It has 100 chord sets in styles from pop and jazz to house and classical, each with a chord for all 12 keys. It is a VST3 plugin for Linux, macOS and Windows.

![The plugin window, with a chord held](screenshot.png)

Its companion, [**Music Toolbox Arpeggiator**](https://github.com/cdodd/music-toolbox-arpeggiator), plays the notes of a chord one after another. Put One Key Chords before it to arpeggiate chords with one finger.

## Install

Unzip the build for your system, copy `OneKeyChords.vst3` to your plugin folder, and rescan plugins in your DAW.

| System | Plugin folder |
|---|---|
| Linux (x86-64, glibc 2.34 or later, such as Ubuntu 22.04) | `~/.vst3` |
| macOS 10.15 or later (Apple silicon and Intel) | `~/Library/Audio/Plug-Ins/VST3` |
| Windows 10 or later (x64) | `C:\Program Files\Common Files\VST3` |

The builds are not signed with a developer certificate. If macOS blocks a downloaded copy, run:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/OneKeyChords.vst3
```

## Set it up

The plugin sends notes, not sound, so its output has to reach an instrument. It appears in the list of instruments, and its audio output is silent.

- **If your DAW can chain plugins on a track:** put One Key Chords before your instrument.
- **If it can't:** put One Key Chords on its own track. On your instrument's track, choose One Key Chords as the MIDI input.

## Controls

The display has two views, switched with **Keys / Map**:

- **Keys** shows the chord on each key of a one-octave keyboard, with a small keyboard below showing every note that is sounding.
- **Map** draws the notes of all 12 chords by pitch, so you can compare the voicings in a set.

Click a key or a map column to hear its chord, or drag across several. Click the set name to choose from all 100 sets, or use the arrows or the mouse wheel over the name. The window can be resized.

| Control | What it does |
|---|---|
| Chord Set | 1 to 100. |
| Chord Mode | On: keys play chords. Off: notes pass through unchanged. |
| Transpose | −12 to +12 semitones. The chord names change to match. Double-click the value to reset it. |
| Voice | **Poly**: chords can overlap. **Mono**: a new key replaces the current chord. |
| Velocity | Use the velocity you play, or a fixed value. Drag the **Fixed at** slider to set it, or use the mouse wheel over it for single steps. |
| Channel | Omni, or a single channel. Notes on other channels pass through unchanged. |

Every control can be automated. Keys from C4 to B4 (MIDI 60 to 71) play the voicings as listed; other octaves shift them by whole octaves. Controllers, pitch bend and pressure pass through. Program changes and SysEx do not.

## Build

You need CMake 3.16 or later and a C++17 compiler. On Linux you also need the X11 and OpenGL headers:

```bash
sudo apt install build-essential cmake git libgl-dev libx11-dev libxcursor-dev libxext-dev libxrandr-dev
```

The first configure downloads the plugin framework, [DPF](https://github.com/DISTRHO/DPF), at a pinned version, and fixes three faults in it (see `cmake/PatchDpf.cmake`). To use your own copy, add `-DDPF_DIR=path`; it is copied, not changed.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build --config Release --parallel
```

```bash
ctest --test-dir build --build-config Release --output-on-failure --parallel 4
```

The plugin is `build/bin/OneKeyChords.vst3`. For a macOS build that runs on both Apple silicon and Intel, add `"-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"` to the first command. To build for Windows on Linux with MinGW-w64, add `-DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake`.

To zip a build into `dist/`:

```bash
cmake -DBUILD=build -DNAME=linux-x86_64 -P cmake/Package.cmake
```

### Automatic builds

`.github/workflows/build.yml` builds and tests all three systems on every push, and keeps the zipped plugins as artifacts. Pushing a tag such as `v1.0.0` also attaches them to a release. Set the same version in `CMakeLists.txt` first. GitHub only runs workflows from the top of a repository, so this folder has to be the root of its own repository.

## How it's organised

| Path | Contents |
|---|---|
| `data/chord_sets.json` | The chord sets. After editing, run `python3 tools/gen_chord_table.py` to update `src/ChordTable.cpp`. |
| `src/Engine.*` | MIDI in, chords out. Has no plugin or display code. |
| `src/ChordPlugin.*` | Connects the engine to the host: parameters, saved state, MIDI. |
| `src/ChordUI.cpp` | The display, drawn on the GPU with NanoVG. |
| `src/DistrhoPluginInfo.h` | The plugin's name and IDs. |
| `shared/` | Code that both plugins use: the window and its controls, MIDI in and out, and the test host. |
| `cmake/Plugin.cmake` | How the plugin is built and tested. |
| `test/engine_test.cpp` | Every chord, shared notes, mono, pass-through, mouse playing, and 100,000 random steps checking for stuck notes. |
| `test/plugin_test.cpp` | Loads the built plugin as a host does, then checks its chords, timing, controllers and saved settings. |

### Shared code

This plugin and Music Toolbox Arpeggiator are built the same way, but each repository is complete on its own. `shared/`, `cmake/`, `resources/`, `LICENSE`, `.gitignore` and `.github/workflows/build.yml` are the same in both, so copy any change to the other one. To check that they match:

```bash
cmake -DOTHER=path/to/the/other/plugin -P cmake/CompareShared.cmake
```

## Disclaimer

This plugin was made using Claude Opus 5.6, an AI model from Anthropic.

## Licence

[MIT](LICENSE). `THIRD_PARTY_LICENSES.txt` lists the licences of the libraries and the font.
