#!/bin/sh
# Makes the Linux download, build/tonreto-keys-<version>-linux.tar.gz, of the CLAP and the VST3.
#   make installer-linux
# A plugin runs on no older a Linux than it's built on, so it's built on Ubuntu 22.04, the oldest with WebKitGTK 4.1.
set -e
cd "$(dirname "$0")/../.."
NAME="Tonreto Keys"
PLUGINS=build/linux/plugins
VERSION=$(sed -n 's/^project(.* VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
umask 022
CC=clang CXX=clang++ cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_MODULE_LINKER_FLAGS=-fuse-ld=lld
cmake --build build/linux --target tonreto-piano_clap tonreto-piano_vst3

AT=$(mktemp -d)
OUT=$AT/tonreto-keys
mkdir "$OUT"
cp -R "$PLUGINS/$NAME.clap" "$PLUGINS/$NAME.vst3" $PLUGINS/LICENSE $PLUGINS/NOTICES.txt installer/linux/install.sh "$OUT/"
strip "$OUT/$NAME.clap" "$OUT/$NAME.vst3/Contents/x86_64-linux/$NAME.so"
chmod -R u=rwX,go=rX "$OUT"
chmod 755 "$OUT/install.sh" "$OUT/$NAME.clap"
tar --owner=0 --group=0 --numeric-owner --sort=name -C "$AT" -czf "build/tonreto-keys-$VERSION-linux.tar.gz" tonreto-keys
