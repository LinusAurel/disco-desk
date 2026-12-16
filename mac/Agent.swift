import AppKit
import ApplicationServices
import Foundation

/// Background mode of the app bundle (`DiscoDesk --agent`), started by launchd.
/// It owns everything that brings a window forward, so macOS permissions belong
/// to "Disco Desk" and every request reports what was verifiably on screen.
struct ActivationRequest: Codable {
    var kind: String          // app, terminal, resume, desktop, url, shortcut, probe, minimize, media
    var target: String        // bundle id, tty, URL, shortcut name, session id or media command
    var cwd: String? = nil
    var project: String? = nil
    var expect: String? = nil // bundle id that must end up frontmost
}

struct ActivationResult: Codable {
    var ok: Bool
    var code: String          // ok, ended, automation, accessibility, missing, timeout, failed
    var title: String         // short, fits the deck
    var detail: String        // remedy or verified window
    var front: String = ""
    var window: String = ""
    var ms: Int = 0
    var media: [String: String]? = nil // what Spotify plays, for kind media
}

enum Permissions {
    static var accessibility: Bool { AXIsProcessTrusted() }

    static func promptAccessibility() {
        let key = kAXTrustedCheckOptionPrompt.takeUnretainedValue() as String
        _ = AXIsProcessTrustedWithOptions([key: true] as CFDictionary)
    }

    /// Asks Terminal for its window count; -1743 means the user has not allowed automation.
    static func terminalAutomation(prompt: Bool) -> Int32 {
        guard let terminal = NSRunningApplication.runningApplications(withBundleIdentifier: Terminal.bundle).first else {
            return -600
        }
        var target = AEAddressDesc()
        var pid = terminal.processIdentifier
        AECreateDesc(typeKernelProcessID, &pid, MemoryLayout<pid_t>.size, &target)
        defer { AEDisposeDesc(&target) }
        return AEDeterminePermissionToAutomateTarget(&target, typeWildCard, typeWildCard, prompt)
    }
}

enum Windows {
    /// Front-to-back list of normal windows that are on screen.
    static func onscreen() -> [(pid: pid_t, id: Int, bounds: CGRect)] {
        let raw = CGWindowListCopyWindowInfo([.optionOnScreenOnly, .excludeDesktopElements], kCGNullWindowID) as? [[String: Any]] ?? []
        return raw.compactMap { info in
            guard (info[kCGWindowLayer as String] as? Int) == 0,
                  let pid = info[kCGWindowOwnerPID as String] as? pid_t,
                  let id = info[kCGWindowNumber as String] as? Int,
                  let box = info[kCGWindowBounds as String] as? [String: CGFloat] else { return nil }
            let rect = CGRect(x: box["X"] ?? 0, y: box["Y"] ?? 0, width: box["Width"] ?? 0, height: box["Height"] ?? 0)
            return rect.width >= 200 && rect.height >= 120 ? (pid, id, rect) : nil
        }
    }

    /// Normal windows of a process on any Space, minimized ones included (no titles needed).
    static func anywhere(_ pid: pid_t) -> Int {
        let raw = CGWindowListCopyWindowInfo([.optionAll, .excludeDesktopElements], kCGNullWindowID) as? [[String: Any]] ?? []
        return raw.filter { info in
            guard (info[kCGWindowLayer as String] as? Int) == 0, (info[kCGWindowOwnerPID as String] as? pid_t) == pid,
                  let box = info[kCGWindowBounds as String] as? [String: CGFloat] else { return false }
            return (box["Width"] ?? 0) >= 400 && (box["Height"] ?? 0) >= 300
        }.count
    }

    static func ax(_ pid: pid_t) -> AXUIElement { AXUIElementCreateApplication(pid) }

    static func axWindows(_ pid: pid_t) -> [AXUIElement] {
        var value: CFTypeRef?
        guard AXUIElementCopyAttributeValue(ax(pid), kAXWindowsAttribute as CFString, &value) == .success else { return [] }
        return value as? [AXUIElement] ?? []
    }

