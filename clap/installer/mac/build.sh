#!/bin/sh
# Makes the Mac's installer, build/tonreto-keys-<version>-macos.pkg, of the CLAP, the VST3 and the Audio Unit in build/plugins.
#   make installer-mac
# It puts them in the Library of whoever opens it, so it asks for no password. What an installer puts there isn't marked as a
# download, so once macOS has been told to allow the installer, a host loads the plugins with nothing more to allow.
# It isn't signed. Once there's a Developer ID, the plugins are signed with it before this, and productsign and notarytool come after.
set -e
cd "$(dirname "$0")/../.."
VERSION=$(sed -n 's/^project(.* VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
NAME="Tonreto Keys" OUT=build/tonreto-keys-$VERSION-macos.pkg WORK=build/installer
rm -rf "$WORK" "$OUT"; mkdir -p "$WORK/words"
sed "s/VERSION/$VERSION/" installer/mac/welcome.txt > "$WORK/words/welcome.txt"; cp installer/mac/conclusion.txt "$WORK/words/"

part() {   # part <clap, vst3 or au> <the bundle's ending> <its folder in Audio/Plug-Ins>
  BUNDLE="build/plugins/$NAME.$2"
  [ -d "$BUNDLE" ] || { echo "There's no $BUNDLE: run make first" >&2; exit 1; }
  codesign --verify --strict "$BUNDLE"
  lipo "$BUNDLE/Contents/MacOS/$NAME" -verify_arch arm64 x86_64 || { echo "$BUNDLE isn't for both kinds of Mac" >&2; exit 1; }
  mkdir -p "$WORK/$1"; ditto --norsrc --noextattr "$BUNDLE" "$WORK/$1/$NAME.$2"
  # Left as they are, these would have the installer look for a copy elsewhere on the disk and put it there, and pass over a copy with a later version
  pkgbuild --quiet --analyze --root "$WORK/$1" "$WORK/$1.plist"
  plutil -replace 0.BundleIsRelocatable -bool NO "$WORK/$1.plist"; plutil -replace 0.BundleIsVersionChecked -bool NO "$WORK/$1.plist"
  pkgbuild --quiet --root "$WORK/$1" --component-plist "$WORK/$1.plist" --identifier "com.tonreto.keys.$1" --version "$VERSION" --install-location "/Library/Audio/Plug-Ins/$3" "$WORK/$1.pkg"
}
part clap clap CLAP
part vst3 vst3 VST3
part au component Components

sed "s/VERSION/$VERSION/g" installer/mac/distribution.xml > "$WORK/distribution.xml"
productbuild --quiet --distribution "$WORK/distribution.xml" --resources "$WORK/words" --package-path "$WORK" "$WORK/made.pkg"

# Apple's tools write the name of whoever ran them in the package's index, so it's packed again without
mkdir "$WORK/open"; (cd "$WORK/open" && xar -xf ../made.pkg && xar --distribution --compression none -cf ../clean.pkg Distribution Resources ./*.pkg)
if xar --dump-toc=- -f "$WORK/clean.pkg" | grep -qE "<user>|<uid>|$(id -un)"; then echo "The package's index still says who made it" >&2; exit 1; fi
mv "$WORK/clean.pkg" "$OUT"; rm -rf "$WORK"
echo "$OUT, version $VERSION, $(du -h "$OUT" | cut -f1 | tr -d ' ')"
