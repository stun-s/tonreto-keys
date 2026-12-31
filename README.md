# Tonreto Keys

A modeled piano plugin for macOS, Windows and Linux, as a CLAP, a VST3 and an Audio Unit. It has no samples: every note is worked out as it's played. Installers are under [Releases](https://github.com/stun-s/tonreto-keys/releases) here and at [tonreto.com](https://tonreto.com/).

This is the code for the plugin, its engine and its presets. It doesn't include the code for creating new presets.

## Building it

On a Mac, with Xcode's command line tools, CMake 3.21 or later and Ninja:

```bash
cd clap
./fetch-deps.sh  # gets what it's built with into deps/
make             # builds into build/plugins
make install     # and puts the plugins in your Library
```

On Linux it needs clang, GTK 3 and WebKitGTK 4.1 (`libgtk-3-dev` and `libwebkit2gtk-4.1-dev` on Ubuntu) as well:

```bash
cd clap
./fetch-deps.sh
CC=clang CXX=clang++ cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target tonreto-piano_clap tonreto-piano_vst3
```

`clap/installer/linux-and-windows.sh` makes the downloads for both Linux and Windows on any Intel or AMD Linux with bubblewrap, in an Ubuntu 22.04 of its own that takes about 2.5 GB. `make installer` makes the Mac's.

## Checking an installer

[GitHub builds the installers](.github/workflows/installers.yml) from each version's tag, and signs a receipt that says which commit each one came from. [GitHub's command line tool](https://cli.github.com/) checks a download against it:

```bash
gh attestation verify tonreto-keys-macos.pkg -R stun-s/tonreto-keys
```

## What's here

| | |
|---|---|
| [`engine/`](engine) | The piano, in C with clang's vectors and nothing else to link. [`engine.h`](engine/engine.h) has the calls a host makes |
| [`engine/pianos.h`](engine/pianos.h) | The three pianos, some 190,000 settings each, which [`params.h`](engine/params.h) names and [`about.h`](engine/about.h) describes |
| [`clap/`](clap) | The plugin, a CLAP that [clap-wrapper](https://github.com/free-audio/clap-wrapper) makes the VST3 and the Audio Unit from |
| [`clap/presets.h`](clap/presets.h) | The presets: which piano each is on, its level, and where it starts the dials |
| [`clap/panel/`](clap/panel) | The panel, one page of HTML |
| [`clap/installer/`](clap/installer) | What makes the installers, by system |

Every overtone of every key is up to eight dying tones that build from nothing, and a strike has a sound of its own beside them. A harder blow is brighter, no two strikes of a key are quite alike, and strings with no damper on them answer the ones that are played. The room comes last. The engine runs at 48 kHz, and Lite is the same engine at 24.

## The pianos

The presets are fitted to commercial concert recordings, and open sample libraries were used in making them, which [`NOTICES.txt`](NOTICES.txt) credits. No recorded audio is included.

## License

Copyright (C) 2026 Tonreto. It's free software under the [GNU GPLv3](LICENSE), and comes with no warranty. What the plugin is built with is under licenses of its own, which are in [`NOTICES.txt`](NOTICES.txt).
