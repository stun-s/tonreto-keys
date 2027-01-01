#!/bin/sh
# Installs tonreto, Tonreto Keys' command-line version, and not the plugin, on a Mac or on Linux, with no admin rights:
#   curl -fsSL https://raw.githubusercontent.com/stun-s/tonreto-keys/main/install-cli.sh | sh
# It gets the latest release's, holds it to the release's checksums, and puts it in ~/.local/bin, or in $TONRETO_BIN.
# TONRETO_VERSION=0.1.2 gets that version.
set -e
RELEASES=${TONRETO_RELEASES:-https://github.com/stun-s/tonreto-keys/releases}
BIN=${TONRETO_BIN:-$HOME/.local/bin}
stop() { echo "tonreto: $1" >&2; exit 1; }

main() {   # all of it in here, so a script that's cut off on its way does nothing
  case "$(uname -s) $(uname -m)" in
    Darwin*) SYSTEM=macos ;;
    "Linux x86_64" | "Linux amd64") SYSTEM=linux-x86_64 ;;
    "Linux aarch64" | "Linux arm64") SYSTEM=linux-arm64 ;;
    MINGW* | MSYS* | CYGWIN*) stop "there's none for Windows itself, but the Linux one runs in WSL. Run this there" ;;
    *) stop "there's none ready-made for $(uname -s) on $(uname -m). On most systems it builds from its source with: make cli" ;;
  esac
  VERSION=${TONRETO_VERSION:-$(curl -fsSLI -o /dev/null -w '%{url_effective}' "$RELEASES/latest" | sed -n 's|.*/tag/v||p')}
  [ -n "$VERSION" ] || stop "there's no release to get at $RELEASES"
  FILE=tonreto-cli-$VERSION-$SYSTEM NEW=$BIN/.tonreto.new
  mkdir -p "$BIN"
  SUMS=$(curl -fsSL "$RELEASES/download/v$VERSION/tonreto-cli-$VERSION-checksums.txt") || stop "version $VERSION has no command-line version"
  curl -fsSL "$RELEASES/download/v$VERSION/$FILE" -o "$NEW" || stop "couldn't download $FILE"
  WANT=$(echo "$SUMS" | sed -n "s/^\([0-9a-f]\{64\}\) [ *]$FILE\$/\1/p")
  HAS=$( (sha256sum "$NEW" 2>/dev/null || shasum -a 256 "$NEW") | cut -d' ' -f1)
  [ -n "$WANT" ] && [ "$WANT" = "$HAS" ] || stop "$FILE isn't what the release says it is, so it wasn't installed"
  chmod 755 "$NEW"
  SAID=$("$NEW" --version) || stop "$FILE doesn't run here, so it wasn't installed"
  mv -f "$NEW" "$BIN/tonreto"
  echo "$SAID's command-line version is installed as $BIN/tonreto"
  echo "The plugin has its own installers, at $RELEASES"
  case ":$PATH:" in
    *":$BIN:"*) echo "Try: tonreto --help" ;;
    *) echo "That folder isn't on your PATH. Add it with: export PATH=\"$BIN:\$PATH\"" ;;
  esac
}
main