    static func string(_ element: AXUIElement, _ attribute: String) -> String? {
        var value: CFTypeRef?
        guard AXUIElementCopyAttributeValue(element, attribute as CFString, &value) == .success else { return nil }
        return value as? String
    }

    static func bool(_ element: AXUIElement, _ attribute: String) -> Bool {
        var value: CFTypeRef?
        guard AXUIElementCopyAttributeValue(element, attribute as CFString, &value) == .success else { return false }
        return (value as? Bool) ?? false
    }

    /// Title of the focused window, only with accessibility access.
    static func focusedTitle(_ pid: pid_t) -> String? {
        guard Permissions.accessibility else { return nil }
        var value: CFTypeRef?
        guard AXUIElementCopyAttributeValue(ax(pid), kAXFocusedWindowAttribute as CFString, &value) == .success,
              let window = value else { return nil }
        return string(window as! AXUIElement, kAXTitleAttribute as String)
    }

    /// Restores the most recent minimized window when the app shows no other window.
    @discardableResult
    static func unminimize(_ pid: pid_t) -> Int {
        guard Permissions.accessibility else { return 0 }
        let windows = axWindows(pid)
        let minimized = { (w: AXUIElement) in bool(w, kAXMinimizedAttribute as String) }
        if windows.contains(where: { !minimized($0) && string($0, kAXSubroleAttribute as String) == kAXStandardWindowSubrole as String }) {
            return 0
        }
        guard let window = windows.first(where: minimized) else { return 0 }
        AXUIElementSetAttributeValue(window, kAXMinimizedAttribute as CFString, kCFBooleanFalse)
        AXUIElementPerformAction(window, kAXRaiseAction as CFString)
        return 1
    }

    /// Assistive activation: honoured by macOS even when a background process asks.
    static func raise(_ pid: pid_t) -> Bool {
        guard Permissions.accessibility else { return false }
        let app = ax(pid)
        let status = AXUIElementSetAttributeValue(app, kAXFrontmostAttribute as CFString, kCFBooleanTrue)
        if let window = axWindows(pid).first(where: { !bool($0, kAXMinimizedAttribute as String) }) {
            AXUIElementSetAttributeValue(window, kAXMainAttribute as CFString, kCFBooleanTrue)
            AXUIElementPerformAction(window, kAXRaiseAction as CFString)
        }
        return status == .success
    }

    static func minimizeAll(_ pid: pid_t) -> Int {
        guard Permissions.accessibility else { return -1 }
        var count = 0
        for window in axWindows(pid) where string(window, kAXSubroleAttribute as String) == kAXStandardWindowSubrole as String {
            if AXUIElementSetAttributeValue(window, kAXMinimizedAttribute as CFString, kCFBooleanTrue) == .success { count += 1 }
        }
        return count
    }
}

private func fourCC(_ s: String) -> UInt32 { s.utf8.reduce(0) { $0 << 8 | UInt32($1) } }

/// The Spotify client on this Mac, read and steered over its AppleScript dictionary.
enum Spotify {
    static let bundle = "com.spotify.client"
    static let commands = ["toggle": "playpause", "next": "next track", "prev": "previous track"]

    // Fields joined by tab; position in ms as an integer so the locale's decimal comma never matters.
    static let nowScript = """
    tell application "Spotify"
        set s to player state as string
        if s is "stopped" then return s
        set t to current track
        return s & tab & (name of t) & tab & (artist of t) & tab & (album of t) & tab & ((duration of t) as integer) & tab & ((round ((player position) * 1000)) as integer) & tab & (artwork url of t) & tab & (id of t)
    end tell
    """

    static var running: Bool {
        !NSRunningApplication.runningApplications(withBundleIdentifier: bundle).isEmpty
    }

