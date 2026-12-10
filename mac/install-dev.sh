#!/bin/sh
# Builds the app, signs it with the local identity and restarts the agent.
set -eu
cd "$(dirname "$0")"
keys="$HOME/hq/local/disco-desk/signing"
app="$HOME/Applications/Disco Desk.app"
security unlock-keychain -p "$(cat "$keys/keychain-password")" "$keys/disco-desk.keychain-db"
DISCO_SIGNED=1 ./build.sh "$app"
codesign --force --keychain "$keys/disco-desk.keychain-db" --sign "Disco Desk Local" --identifier de.disco-desk.studio "$app"

# Both launch agents run from the app binary, so Login Items shows one Disco Desk entry.
support="$HOME/Library/Application Support/DiscoDesk"
repo="$(cd .. && pwd)"
bin="$app/Contents/MacOS/DiscoDesk"
write_agent() { # label, log file, extra plist keys, then program arguments
    label=$1 log=$2 extra=$3
    shift 3
    plist="$HOME/Library/LaunchAgents/$label.plist"
    args=""
    for a in "$@"; do args="$args        <string>$a</string>
"; done
    new=$(cat <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key><string>$label</string>
    <key>AssociatedBundleIdentifiers</key>
    <array><string>de.disco-desk.studio</string></array>
    <key>ProgramArguments</key>
    <array>
$args    </array>$extra
    <key>KeepAlive</key><true/>
    <key>RunAtLoad</key><true/>
    <key>ProcessType</key><string>Interactive</string>
    <key>StandardErrorPath</key><string>$support/$log</string>
</dict>
</plist>
PLIST
)
    if [ "$(cat "$plist" 2>/dev/null)" != "$new" ]; then
        printf '%s\n' "$new" > "$plist"
        launchctl bootout "gui/$(id -u)/$label" 2>/dev/null || true
        # bootout returns before launchd has let go of the job
        n=0
        while launchctl print "gui/$(id -u)/$label" >/dev/null 2>&1 && [ $n -lt 50 ]; do sleep 0.2; n=$((n + 1)); done
        launchctl bootstrap "gui/$(id -u)" "$plist"
    else
        launchctl kickstart -k "gui/$(id -u)/$label" 2>/dev/null || true
    fi
}
host_env='
    <key>EnvironmentVariables</key>
    <dict>
        <key>DYLD_FALLBACK_LIBRARY_PATH</key><string>/opt/homebrew/lib:/usr/local/lib:/usr/lib</string>
        <key>PATH</key><string>/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin</string>
        <key>PYTHONDONTWRITEBYTECODE</key><string>1</string>
    </dict>
    <key>ThrottleInterval</key><integer>5</integer>'
write_agent de.disco-desk.agent agent.log "" "$bin" --agent
write_agent de.disco-desk.host host-errors.log "$host_env" "$bin" --host "$support/env/bin/python" "$repo/host/deck.py"
