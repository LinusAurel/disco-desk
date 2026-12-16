#!/bin/sh
# Builds the app, signs it with the local identity, registers its two services and restarts them.
set -eu
cd "$(dirname "$0")"
app="$HOME/Applications/Disco Desk.app"
identity="Disco Desk Local"
# A stable signing identity lets macOS keep the permissions across rebuilds. It may sit in its own
# keychain (disco-desk.keychain-db plus keychain-password in $keys) or in the login keychain.
keys="${DISCO_SIGNING_DIR:-$HOME/Library/Application Support/DiscoDesk/signing}"
DISCO_SIGNED=1 ./build.sh "$app"
if [ -f "$keys/disco-desk.keychain-db" ]; then
    security unlock-keychain -p "$(cat "$keys/keychain-password")" "$keys/disco-desk.keychain-db"
    codesign --force --keychain "$keys/disco-desk.keychain-db" --sign "$identity" --identifier de.disco-desk.studio "$app"
elif security find-identity -v -p codesigning | grep -q "\"$identity\""; then
    codesign --force --sign "$identity" --identifier de.disco-desk.studio "$app"
else
    echo "no \"$identity\" identity; signing ad hoc, macOS will ask for the permissions again after each rebuild" >&2
    codesign --force --sign - --identifier de.disco-desk.studio "$app"
fi

# Earlier installs put the services in ~/Library/LaunchAgents; macOS listed those as separate items.
for label in de.disco-desk.agent de.disco-desk.host; do
    old="$HOME/Library/LaunchAgents/$label.plist"
    [ -f "$old" ] || continue
    launchctl bootout "gui/$(id -u)/$label" 2>/dev/null || true
    n=0
    while launchctl print "gui/$(id -u)/$label" >/dev/null 2>&1 && [ $n -lt 50 ]; do sleep 0.2; n=$((n + 1)); done
    trash "$old"
done

# macOS pins the services to the binary it saw at registration and sometimes still sees the old
# one right after a rebuild; then the jobs fail with EX_CONFIG. Registering again fixes that.
running() { pgrep -f "DiscoDesk --agent" >/dev/null && pgrep -f "host/deck.py" >/dev/null; }
for try in 1 2 3; do
    "$app/Contents/MacOS/DiscoDesk" --register
    n=0
    while ! running && [ $n -lt 20 ]; do sleep 0.5; n=$((n + 1)); done
    running && exit 0
    echo "services not running yet (try $try)"
done
echo "services did not start; see launchctl print gui/$(id -u)/de.disco-desk.host" >&2
exit 1
