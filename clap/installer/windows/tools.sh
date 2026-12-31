#!/bin/sh
# Installs what build.sh needs, as root on Ubuntu 22.04
set -e
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends ca-certificates git make python3-pip ninja-build clang lld g++-mingw-w64-x86-64-posix nsis
pip3 install -q cmake==3.31.10   # Ubuntu's own is older than clap-wrapper takes
ln -sfn 10-posix /usr/lib/gcc/x86_64-w64-mingw32/10   # clang passes over a folder that is not only a number
