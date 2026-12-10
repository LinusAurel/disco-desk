#!/bin/sh
# Builds the app, signs it with the local identity, registers its two services and restarts them.
set -eu
cd "$(dirname "$0")"
keys="$HOME/hq/local/disco-desk/signing"
app="$HOME/Applications/Disco Desk.app"
security unlock-keychain -p "$(cat "$keys/keychain-password")" "$keys/disco-desk.keychain-db"
DISCO_SIGNED=1 ./build.sh "$app"
codesign --force --keychain "$keys/disco-desk.keychain-db" --sign "Disco Desk Local" --identifier de.disco-desk.studio "$app"

# Earlier installs put the services in ~/Library/LaunchAgents; macOS listed those as separate items.
for label in de.disco-desk.agent de.disco-desk.host; do
    old="$HOME/Library/LaunchAgents/$label.plist"
    [ -f "$old" ] || continue
    launchctl bootout "gui/$(id -u)/$label" 2>/dev/null || true
    n=0
    while launchctl print "gui/$(id -u)/$label" >/dev/null 2>&1 && [ $n -lt 50 ]; do sleep 0.2; n=$((n + 1)); done
    trash "$old"
done

"$app/Contents/MacOS/DiscoDesk" --register
for label in de.disco-desk.agent de.disco-desk.host; do
    launchctl kickstart -k "gui/$(id -u)/$label" 2>/dev/null || true
done
