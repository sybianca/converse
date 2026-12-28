# Third-party components

Every dependency, fonts included, is listed here with its version and licence.

## In this repository

| Component | Version | Licence | Used in |
| --- | --- | --- | --- |
| [IBM Plex Sans](https://github.com/IBM/plex) | Fontsource 5.3.1, copied from Confine | OFL-1.1, Copyright IBM Corp., Reserved Font Name "Plex" | `docs/ui/mockup.html` |
| Confine: palette, knob geometry, `engine/Ducker.h` and `engine/Tempo.h` ported to JavaScript | commit `1b2580a` | AGPL-3.0-only | `docs/ui/mockup.html` |

## Planned, not included yet

| Component | Version | Licence |
| --- | --- | --- |
| [JUCE](https://github.com/juce-framework/JUCE) | 9.0.7 (`ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a`) | AGPL-3.0 (dual-licensed; the AGPL terms apply here) |
| [VST 3 SDK](https://github.com/steinbergmedia/vst3sdk), bundled with JUCE | 3.8.0 | MIT |
| [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions) | `cacbc07d54a86f35c2c4430ab37cdb57b6b746da` | MIT |
| [clap](https://github.com/free-audio/clap) and [clap-helpers](https://github.com/free-audio/clap-helpers) | 1.2.10 (`195b42a0`), `a380c978` | MIT |
| [Catch2](https://github.com/catchorg/Catch2), tests only | 3.16.1 (`08092139210881f01a34e60c5f2fd6afa0ea4024`) | BSL-1.0 |

## Development tools, not distributed

Google Chrome (driven by `tools/check-mockup.mjs`) and Node.js.
