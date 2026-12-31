#!/bin/sh
# Builds the plugin for Linux and for Windows, and what's handed out of each, on any 64-bit Linux with bubblewrap, curl and no admin rights:
#   installer/linux-and-windows.sh      leaves build/tonreto-keys-linux.tar.gz and build/tonreto-keys-windows.exe
# It's all done inside an Ubuntu 22.04 kept in $JAMMY, about 2.5 GB, since a plugin runs on no older a Linux than it's built on, and that's the oldest
# Ubuntu with WebKitGTK 4.1. Windows is built there too, by clang with mingw-w64, and its installer by NSIS. ./fetch-deps.sh has to have been run first.
set -e
cd "$(dirname "$0")/.."
PIANO=$(cd .. && pwd) DEPS=$(readlink -f deps) JAMMY=${JAMMY:-$HOME/.cache/tonreto-jammy} CMAKE=3.31.9
[ -d deps/vst3sdk ] || { echo "Run ./fetch-deps.sh first" >&2; exit 1; }
[ "$(uname -m)" = x86_64 ] || { echo "This needs a 64-bit Intel or AMD Linux" >&2; exit 1; }

inside() {   # inside <command...>: as root of the old Ubuntu, with the piano at /piano, and deps where it is, since it may be a link
  bwrap --bind "$JAMMY" / --bind "$PIANO" /piano --ro-bind "$DEPS" "$DEPS" --dev /dev --proc /proc --tmpfs /tmp --ro-bind "$(readlink -f /etc/resolv.conf)" /etc/resolv.conf \
    --unshare-user --uid 0 --gid 0 --unshare-pid --unshare-ipc --die-with-parent --clearenv --setenv PATH /opt/cmake/bin:/usr/sbin:/usr/bin:/sbin:/bin \
    --setenv HOME /root --setenv LANG C.UTF-8 --setenv DEBIAN_FRONTEND noninteractive --chdir /piano/clap "$@"
}

if [ ! -f "$JAMMY/ready" ]; then
  mkdir -p "$JAMMY"; T=$(mktemp -d); U=https://cdimage.ubuntu.com/ubuntu-base/releases/22.04/release
  curl -fsS "$U/SHA256SUMS" -o "$T/sums"; F=$(grep -oE 'ubuntu-base-22.04[.0-9]*-base-amd64.tar.gz' "$T/sums" | sort -V | tail -1)
  curl -fsS "$U/$F" -o "$T/$F"; (cd "$T" && grep "$F" sums | sha256sum -c -); tar -xzf "$T/$F" -C "$JAMMY" --exclude='dev/*'
  U=https://cmake.org/files/v3.31 F=cmake-$CMAKE-linux-x86_64.tar.gz   # Ubuntu's own is older than clap-wrapper takes
  curl -fsS "$U/cmake-$CMAKE-SHA-256.txt" -o "$T/sums"; curl -fsS "$U/$F" -o "$T/$F"; (cd "$T" && grep " $F\$" sums | sha256sum -c -)
  mkdir -p "$JAMMY/opt/cmake"; tar -xzf "$T/$F" -C "$JAMMY/opt/cmake" --strip-components=1; rm -r "$T"
  rm -f "$JAMMY/etc/resolv.conf"; : > "$JAMMY/etc/resolv.conf"
  printf 'APT::Sandbox::User "root";\nAPT::Install-Recommends "false";\nDpkg::Use-Pty "0";\n' > "$JAMMY/etc/apt/apt.conf.d/99inside"
  # dpkg gives files to users there are none of in here, so fakeroot, unpacked by hand first, tells it that it has. Left to try, it would stop at how this refuses
  inside sh -ec 'apt-get update -qq; cd /tmp; apt-get download -qq fakeroot libfakeroot; for d in *.deb; do dpkg-deb -x $d /; done
    FAKEROOTDONTTRYCHOWN=1 fakeroot-sysv apt-get install -y -qq clang lld ninja-build pkg-config libgtk-3-dev libwebkit2gtk-4.1-dev g++-mingw-w64-x86-64-posix nsis > /root/apt.log 2>&1 || { tail -5 /root/apt.log; exit 1; }
    ln -sfn 10-posix /usr/lib/gcc/x86_64-w64-mingw32/10   # clang passes over a folder that is not only a number'
  touch "$JAMMY/ready"
fi

inside sh -ec '
VERSION=$(sed -n "s/^project(.* VERSION \([0-9.]*\).*/\1/p" CMakeLists.txt) NAME="Tonreto Keys"; umask 022; mkdir -p build
echo "Linux"; CC=clang CXX=clang++ cmake -S . -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_MODULE_LINKER_FLAGS=-fuse-ld=lld > build/linux.log 2>&1 && cmake --build build/linux --target tonreto-piano_clap tonreto-piano_vst3 >> build/linux.log 2>&1 || { grep -E "rror" build/linux.log | head; exit 1; }
P=build/linux/plugins O=build/linux/tonreto-keys; rm -rf $O; mkdir -p $O; cp -R "$P/$NAME.clap" "$P/$NAME.vst3" $P/LICENSE $P/NOTICES.txt $O/; cp installer/linux/install.sh $O/install.sh
strip "$O/$NAME.clap" "$O/$NAME.vst3/Contents/x86_64-linux/$NAME.so"; chmod -R u=rwX,go=rX $O; chmod 755 $O/install.sh "$O/$NAME.clap"
tar --owner=0 --group=0 --numeric-owner --sort=name -C build/linux -czf build/tonreto-keys-linux.tar.gz tonreto-keys
echo "Windows"; cmake -S . -B build/windows -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=/piano/clap/installer/windows/toolchain.cmake > build/windows.log 2>&1 && cmake --build build/windows --target tonreto-piano_clap tonreto-piano_vst3 >> build/windows.log 2>&1 || { grep -E "rror" build/windows.log | head; exit 1; }
P=/piano/clap/build/windows/plugins; x86_64-w64-mingw32-strip "$P/CLAP/$NAME.clap" "$P/VST3/$NAME.vst3/Contents/x86_64-win/$NAME.vst3"
makensis -V2 -DVERSION=$VERSION -DPLUGINS=$P -DOUT=/piano/clap/build/tonreto-keys-windows.exe installer/windows/installer.nsi
ls -l build/tonreto-keys-linux.tar.gz build/tonreto-keys-windows.exe | tr -s " " | cut -d" " -f5,9'