    /// now: the playing track; toggle, next, prev: player commands; show: Spotify to the front with a window.
    static func handle(_ command: String) -> ActivationResult {
        // without the app, compiling a tell block would ask where Spotify is
        if NSWorkspace.shared.urlForApplication(withBundleIdentifier: bundle) == nil {
            return ActivationResult(ok: false, code: "missing", title: "Spotify fehlt", detail: "", media: ["state": "missing"])
        }
        if command == "show" { // a tap on the cover: brings back a minimized or closed window, starts Spotify if need be
            let (_, status) = Terminal.run(Terminal.reopenScript, [bundle])
            return status == 0 ? ActivationResult(ok: true, code: "ok", title: command, detail: "") : failure(status)
        }
        if !running {
            return ActivationResult(ok: true, code: "ok", title: "closed", detail: "", media: ["state": "closed"])
        }
        if let verb = commands[command] {
            let (_, status) = Terminal.run("tell application \"Spotify\" to \(verb)")
            return status == 0 ? ActivationResult(ok: true, code: "ok", title: command, detail: "")
                : failure(status)
        }
        guard command == "now" else {
            return ActivationResult(ok: false, code: "failed", title: "Unbekannter Befehl", detail: command)
        }
        let (text, status) = Terminal.run(nowScript)
        guard status == 0, let text else { return failure(status) }
        let keys = ["state", "title", "artist", "album", "duration", "position", "artwork", "id"]
        let values = text.components(separatedBy: "\t")
        var media: [String: String] = [:]
        for (key, value) in zip(keys, values) { media[key] = value }
        return ActivationResult(ok: true, code: "ok", title: media["state"] ?? "", detail: "", media: media)
    }

    private static func failure(_ status: Int) -> ActivationResult {
        // -1743: the user has not allowed Automation for Spotify
        status == -1743
            ? ActivationResult(ok: false, code: "automation", title: "Spotify nicht erlaubt", detail: "Automation › Spotify erlauben")
            : ActivationResult(ok: false, code: "failed", title: "Spotify antwortet nicht", detail: "Fehler \(status)")
    }
}

enum Terminal {
    static let bundle = "com.apple.Terminal"

    static let focusScript = """
    on run argv
        set wanted to item 1 of argv
        tell application "Terminal"
            repeat with w in windows
                repeat with t in tabs of w
                    if tty of t is wanted then
                        if miniaturized of w then set miniaturized of w to false
                        set selected tab of w to t
                        set index of w to 1
                        activate
                        return "ok"
                    end if
                end repeat
            end repeat
        end tell
        return "missing"
    end run
    """

    static let reopenScript = """
    on run argv
        tell application id (item 1 of argv)
            reopen
            activate
        end tell
    end run
    """

    static let stateScript = """
    tell application "Terminal"
        if (count of windows) is 0 then return "|"
        set w to front window
        return (tty of selected tab of w) & "|" & (name of w)
    end tell
    """

    static let resumeScript = """
    on run argv
        tell application "Terminal"
            set t to do script (item 1 of argv)
            delay 0.3
            set w to (first window whose tabs contains t)
            set index of w to 1
            activate
            return tty of t
        end tell
    end run
    """

    static func run(_ source: String, _ args: [String] = []) -> (String?, Int) {
        guard let script = NSAppleScript(source: source) else { return (nil, -1) }
        var error: NSDictionary?
        let result: NSAppleEventDescriptor
        if args.isEmpty {
            result = script.executeAndReturnError(&error)
        } else {
            let list = NSAppleEventDescriptor.list()
            for (i, arg) in args.enumerated() { list.insert(NSAppleEventDescriptor(string: arg), at: i + 1) }
            // The run handler answers the open-application event; a subroutine call named "run" fails with -1708.
            let event = NSAppleEventDescriptor(eventClass: fourCC("aevt"), eventID: fourCC("oapp"),
                                               targetDescriptor: nil, returnID: AEReturnID(kAutoGenerateReturnID), transactionID: AETransactionID(kAnyTransactionID))
            event.setParam(list, forKeyword: keyDirectObject)
            result = script.executeAppleEvent(event, error: &error)
        }
        if let error { return (nil, (error[NSAppleScript.errorNumber] as? Int) ?? -1) }
        return (result.stringValue, 0)
    }
}

