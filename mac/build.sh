#!/bin/sh
set -eu
cd "$(dirname "$0")"
app="${1:-$HOME/Applications/Disco Desk.app}"
scratch=$(mktemp -d)
trap 'rm -r "$scratch"' EXIT
clang -O2 -c DeckBridge.c -o "$scratch/bridge.o"
swiftc -import-objc-header DeckBridge.h -parse-as-library -O ./*.swift "$scratch/bridge.o" -o "$scratch/DiscoDesk"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources" "$app/Contents/Library/LaunchAgents"
cp "$scratch/DiscoDesk" "$app/Contents/MacOS/DiscoDesk"
cp Info.plist "$app/Contents/"
cp Deck.icns DeckDark.png "$app/Contents/Resources/"
# Mona Sans (SIL OFL 1.1), registered at launch by Mona.register()
cp Fonts/MonaSans.ttf Fonts/OFL.txt "$app/Contents/Resources/"

# The two background services live in the bundle; `DiscoDesk --register` hands them to macOS
# (SMAppService), which lists them under the one Disco Desk entry in Login Items.
support="$HOME/Library/Application Support/DiscoDesk"
repo="$(cd .. && pwd)"
bin="$app/Contents/MacOS/DiscoDesk"
agent_plist() { # label, log file, extra keys, then program arguments
    label=$1 log=$2 extra=$3
    shift 3
    args=""
    for a in "$@"; do args="$args        <string>$a</string>
"; done
    cat > "$app/Contents/Library/LaunchAgents/$label.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>Label</key><string>$label</string>
    <key>BundleProgram</key><string>Contents/MacOS/DiscoDesk</string>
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
}
host_env='
    <key>EnvironmentVariables</key>
    <dict>
        <key>DYLD_FALLBACK_LIBRARY_PATH</key><string>/opt/homebrew/lib:/usr/local/lib:/usr/lib</string>
        <key>PATH</key><string>/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin</string>
        <key>PYTHONDONTWRITEBYTECODE</key><string>1</string>
    </dict>
    <key>ThrottleInterval</key><integer>5</integer>'
agent_plist de.disco-desk.agent agent.log "" "$bin" --agent
agent_plist de.disco-desk.host host-errors.log "$host_env" "$bin" --host "$support/env/bin/python" "$repo/host/deck.py"

[ -n "${DISCO_SIGNED:-}" ] || codesign --force --sign - "$app"
