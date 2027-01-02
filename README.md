# Tonreto Keys

A modeled piano plugin for macOS, Windows and Linux. It has no samples: every note is worked out as it's played. It also comes as `tonreto`, which plays MIDI files from the command line.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset=".github/panel-dark.png">
  <img src=".github/panel-light.png" width="964" alt="The plugin's panel: dials for the hammers, dampers, strings, EQ, reverb and output, over a keyboard">
</picture>

This is the code for both, with the engine and its presets. It doesn't include the code for creating new presets.

## Install

### The plugin

Get the one for your system from [Releases](https://github.com/stun-s/tonreto-keys/releases) or [tonreto.com](https://tonreto.com/).

| System | File | Plugin formats |
|---|---|---|
| macOS 11 or later | `.pkg` | Audio Unit, VST3 and CLAP |
| Windows 10 or later | `.exe` | VST3 and CLAP |
| Linux | `.tar.gz`, with an `install.sh` in it to run | VST3 and CLAP |

The installers aren't signed with Apple or Microsoft yet, so both will warn you about them.

### The command line

On a Mac or Linux:

```bash
curl -fsSL https://tonreto.com/install-cli.sh | sh
```

It plays a MIDI file into a WAV, and each of the plugin's settings is an option:

```bash
tonreto song.mid song.wav --piano japanese-cf-grand --strike -6
```

This lists them:

```bash
tonreto --help
```

### Checking a download

[GitHub builds everything in a release](.github/workflows/installers.yml) from that version's tag, and signs a receipt that says which commit each file came from. [GitHub's command line tool](https://cli.github.com/) checks a file against it:

```bash
gh attestation verify <file> -R stun-s/tonreto-keys
```

## Build

### The plugin

On a Mac, with Xcode's command line tools, CMake 3.27 or later and Ninja, this builds into `clap/build/plugins`:

```bash
make -C clap
```

And this puts the plugins in your Library:

```bash
make -C clap install
```

Linux needs clang, GTK 3 and WebKitGTK 4.1 as well, which are `clang`, `libgtk-3-dev` and `libwebkit2gtk-4.1-dev` on Ubuntu:

```bash
make -C clap CC=clang CXX=clang++
```

### The command line

This takes only a C and C++ compiler and git, and builds `clap/build/tonreto`:

```bash
make -C clap cli
```

### The downloads

On a Mac:

```bash
make -C clap installer-mac
```

On Ubuntu 22.04, once [`linux/tools.sh`](clap/installer/linux/tools.sh) has installed what it needs:

```bash
make -C clap installer-linux
```

And once [`windows/tools.sh`](clap/installer/windows/tools.sh) has, on the same Ubuntu:

```bash
make -C clap installer-windows
```

## What's here

| Path | What it is |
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