final class Activator {
    let started = Date()
    var lastMethod = ""

    private func elapsed(_ since: Date) -> Int { Int(Date().timeIntervalSince(since) * 1000) }

    private func spin(_ seconds: Double) { RunLoop.current.run(until: Date().addingTimeInterval(seconds)) }

    /// The owner of the topmost normal window is what the user actually sees in front.
    private func frontmost() -> NSRunningApplication? {
        if let pid = Windows.onscreen().first?.pid, let app = NSRunningApplication(processIdentifier: pid) { return app }
        return NSWorkspace.shared.frontmostApplication
    }

    /// Polls until `bundle` is frontmost and owns the topmost normal window.
    private func waitFront(_ bundle: String, timeout: Double) -> (Bool, pid_t) {
        let deadline = Date().addingTimeInterval(timeout)
        repeat {
            if let app = frontmost(), app.bundleIdentifier == bundle,
               NSWorkspace.shared.frontmostApplication?.bundleIdentifier == bundle {
                return (true, app.processIdentifier)
            }
            spin(0.04)
        } while Date() < deadline
        return (false, frontmost()?.processIdentifier ?? 0)
    }

    private func name(of bundle: String) -> String {
        guard let url = NSWorkspace.shared.urlForApplication(withBundleIdentifier: bundle) else { return bundle }
        return FileManager.default.displayName(atPath: url.path).replacingOccurrences(of: ".app", with: "")
    }

    static var screenLocked: Bool {
        guard let info = CGSessionCopyCurrentDictionary() as? [String: Any] else { return false }
        return (info["CGSSessionScreenIsLocked"] as? Bool) == true || (info["CGSSessionScreenIsLocked"] as? Int) == 1
    }

