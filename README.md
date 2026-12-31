# Converse

A creative echo whose repeats wear out a little more at every pass. Fourth plug-in of the Confine, Contort and Convect family.

**Status: early prototype.** The native editor scales from 75% to 200% (right-click for zoom and bypass). Drag vertically, hold Shift for fine adjustment, double-click to reset or click a value to type it. Click Mix to lock it or the preset name to browse, load and save presets. Use Tab or Shift+Tab to move between controls, arrows to adjust, Return to edit and Escape to cancel. A [silent macOS VoiceOver test window](docs/CNVS-42-VoiceOver.md) is available separately. The earlier generic editor’s [host checks](docs/CNVS-32-retours.md) passed in Ableton Live (AU and VST3) and REAPER (AU, VST3 and CLAP) on Apple silicon.

![Converse window, design mockup](docs/ui/tape.png)

*Design mockup of the window, not a screenshot of a plug-in.*

## Build and test

You need a C++20 compiler, CMake 3.22 or later and Ninja (Visual Studio on Windows, with the `windows-release` preset).

```bash
git clone --recurse-submodules https://github.com/sybianca/converse.git
cd converse
cmake --preset release
cmake --build --preset release
ctest --preset release
```

The native Release build writes VST3, CLAP and (on macOS) AU bundles to `build/release/plugin/Converse_artefacts/Release/`. It does not install them. For an existing checkout, run `git submodule update --init --recursive` first. Linux build dependencies are listed in the [Linux reference image](.github/environment/linux/Dockerfile).

### Continuous integration

Pushes to main and pull requests run [quick checks](.github/workflows/ci.yml) on Linux without downloading submodules. They check SPDX headers, the listening page, stereo impulse responses for all ten factory presets and the bypass path. Run `bash tools/quick-check.sh` from a clean checkout to reproduce the job. To run just the engine check with CMake:

```sh
cmake -S . -B build/quick -DBUILD_TESTING=OFF -DCONVERSE_BUILD_PLUGIN=OFF
cmake --build build/quick --target converse_quick_smoke --parallel 4
build/quick/converse_quick_smoke
```

**First use of Portability.** Run [Environment](.github/workflows/environment.yml) manually from main for the chosen platform. It publishes only missing references as `ref-*` prereleases and stores the Linux image in GHCR. This requires release and package write access. Repeat after changing a reference input or when the hosted compiler or SDK changes. [Reference lifecycle and troubleshooting](docs/CI-references.md).

For milestone checks, use **Actions → Run workflow** on the relevant workflow. Both workflows also run every night (DSP at 04:47 UTC, Portability at 05:17 UTC, on the three platforms) and on version tags (`v*`). Neither runs on ordinary branch pushes.

- [DSP](.github/workflows/dsp.yml) runs the full engine and offline tools suite once on Linux. Only Catch2 is fetched. No JUCE or plug-in build is involved.
- [Portability](.github/workflows/portability.yml) defaults to macOS. Select Linux, Windows or all three as needed. Version tags select all three. Each runner verifies and restores the reference tools, juceaide, the VST3 and CLAP test hosts and its own compiler cache, then builds the plug-in binaries and tests VST3 and CLAP session recall and rendering, CLAP ports, presets and bypass. macOS also checks AU signing, processor and editor tests, and native accessibility. Live and REAPER acceptance remains manual.

To reproduce the portability checks in a separate native build:

```sh
cmake -S . -B build/ports -G Ninja -DCMAKE_BUILD_TYPE=Release -DCONVERSE_PORTABILITY_TESTS=ON
cmake --build build/ports --target converse_portability
ctest --test-dir build/ports -L '^portability$' --no-tests=error --output-on-failure
```

For engine-only work configure with `cmake --preset release -DCONVERSE_BUILD_PLUGIN=OFF`. Set it back to `ON` to build the plug-in again.

## Comparing settings

Choose **Factory** for the ten listening presets. **Save** and **Load** use `.converse` files. Loading a preset keeps Bypass unchanged. Enable **Lock Mix** to keep your dry/wet balance too. User presets store ducking settings. Factory presets clear both ducking amounts.

**B** starts as a copy of **A** when first selected. Each side remembers its last 100 edits independently. Reopening a project restores both sides, the active side, preset names and the Mix lock. The undo histories and delay buffer are not saved.

## Session checks

The plug-in tests cover parameter recall, gestures, comparisons and user files. On Unix, `clap_ports` loads the CLAP binary and checks its state and audio output. For the macOS AU and VST3 checks, register the matching AU build first, then run these commands from the repository root.

```bash
cmake --build --preset release --target converse_session_host
build/release/tests/converse_session_host "$PWD/build/release/plugin/Converse_artefacts/Release/VST3/Converse.vst3"
```

## Offline tools

| Tool | Use |
| --- | --- |
| `converse-sources` | Writes the synthetic sources: phrase, snare, drums, pad |
| `converse-render` | WAV in, WAV out, any setting by its identifier (`--list` shows them) |
| `converse-match` | Brings several renders to the same loudness |
| `tools/listening-page.mjs` | Builds a blind listening page |

The design documents are in French: [specification](docs/SPEC.md), [architecture](docs/ARCHITECTURE.md), [backlog](docs/BACKLOG.md).

## Licence

[AGPL-3.0-only](LICENSE). Third-party components are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
