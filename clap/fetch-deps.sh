#!/bin/sh
# Fetches what the plugin is built with into deps/, which isn't in git, at the versions below. Each is an exact commit, since a tag can be moved.
#   ./fetch-deps.sh          or only some of them, by name, as ./fetch-deps.sh clap
# When clap-wrapper's version changes, set the CLAP, VST3 and Audio Unit SDKs' to the ones in its cmake/base_sdks.cmake.
set -e
cd "$(dirname "$0")"
mkdir -p deps && cd deps
ONLY=$*
at() {   # at <folder> <repository> <commit>
  case " $ONLY " in "  " | *" $1 "*) ;; *) return 0 ;; esac
  [ -d "$1" ] || git clone -q --filter=blob:none "https://github.com/$2.git" "$1"
  git -C "$1" -c advice.detachedHead=false checkout -q "$3"
}
at clap free-audio/clap 195b42a004144fab0b3cf95e9c067187d15365b7   # 1.2.10
at clap-wrapper free-audio/clap-wrapper c3a2531a5e66572b4246fc64271e2103d0de37bb   # v0.18.0
at AudioUnitSDK apple/AudioUnitSDK 53a9a2008aae7fb1b0a9f093dd523b9b12f6c0d9   # AudioUnitSDK-1.1.0
at choc Tracktion/choc 8af031c2ba4f5723f4b0a5ca14e0b4984af15b0e
at vst3sdk steinbergmedia/vst3sdk 9fad9770f2ae8542ab1a548a68c1ad1ac690abe0   # v3.8.0_build_66
[ -n "$ONLY" ] || git -C vst3sdk submodule -q update --init --depth 1 base pluginterfaces public.sdk cmake   # what a plugin is built from, and not VSTGUI or the samples