    static func validBundle(_ id: String) -> Bool {
        id.range(of: #"^[A-Za-z0-9-]+(\.[A-Za-z0-9-]+)+$"#, options: .regularExpression) != nil && id.count < 120
    }

    static func validURL(_ s: String) -> Bool {
        guard let url = URL(string: s), let scheme = url.scheme?.lowercased() else { return false }
        return ["codex", "claude"].contains(scheme)
    }

    /// Diagnostics only while the bench flag file exists.
    static var debugAllowed: Bool {
        FileManager.default.fileExists(atPath: (AgentServer.socketPath as NSString).deletingLastPathComponent + "/agent-debug")
    }

    func handle(_ request: ActivationRequest) -> ActivationResult {
        let start = Date()
        var result: ActivationResult
        if ["app", "terminal", "resume", "desktop", "url"].contains(request.kind), Self.screenLocked {
            return ActivationResult(ok: false, code: "locked", title: "Mac gesperrt", detail: "Am Mac entsperren")
        }
        let needsBundle = ["app", "minimize", "inspect"].contains(request.kind)
        if needsBundle && !Self.validBundle(request.target) || request.kind == "url" && !Self.validURL(request.target)
            || ["minimize", "inspect"].contains(request.kind) && !Self.debugAllowed {
            return ActivationResult(ok: false, code: "failed", title: "Abgelehnt", detail: "Ziel nicht erlaubt")
        }
        switch request.kind {
        case "app": result = app(request.target, project: request.project, start: start)
        case "terminal": result = terminal(tty: request.target, start: start)
        case "resume": result = resume(session: request.target, cwd: request.cwd ?? NSHomeDirectory(), start: start)
        case "desktop": result = url("claude://code/continue?session=\(request.target)", expect: "com.anthropic.claudefordesktop", start: start)
        case "url": result = url(request.target, expect: request.expect, start: start)
        case "shortcut": result = shortcut(request.target)
        case "probe": result = probe()
        case "media": result = Spotify.handle(request.target)
        case "permissions":
            Permissions.promptAccessibility()
            _ = Permissions.terminalAutomation(prompt: true)
            _ = CGRequestScreenCaptureAccess()
            result = probe()
        case "minimize": result = minimize(request.target)
        case "inspect": result = inspect(request.target)
        default: result = ActivationResult(ok: false, code: "failed", title: "Unbekannte Aktion", detail: request.kind)
        }
        result.ms = elapsed(start)
        if !lastMethod.isEmpty { result.window += result.window.isEmpty ? "via \(lastMethod)" : " (via \(lastMethod))"; lastMethod = "" }
        if result.front.isEmpty { result.front = frontmost()?.bundleIdentifier ?? "" }
        return result
    }

    // MARK: Apps

    func app(_ bundle: String, project: String?, start: Date) -> ActivationResult {
        let label = name(of: bundle)
        guard let url = NSWorkspace.shared.urlForApplication(withBundleIdentifier: bundle) else {
            return ActivationResult(ok: false, code: "missing", title: "\(label) fehlt", detail: "nicht installiert")
        }
        if let running = NSRunningApplication.runningApplications(withBundleIdentifier: bundle).first(where: { !$0.isTerminated }) {
            // Never hand a document to a running app: it could replace an unsaved project.
            running.unhide()
            Windows.unminimize(running.processIdentifier)
            let pid = running.processIdentifier
            var method = "activate"
            // Activation switches to the Space that holds the window; that animation takes up to a second.
            running.activate(options: [.activateAllWindows])
            var (ok, _) = waitFront(bundle, timeout: 1.6)
            if !ok && Windows.raise(pid) {
                method = "ax"
                (ok, _) = waitFront(bundle, timeout: 1.2)
            }
            if !ok {
                // Windowless, or its window sits where activation does not reach (another Space, a
                // Stage Manager set): the reopen event lets the app show or open its main window.
                method = Windows.anywhere(pid) == 0 ? "reopen" : "reopen with windows"
                // Opening a running app through Launch Services sends it the reopen event, as a click
                // in the Dock does; unlike AppleScript this needs no Automation permission for the app.
                let config = NSWorkspace.OpenConfiguration()
                config.activates = true
                NSWorkspace.shared.openApplication(at: url, configuration: config)
                (ok, _) = waitFront(bundle, timeout: 2.5)
            }
            lastMethod = method
            return verdict(ok, bundle: bundle, label: label, pid: running.processIdentifier)
        }
        let config = NSWorkspace.OpenConfiguration()
        config.activates = true
        var documents: [URL] = []
        if let project, FileManager.default.fileExists(atPath: project) { documents = [URL(fileURLWithPath: project)] }
        if documents.isEmpty {
            NSWorkspace.shared.openApplication(at: url, configuration: config)
        } else {
            NSWorkspace.shared.open(documents, withApplicationAt: url, configuration: config)
        }
        let (ok, pid) = waitFront(bundle, timeout: 25)
        var result = verdict(ok, bundle: bundle, label: label, pid: pid)
        if ok, let project = documents.first { result.detail = "gestartet mit \(project.deletingPathExtension().lastPathComponent)" }
        return result
    }

    private func verdict(_ ok: Bool, bundle: String, label: String, pid: pid_t) -> ActivationResult {
        let window = Windows.focusedTitle(pid) ?? ""
        if ok {
            return ActivationResult(ok: true, code: "ok", title: "\(label) vorn", detail: window,
                                    front: bundle, window: window)
        }
        let front = frontmost()?.localizedName ?? "?"
        let hint = Permissions.accessibility ? "\(front) blieb vorn" : "Bedienungshilfen › Disco Desk"
        return ActivationResult(ok: false, code: Permissions.accessibility ? "timeout" : "accessibility",
                                title: "\(label) nicht vorn", detail: hint)
    }

    // MARK: Terminal sessions

    func terminal(tty: String, start: Date) -> ActivationResult {
        guard tty.hasPrefix("/dev/ttys") else {
            return ActivationResult(ok: false, code: "ended", title: "Sitzung beendet", detail: "Tippen setzt fort")
        }
        guard NSRunningApplication.runningApplications(withBundleIdentifier: Terminal.bundle).first != nil else {
            return ActivationResult(ok: false, code: "ended", title: "Terminal geschlossen", detail: "Tippen setzt fort")
        }
        let (status, error) = Terminal.run(Terminal.focusScript, [tty])
        if error == -1743 || error == -10004 {
            return ActivationResult(ok: false, code: "automation", title: "Terminal-Zugriff fehlt",
                                    detail: "Automation › Terminal erlauben")
        }
        if error != 0 { return ActivationResult(ok: false, code: "failed", title: "Terminal-Fehler \(error)", detail: "") }
        if status == "missing" {
            return ActivationResult(ok: false, code: "ended", title: "Tab geschlossen", detail: "Tippen setzt fort")
        }
        return verifyTerminal(tty: tty)
    }

    private func verifyTerminal(tty: String) -> ActivationResult {
        let (ok, _) = waitFront(Terminal.bundle, timeout: 2)
        let (state, _) = Terminal.run(Terminal.stateScript)
        let parts = (state ?? "|").split(separator: "|", maxSplits: 1, omittingEmptySubsequences: false).map(String.init)
        let selected = parts.first ?? ""
        let window = parts.count > 1 ? parts[1] : ""
        if ok && selected == tty {
            return ActivationResult(ok: true, code: "ok", title: "Terminal vorn", detail: "Tab \(tty.replacingOccurrences(of: "/dev/", with: ""))",
                                    front: Terminal.bundle, window: window)
        }
        return ActivationResult(ok: false, code: "timeout", title: "Tab nicht vorn",
                                detail: ok ? "anderer Tab vorn" : "\(frontmost()?.localizedName ?? "?") blieb vorn", window: window)
    }

    func resume(session: String, cwd: String, start: Date) -> ActivationResult {
        guard UUID(uuidString: session) != nil else {
            return ActivationResult(ok: false, code: "failed", title: "Sitzung unbekannt", detail: "")
        }
        let quoted = "'" + cwd.replacingOccurrences(of: "'", with: "'\\''") + "'"
        let command = "cd \(quoted) && claude --resume \(session)"
        let (tty, error) = Terminal.run(Terminal.resumeScript, [command])
        if error == -1743 || error == -10004 {
            return ActivationResult(ok: false, code: "automation", title: "Terminal-Zugriff fehlt",
                                    detail: "Automation › Terminal erlauben")
        }
        guard error == 0, let tty else { return ActivationResult(ok: false, code: "failed", title: "Terminal-Fehler \(error)", detail: "") }
        var result = verifyTerminal(tty: tty)
        if result.ok { result.title = "Fortgesetzt"; result.detail = "neuer Tab \(tty.replacingOccurrences(of: "/dev/", with: ""))" }
        return result
    }

    // MARK: URLs and shortcuts

    func url(_ string: String, expect: String?, start: Date) -> ActivationResult {
        guard let url = URL(string: string), let handler = NSWorkspace.shared.urlForApplication(toOpen: url) else {
            return ActivationResult(ok: false, code: "missing", title: "Kein Ziel", detail: "keine App für den Link")
        }
        let bundle = expect ?? Bundle(url: handler)?.bundleIdentifier ?? ""
        let config = NSWorkspace.OpenConfiguration()
        config.activates = true
        NSWorkspace.shared.open(url, configuration: config)
        let (ok, pid) = waitFront(bundle, timeout: 6)
        var result = verdict(ok, bundle: bundle, label: name(of: bundle), pid: pid)
        if ok && result.window.isEmpty { result.detail = "" }
        return result
    }

    func shortcut(_ name: String) -> ActivationResult {
        let process = Process()
        process.executableURL = URL(fileURLWithPath: "/usr/bin/shortcuts")
        process.arguments = ["run", name]
        process.standardOutput = FileHandle.nullDevice
        process.standardError = FileHandle.nullDevice
        do { try process.run() } catch {
            return ActivationResult(ok: false, code: "failed", title: "Kurzbefehl fehlgeschlagen", detail: error.localizedDescription)
        }
        let deadline = Date().addingTimeInterval(20)
        while process.isRunning && Date() < deadline { spin(0.05) }
        if process.isRunning {
            return ActivationResult(ok: true, code: "ok", title: "Kurzbefehl läuft", detail: name)
        }
        return process.terminationStatus == 0
            ? ActivationResult(ok: true, code: "ok", title: "Kurzbefehl fertig", detail: name)
            : ActivationResult(ok: false, code: "failed", title: "Kurzbefehl fehlgeschlagen", detail: "Status \(process.terminationStatus)")
    }

    // MARK: Diagnostics

    func probe() -> ActivationResult {
        let automation = Permissions.terminalAutomation(prompt: false)
        let detail = "ax=\(Permissions.accessibility ? 1 : 0) terminal=\(automation)"
        return ActivationResult(ok: true, code: "ok", title: "Agent bereit", detail: detail, front: frontmost()?.bundleIdentifier ?? "")
    }

    func inspect(_ bundle: String) -> ActivationResult {
        guard let app = NSRunningApplication.runningApplications(withBundleIdentifier: bundle).first else {
            return ActivationResult(ok: false, code: "missing", title: "läuft nicht", detail: bundle)
        }
        let rows = Windows.axWindows(app.processIdentifier).map { w in
            "\(Windows.string(w, kAXTitleAttribute as String) ?? "-")[\(Windows.string(w, kAXSubroleAttribute as String) ?? "-")] min=\(Windows.bool(w, kAXMinimizedAttribute as String))"
        }
        return ActivationResult(ok: true, code: "ok", title: "hidden=\(app.isHidden)", detail: rows.joined(separator: "; "))
    }

    func minimize(_ bundle: String) -> ActivationResult {
        guard let app = NSRunningApplication.runningApplications(withBundleIdentifier: bundle).first else {
            return ActivationResult(ok: false, code: "missing", title: "läuft nicht", detail: bundle)
        }
        let count = Windows.minimizeAll(app.processIdentifier)
        return ActivationResult(ok: count > 0, code: count < 0 ? "accessibility" : "ok", title: "minimiert", detail: "\(count) Fenster")
    }
}

/// Line-delimited JSON over a user-only Unix socket.
final class AgentServer {
    static var socketPath: String {
        let folder = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("DiscoDesk")
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        return folder.appendingPathComponent("agent.sock").path
    }

