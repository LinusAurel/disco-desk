#!/bin/sh
set -eu
cd "$(dirname "$0")"
app="${1:-$HOME/Applications/Disco Desk.app}"
scratch=$(mktemp -d)
trap 'rm -r "$scratch"' EXIT
clang -O2 -c AmbientBridge.c -o "$scratch/ambient.o"
swiftc -import-objc-header AmbientBridge.h -parse-as-library -O DeckApp.swift DeskView.swift Scenes.swift Agent.swift "$scratch/ambient.o" -o "$scratch/DiscoDesk"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
cp "$scratch/DiscoDesk" "$app/Contents/MacOS/DiscoDesk"
cp Info.plist "$app/Contents/"
cp Deck.icns "$app/Contents/Resources/"
[ -n "${DISCO_SIGNED:-}" ] || codesign --force --sign - "$app"

