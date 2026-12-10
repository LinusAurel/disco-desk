#!/bin/sh
set -eu
cd "$(dirname "$0")"
app="${1:-$HOME/Applications/Disco Desk.app}"
scratch=$(mktemp -d)
trap 'rm -r "$scratch"' EXIT
clang -O2 -c DeckBridge.c -o "$scratch/bridge.o"
swiftc -import-objc-header DeckBridge.h -parse-as-library -O ./*.swift "$scratch/bridge.o" -o "$scratch/DiscoDesk"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
cp "$scratch/DiscoDesk" "$app/Contents/MacOS/DiscoDesk"
cp Info.plist "$app/Contents/"
cp Deck.icns DeckDark.png "$app/Contents/Resources/"
# Mona Sans (SIL OFL 1.1), registered at launch by Mona.register()
cp Fonts/MonaSans.ttf Fonts/OFL.txt "$app/Contents/Resources/"
[ -n "${DISCO_SIGNED:-}" ] || codesign --force --sign - "$app"
