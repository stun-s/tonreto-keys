# Tonreto Keys

A modeled piano plugin for macOS, Windows and Linux, as a CLAP, a VST3 and an Audio Unit. It has no samples: every note is worked out as it's played. Installers are under [Releases](https://github.com/stun-s/tonreto-keys/releases) here and at [tonreto.com](https://tonreto.com/).

This is the code for the plugin, its engine and its presets. It doesn't include the code for creating new presets.

## From the command line

`tonreto` plays a MIDI file into a WAV, with no DAW. This installs it, and not the plugin, on a Mac or Linux:

```bash
curl -fsSL https://raw.githubusercontent.com/stun-s/tonreto-keys/main/install-cli.sh | sh
tonreto song.mid song.wav --piano japanese-fx-grand --strike -6
```

Every setting of the plugin is an option, which `tonreto --help` lists. That's all an LLM needs to make music with it too, since it can write the MIDI file itself.

## Building it

On a Mac, with Xcode's command line tools, CMake 3.27 or later and Ninja:

```bash
cd clap
make          # gets what it's built with into deps/, and builds into build/plugins
make install  # and puts the plugins in your Library
```

On Linux it needs clang, GTK 3 and WebKitGTK 4.1 (`libgtk-3-dev` and `libwebkit2gtk-4.1-dev` on Ubuntu) as well:

```bash
cd clap
make CC=clang CXX=clang++
```

`make cli` builds only the command-line version, into `build/tonreto`, which takes a C and C++ compiler and git and nothing else.

The downloads are made by `make installer-mac` on a Mac, and by `make installer-linux` and `make installer-windows` on Ubuntu 22.04, where `installer/linux/tools.sh` and `installer/windows/tools.sh` install what each needs.

## Checking an installer

[GitHub builds the installers](.github/workflows/installers.yml) from each version's tag, and signs a receipt that says which commit each one came from. [GitHub's command line tool](https://cli.github.com/) checks a download against it:

```bash
gh attestation verify <the file> -R stun-s/tonreto-keys
```

## What's here

| | |
|---|---|
| [`engine/`](engine) | The piano, in C with clang's vectors and nothing else to link. [`engine.h`](engine/engine.h) has the calls a host makes |
| [`engine/pianos.h`](engine/pianos.h) | The three pianos, some 190,000 settings each, which [`params.h`](engine/params.h) names and [`about.h`](engine/about.h) describes |
| [`clap/`](clap) | The plugin, a CLAP that [clap-wrapper](https://github.com/free-audio/clap-wrapper) makes the VST3 and the Audio Unit from |
| [`clap/presets.h`](clap/presets.h) | The presets: which piano each is on, its level, and where it starts the dials |
| [`clap/panel/`](clap/panel) | The panel, one page of HTML |
| [`clap/cli.cpp`](clap/cli.cpp) | The command-line version, which runs the plugin as a host does |
| [`clap/test/`](clap/test) | What the sound is held to on each build |
| [`clap/installer/`](clap/installer) | What makes the installers, by system |

Every overtone of every key is up to eight dying tones that build from nothing, and a strike has a sound of its own beside them. A harder blow is brighter, no two strikes of a key are quite alike, and strings with no damper on them answer the ones that are played. The room comes last. The engine runs at 48 kHz, and Lite is the same engine at 24.

## The pianos

The presets are fitted to commercial concert recordings, and open sample libraries were used in making them, which [`NOTICES.txt`](NOTICES.txt) credits. No recorded audio is included.

## License

Copyright (C) 2026 Tonreto. It's free software under the [GNU GPLv3](LICENSE), and comes with no warranty. What the plugin is built with is under licenses of its own, which are in [`NOTICES.txt`](NOTICES.txt).