    let activator = Activator()

    func run() -> Never {
        _ = NSApplication.shared
        NSApp.setActivationPolicy(.prohibited)
        let path = Self.socketPath
        unlink(path)
        let fd = socket(AF_UNIX, SOCK_STREAM, 0)
        var addr = sockaddr_un()
        addr.sun_family = sa_family_t(AF_UNIX)
        withUnsafeMutableBytes(of: &addr.sun_path) { raw in
            let bytes = Array(path.utf8.prefix(raw.count - 1))
            raw.copyBytes(from: bytes)
            raw[bytes.count] = 0
        }
        let size = socklen_t(MemoryLayout<sockaddr_un>.size)
        guard withUnsafePointer(to: &addr, { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { bind(fd, $0, size) } }) == 0 else {
            FileHandle.standardError.write("bind failed: \(errno)\n".data(using: .utf8)!)
            exit(1)
        }
        chmod(path, 0o600)
        listen(fd, 8)
        Thread.detachNewThread { [self] in
            while true {
                let client = accept(fd, nil, nil)
                if client < 0 { continue }
                if trusted(client) { serve(client) } else { close(client) }
            }
        }
        // The agent shares the app's bundle id, so Finder, Dock and Spotlight send their open
        // request here. Hand it on to a fresh window instance. NSApp installs its own handlers
        // while it finishes launching, so ours go in once the run loop has started.
        DispatchQueue.main.async {
            for id in [AEEventID(kAEOpenApplication), AEEventID(kAEReopenApplication)] {
                NSAppleEventManager.shared().setEventHandler(
                    LaunchForwarder.shared, andSelector: #selector(LaunchForwarder.open(_:reply:)),
                    forEventClass: AEEventClass(kCoreEventClass), andEventID: id)
            }
        }
        log("agent ready ax=\(Permissions.accessibility)")
        NSApp.run()
        exit(0)
    }

