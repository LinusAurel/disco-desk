#!/bin/sh
set -eu
cd "$(dirname "$0")"
app="${1:-$HOME/Applications/Disco Desk.app}"
scratch=$(mktemp -d)
trap 'rm -r "$scratch"' EXIT
clang -O2 -c DeckBridge.c -o "$scratch/bridge.o"
swiftc -import-objc-header DeckBridge.h -parse-as-library -O DeckApp.swift Model.swift Design.swift DeskView.swift Agent.swift "$scratch/bridge.o" -o "$scratch/DiscoDesk"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
cp "$scratch/DiscoDesk" "$app/Contents/MacOS/DiscoDesk"
cp Info.plist "$app/Contents/"
cp Deck.icns "$app/Contents/Resources/"
[ -n "${DISCO_SIGNED:-}" ] || codesign --force --sign - "$app"

