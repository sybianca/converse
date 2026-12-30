# Third-party components

Every dependency, fonts included, is listed here with its version and licence.

## In this repository

| Component | Version | Licence | Used in |
| --- | --- | --- | --- |
| [IBM Plex Sans](https://github.com/IBM/plex) | Fontsource 5.3.1, copied from Confine | OFL-1.1, Copyright IBM Corp., Reserved Font Name "Plex" | `docs/ui/mockup.html` |
| [IBM Plex Sans](https://github.com/IBM/plex) Regular and SemiBold | Confine commit `1b2580a5e68bd11ea6a0515828615da3e3a07352` | OFL-1.1, Copyright © 2017 IBM Corp., Reserved Font Name "Plex" | `ui/fonts/IBMPlexSans-Regular.ttf`, `ui/fonts/IBMPlexSans-SemiBold.ttf`, `ui/fonts/OFL.txt` |
| Confine: palette, knob geometry, `engine/Ducker.h` and `engine/Tempo.h` ported to JavaScript | commit `1b2580a` | AGPL-3.0-only | `docs/ui/mockup.html` |
| Confine: `engine/ParamTable.h`, `engine/ParamTable.cpp`, `engine/Ramp.h`, `engine/Ceiling.h`, `engine/Tempo.h`, `engine/Ducker.h` | commit `1b2580a5e68bd11ea6a0515828615da3e3a07352` | AGPL-3.0-only | Same paths here, adapted |
| Confine: `engine/Ducker.h`, `engine/Ramp.h`, to the byte | commit `1b2580a5e68bd11ea6a0515828615da3e3a07352` | AGPL-3.0-only | `tests/engine/confine/`, reference for the tests only |
| Confine: `tests/check_spdx.cmake`, `tests/check_third_party.cmake` | commit `1b2580a5e68bd11ea6a0515828615da3e3a07352` | AGPL-3.0-only | Same paths here, adapted |
| Convect: `engine/Oversampler.h`, itself from Contort | commit `2ede4f044f3429c1d7c0bc0e675131d0fbcabd06` | AGPL-3.0-only | `engine/Converter.h`, adapted |

Every copied file was unmodified in its own repository at that commit.

## Tests only, as a submodule

| Component | Version | Licence |
| --- | --- | --- |
| [Catch2](https://github.com/catchorg/Catch2), tests only | 3.16.1 (`08092139210881f01a34e60c5f2fd6afa0ea4024`) | BSL-1.0 |

## Plug-in dependencies (pinned submodules)

| Component | Version | Licence |
| --- | --- | --- |
| [JUCE](https://github.com/juce-framework/JUCE) | 9.0.7 (`ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a`) | AGPL-3.0 (dual-licensed; the AGPL terms apply here) |
| [VST 3 SDK](https://github.com/steinbergmedia/vst3sdk), bundled with JUCE | 3.8.0 | MIT |
| [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions) | `cacbc07d54a86f35c2c4430ab37cdb57b6b746da` | MIT |
| [clap](https://github.com/free-audio/clap) and [clap-helpers](https://github.com/free-audio/clap-helpers) | 1.2.10 (`195b42a004144fab0b3cf95e9c067187d15365b7`), `a380c978f429103e08afc1d17e9efbf3e3c96ee2` | MIT |

The build adapts `src/wrapper/clap-juce-wrapper.cpp` from clap-juce-extensions in the build tree only. See `cmake/ConverseClap.cmake`, `plugin/ClapPorts.h` and `plugin/ReadState.h`. Copyright 2019–2020 Paul Walker, [MIT licence](libs/clap-juce-extensions/LICENSE.md).

## Development tools, not distributed

Google Chrome (driven by `tools/check-mockup.mjs`) and Node.js.
