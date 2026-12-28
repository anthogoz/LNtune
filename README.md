# LNtune

Real-time vocal tuning. Pick a key, pick a scale, sing.

LNtune is free and open source, with no paid version and no locked features. It works entirely offline: no account, no activation, no telemetry, no update check.

![LNtune main screen](docs/screenshots/ui-2-main.png)

## This is version 0.5

LNtune works, but it has not been tested on enough machines yet to be called 1.0. That will only happen once people have used it on many different computers, in many DAWs and with many voices.

| | Format | Tested so far |
|---|---|---|
| Windows 10 and 11 | VST3 | By hand in Fender Studio Pro on Windows 11, plus automatic validation |
| | CLAP | Automatic validation only |
| | Standalone app | Automatic tests only |
| macOS 11 and later | VST3, AU, CLAP, app | Automatic validation on Apple Silicon only. Not tried on Intel or in a DAW yet |
| Linux x86_64, Ubuntu 22.04 or later | VST3, LV2, CLAP, app | Automatic validation only. Not tried in a DAW yet |

## How it works

LNtune does three things, many times per second:

1. **Find the note you sing.** It uses the **McLeod Pitch Method**: the sound is compared with shifted copies of itself until they line up, which gives the length of one cycle of the voice, and so its pitch. Several answers are often possible, so LNtune follows the most believable path over time instead of trusting each instant. This avoids most wrong octaves.
2. **Choose the right note.** It takes the closest note allowed by your key and scale. **Speed** decides how fast the voice glides there, and **Amount** how far it goes.
3. **Move the voice.** It uses the **PSOLA** method (*pitch-synchronous overlap-add*): the voice is cut into short overlapping pieces, one per cycle, which are played back closer together to go up or further apart to go down. The pieces themselves are not stretched, so the voice keeps its own tone instead of sounding sped up or slowed down.

Breaths, "s" sounds and other parts without a note are not corrected. With the default settings they pass through unchanged.

Both methods are well known and published. LNtune has its own implementation, and there is no AI model in it.

## Mostly vibe coded

LNtune is mostly vibe coded: an AI wrote most of the code, while a human decided what it should do and tried it in a DAW. Automatic tests check the sound processing, the plugin and its interface, but they do not replace experienced eyes and ears. If you know audio code, your review is very welcome.

## Help make it better

LNtune is a collaborative project, and every Lnkhey plugin will be. You do not need to write code to take part: telling us how it behaves on your setup is the most useful thing you can do right now.

- **It works?** [Say so](../../issues/new/choose), with your system and your DAW. That is how we get to 1.0.
- **Something is wrong?** [Report it](../../issues/new/choose), even if you are not sure it is a bug.
- **Something could be simpler or sound better?** [Suggest it](../../issues/new/choose).
- **You write code?** Read [CONTRIBUTING.md](CONTRIBUTING.md).

## Install

Download the file for your system from the [Releases page](../../releases).

- **Windows**: run the installer. It is not signed yet, so Windows may show a warning: choose *More info*, then *Run anyway*.
- **macOS**: open the package. It is not signed by Apple yet, so macOS will block it the first time: go to *System Settings > Privacy & Security* and choose *Open Anyway*.
- **Linux**: extract the archive and run `./install.sh`. It installs for your user only.

Then rescan plugins in your DAW and put LNtune first on your vocal track, or right after [LNcleaner](https://github.com/anthogoz/LNcleaner) if you use both.

## Use

1. Set **Key** and **Scale** to match your song. If you do not know them, leave Scale on Chromatic.
2. **Speed** sets how fast the voice reaches the right note. 0 ms gives the robot effect, higher values sound more natural.
3. **Amount** sets how much of the correction is applied.
4. **Latency**: use Low while recording and Normal for mixing.

Drag a block to change its value, double-click to type one, Alt+click to reset it.

**Advanced** adds:

- **Notes**: choose exactly which notes are allowed.
- **Vibrato**: starts after a delay on held notes, and moves the pitch, the volume and the formant.
- **Formant**: makes the voice deeper or brighter without changing the note.
- **Mix**: blends the original voice back in.

In the standalone app, choose your microphone in **Audio settings**, put headphones on, then click **Turn input on**.

## Share projects

You can exchange projects with someone who has another version of LNtune, older or newer, on another system. Every setting that both versions know is kept.

- Use the same plugin format on both sides: a DAW treats VST3, AU, CLAP and LV2 as different plugins.
- A setting added in a newer version has no effect in an older one, but it is not lost when the project is saved again.

## Known limits

- One voice at a time. Chords, choirs and full mixes are not supported.
- Very raspy voices can confuse the note detection between two octaves.
- Low latency mode does not detect notes below 85 Hz. Normal mode goes down to 65 Hz.

## Build

You need CMake 3.22 or later and a C++20 compiler: Visual Studio 2019, Xcode 16 or GCC 11, or later. JUCE and the CLAP libraries are downloaded on the first run.

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The plugins end up in `build/LNtune_artefacts/Release`. On Linux, install the packages listed in [the build workflow](.github/workflows/build.yml) first.

The signal processing in `dsp/` does not depend on JUCE or on any plugin format.

## Licence

[GNU AGPL v3](LICENSE). You can use LNtune for any music, commercial or not. If you share a modified version, share its source code under the same licence.

LNtune is built with [JUCE](https://juce.com) and uses the [Inter](https://rsms.me/inter/) typeface. See [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt). VST and ASIO are trademarks of Steinberg Media Technologies GmbH.

The voices in the tests and screenshots come from [vocadito](https://zenodo.org/records/5578807), licensed under CC BY 4.0. They are not included in this repository.
