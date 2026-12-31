#!/bin/sh
# Makes the Windows installer, build/tonreto-keys-<version>-windows.exe, of the CLAP and the VST3, on Linux, by clang with mingw-w64 and NSIS.
#   make installer-windows
set -e
cd "$(dirname "$0")/../.."
NAME="Tonreto Keys"
PLUGINS=$PWD/build/windows/plugins
VERSION=$(sed -n 's/^project(.* VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
cmake -S . -B build/windows -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$PWD/installer/windows/toolchain.cmake"
cmake --build build/windows --target tonreto-piano_clap tonreto-piano_vst3

x86_64-w64-mingw32-strip "$PLUGINS/CLAP/$NAME.clap" "$PLUGINS/VST3/$NAME.vst3/Contents/x86_64-win/$NAME.vst3"
makensis -V2 -DVERSION="$VERSION" -DPLUGINS="$PLUGINS" -DOUT="$PWD/build/tonreto-keys-$VERSION-windows.exe" installer/windows/installer.nsi
