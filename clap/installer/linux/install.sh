#!/bin/sh
# Puts Tonreto Keys where this user's hosts look: ~/.clap and ~/.vst3
set -e
cd "$(dirname "$0")"
mkdir -p "$HOME/.clap" "$HOME/.vst3"
rm -rf "$HOME/.clap/Tonreto Keys.clap" "$HOME/.vst3/Tonreto Keys.vst3"
cp -R "Tonreto Keys.clap" "$HOME/.clap/"
cp -R "Tonreto Keys.vst3" "$HOME/.vst3/"
echo "Tonreto Keys is installed. Open your DAW, and rescan your plugins if it isn't there."
missing=$(ldd "Tonreto Keys.clap" 2>/dev/null | sed -n 's/^[[:space:]]*\(.*\) => not found.*/\1/p')
[ -z "$missing" ] || echo "It needs GTK 3 and WebKitGTK 4.1, and this system is missing:
$missing"
