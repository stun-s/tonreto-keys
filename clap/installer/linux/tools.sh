#!/bin/sh
# Installs what build.sh needs, as root on Ubuntu 22.04
set -e
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq --no-install-recommends ca-certificates git make python3-pip ninja-build clang lld pkg-config libgtk-3-dev libwebkit2gtk-4.1-dev
pip3 install -q cmake==3.31.10   # Ubuntu's own is older than clap-wrapper takes
