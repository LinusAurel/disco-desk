#!/bin/sh
# Builds the app, signs it with the local identity and restarts the agent.
set -eu
cd "$(dirname "$0")"
keys="$HOME/hq/local/disco-desk/signing"
app="$HOME/Applications/Disco Desk.app"
security unlock-keychain -p "$(cat "$keys/keychain-password")" "$keys/disco-desk.keychain-db"
DISCO_SIGNED=1 ./build.sh "$app"
codesign --force --keychain "$keys/disco-desk.keychain-db" --sign "Disco Desk Local" --identifier de.disco-desk.studio "$app"
launchctl kickstart -k "gui/$(id -u)/de.disco-desk.agent" 2>/dev/null || true
