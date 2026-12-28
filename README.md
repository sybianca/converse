# Converse

A creative echo whose repeats wear out a little more at every pass. Fourth plug-in of the Confine, Contort and Convect family.

**Status: early prototype.** There is no plug-in yet, only the audio engine under construction and offline tools. Nothing here is ready for a session.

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