    final class LaunchForwarder: NSObject {
        static let shared = LaunchForwarder()
        private var last = Date.distantPast
        private let started = Date()
        @objc func open(_ event: NSAppleEventDescriptor, reply: NSAppleEventDescriptor) {
            let window = NSWorkspace.shared.runningApplications.first {
                $0.bundleIdentifier == Bundle.main.bundleIdentifier && $0.activationPolicy != .prohibited
                    && $0.processIdentifier != getpid() && !$0.isTerminated
            }
            // launchd starting the agent (login, restart) delivers an open event too; that one is no request
            if Date().timeIntervalSince(started) < 3 {
                AgentServer.log("open request at start ignored")
                return
            }
            AgentServer.log("open request -> \(window == nil ? "new window" : "activate")")
            if let window {
                DistributedNotificationCenter.default().postNotificationName(
                    .init("de.disco-desk.show"), object: nil, userInfo: nil, deliverImmediately: true)
                window.activate()
                return
            }
            guard Date().timeIntervalSince(last) > 3 else { return }
            last = Date()
            let config = NSWorkspace.OpenConfiguration()
            config.createsNewApplicationInstance = true
            NSWorkspace.shared.openApplication(at: Bundle.main.bundleURL, configuration: config)
        }
    }

    /// Only this app bundle and the Disco Desk host service may borrow the agent's permissions.
    private func trusted(_ client: Int32) -> Bool {
        var pid: pid_t = 0
        var size = socklen_t(MemoryLayout<pid_t>.size)
        guard getsockopt(client, SOL_LOCAL, LOCAL_PEERPID, &pid, &size) == 0 else { return false }
        var buffer = [CChar](repeating: 0, count: Int(MAXPATHLEN) * 4)
        guard proc_pidpath(pid, &buffer, UInt32(buffer.count)) > 0 else { return false }
        let path = String(cString: buffer)
        let own = Bundle.main.executablePath ?? ""
        let support = (Self.socketPath as NSString).deletingLastPathComponent
        // The host runs on a uv-managed interpreter that its venv links to.
        let uv = NSHomeDirectory() + "/.local/share/uv/python/"
        let allowed = path == own || path.hasPrefix(support + "/env/") || path.hasPrefix(uv)
        if !allowed { log("rejected peer \(path)") }
        return allowed
    }

    private func serve(_ client: Int32) {
        defer { close(client) }
        var timeout = timeval(tv_sec: 2, tv_usec: 0)
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, socklen_t(MemoryLayout<timeval>.size))
        var data = Data()
        var buffer = [UInt8](repeating: 0, count: 4096)
        while !data.contains(10) {
            let n = read(client, &buffer, buffer.count)
            if n <= 0 { return }
            data.append(contentsOf: buffer[0..<n])
            if data.count > 65536 { return }
        }
        let line = data.prefix(upTo: data.firstIndex(of: 10)!)
        let response: ActivationResult
        if let request = try? JSONDecoder().decode(ActivationRequest.self, from: line) {
            // AppKit, Apple Events and AX all run on the main thread, one request at a time.
            response = DispatchQueue.main.sync { activator.handle(request) }
            // the host polls media/now every few seconds; log only what changes something
            if !(request.kind == "media" && request.target == "now" && response.ok) {
                log("\(request.kind) \(request.target.prefix(60)) -> \(response.code) \(response.ms)ms front=\(response.front)")
            }
        } else {
            response = ActivationResult(ok: false, code: "failed", title: "Abgelehnt", detail: "")
        }
        var out = (try? JSONEncoder().encode(response)) ?? Data()
        out.append(10)
        out.withUnsafeBytes { _ = write(client, $0.baseAddress, out.count) }
    }

    private func log(_ text: String) { Self.log(text) }

    static func log(_ text: String) {
        let stamp = ISO8601DateFormatter().string(from: Date())
        FileHandle.standardError.write("\(stamp) \(text)\n".data(using: .utf8)!)
    }
}
