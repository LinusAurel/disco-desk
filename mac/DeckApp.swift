import AppKit
import ServiceManagement
import SwiftUI

@main enum Entry {
    static func main() {
        signal(SIGPIPE, SIG_IGN) // a socket peer that hangs up must not kill the process
        if CommandLine.arguments.contains("--agent") { AgentServer().run() }
        if CommandLine.arguments.contains("--register") { exit(Services.register() ? 0 : 1) }
        // --host PROGRAM ARGS: the launch agent starts the Python host through the app, so macOS
        // lists it under Disco Desk in Login Items instead of as a separate entry.
        if let i = CommandLine.arguments.firstIndex(of: "--host"), CommandLine.arguments.count > i + 1 {
            let argv = Array(CommandLine.arguments[(i + 1)...])
            var cargs = argv.map { strdup($0) } + [nil]
            execv(argv[0], &cargs)
            perror("execv")
            exit(1)
        }
        Mona.register()
        if let i = CommandLine.arguments.firstIndex(of: "--snapshot"), CommandLine.arguments.count > i + 1 {
            MainActor.assumeIsolated { Snapshot.run(to: CommandLine.arguments[i + 1]) }
            return
        }
        DiscoDeskApp.main()
    }
}

/// The window helper and the Python host, as launch agents inside the bundle (Contents/Library/LaunchAgents).
enum Services {
    static let plists = ["de.disco-desk.agent.plist", "de.disco-desk.host.plist"]

    /// Registers both with macOS; prints each status. False if one needs approval or failed.
    static func register() -> Bool {
        var ok = true
        for name in plists {
            let service = SMAppService.agent(plistName: name)
            do {
                // re-register so macOS reads the freshly built plist and loads the job now
                if service.status == .enabled { try? service.unregister() }
                try service.register()
            } catch {
                print("\(name): \(error.localizedDescription)")
                ok = false
            }
            let state = ["notRegistered", "enabled", "requiresApproval", "notFound"][min(service.status.rawValue, 3)]
            print("\(name): \(state)")
            if service.status != .enabled { ok = false }
        }
        if !ok { print("Systemeinstellungen > Allgemein > Anmeldeobjekte: Disco Desk erlauben.") }
        return ok
    }
}

/// Where the app shows itself: in the Dock, in the menu bar, or both. Lives in the app's own defaults.
enum Presence: String, CaseIterable {
    case dock, menu, both
    static let key = "presence"
    static var current: Presence { Presence(rawValue: UserDefaults.standard.string(forKey: key) ?? "") ?? .dock }
    var label: String { ["dock": "Dock", "menu": "Menüleiste", "both": "Beides"][rawValue]! }

    /// Without a Dock icon the app is an accessory; its window stays where it is and comes to the front.
    static func apply(_ p: Presence) {
        let policy: NSApplication.ActivationPolicy = p == .menu ? .accessory : .regular
        guard NSApp.activationPolicy() != policy else { return }
        NSApp.setActivationPolicy(policy)
        DispatchQueue.main.async { NSApp.activate(ignoringOtherApps: true) }
    }
}

final class AppDelegate: NSObject, NSApplicationDelegate {
    /// Kept from the first window so the window can come back after it was closed.
    @MainActor static var openMain: OpenWindowAction?
    static let showRequest = Notification.Name("de.disco-desk.show")

    private var appearanceWatch: NSKeyValueObservation?

    /// The Dock icon follows the Mac's dark mode while the app runs; Finder shows the light Deck.icns.
    private func matchIcon() {
        let dark = NSApp.effectiveAppearance.bestMatch(from: [.aqua, .darkAqua]) == .darkAqua
        NSApp.applicationIconImage = dark ? Bundle.main.image(forResource: "DeckDark") : nil
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        matchIcon()
        appearanceWatch = NSApp.observe(\.effectiveAppearance) { [weak self] _, _ in
            DispatchQueue.main.async { self?.matchIcon() }
        }
    }

    func applicationWillFinishLaunching(_ notification: Notification) {
        Presence.apply(.current)
        // also when the change comes from the menu bar icon while no window is open
        NotificationCenter.default.addObserver(forName: UserDefaults.didChangeNotification, object: nil, queue: .main) { _ in
            MainActor.assumeIsolated { Presence.apply(.current) }
        }
        // Finder, Dock and Spotlight reach the background agent first; it asks the open app to show itself.
        DistributedNotificationCenter.default().addObserver(forName: Self.showRequest, object: nil, queue: .main) { _ in
            MainActor.assumeIsolated {
                Self.openMain?(id: "main")
                NSApp.activate(ignoringOtherApps: true)
            }
        }
    }
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { false }
}

private struct KeepOpener: ViewModifier {
    @Environment(\.openWindow) private var openWindow
    func body(content: Content) -> some View { content.onAppear { AppDelegate.openMain = openWindow } }
}

struct DiscoDeskApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var delegate
    @StateObject private var model = DeskModel()
    @AppStorage(Presence.key) private var presence = Presence.dock.rawValue
    var body: some Scene {
        Window("Disco Desk", id: "main") {
            DeskView(model: model)
                .frame(minWidth: 1040, minHeight: 680)
                .modifier(KeepOpener())
        }
        .defaultSize(width: 1120, height: 760)
        .windowResizability(.contentMinSize)
        .windowStyle(.hiddenTitleBar)
        MenuBarExtra("Disco Desk", systemImage: "square.grid.2x2",
                     isInserted: Binding(get: { presence != Presence.dock.rawValue },
                                         set: { if !$0 { presence = Presence.dock.rawValue } })) {
            MenuBarMenu(model: model)
        }
    }
}

struct MenuBarMenu: View {
    @ObservedObject var model: DeskModel
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        Button("Disco Desk öffnen") {
            openWindow(id: "main")
            NSApp.activate(ignoringOtherApps: true)
        }
        .keyboardShortcut("o")
        Divider()
        Button("Fokus 25 min starten") { model.focus("start", minutes: 25) }
        Button("Fokusblock beenden") { model.focus("finish") }
        Divider()
        Button("Disco Desk beenden") { NSApp.terminate(nil) }.keyboardShortcut("q")
    }
}

/// Renders each pane offscreen to PNG at 2x, for reviews without screen access.
/// Variants put the panes into states that are rare in daily use (running block, missing setup, offline).
/// `--look glass|braunDay|braunNight|all` renders in that look (all: each, with a suffix); default is deck.json's.
@MainActor enum Snapshot {
    static func run(to folder: String) {
        let arg = CommandLine.arguments.firstIndex(of: "--look").flatMap { CommandLine.arguments.indices.contains($0 + 1) ? CommandLine.arguments[$0 + 1] : nil }
        let looks: [Look?] = arg == "all" ? [.braunDay, .braunNight, .glass] : [arg.flatMap(Look.init(rawValue:))]
        for look in looks { run(to: folder, look: look, suffix: arg == "all" ? "-" + (look?.file ?? "") : "") }
    }

    private static func run(to folder: String, look: Look?, suffix: String) {
        _ = NSApplication.shared
        try? FileManager.default.createDirectory(atPath: folder, withIntermediateDirectories: true)
        let shortcuts = listShortcuts()
        var permissions: [String: String] = [:]
        if let reply = DeskModel.host(["cmd": "test", "request": ["kind": "probe", "target": ""]], timeout: 5) {
            for part in (reply["detail"] as? String ?? "").split(separator: " ") {
                let kv = part.split(separator: "=", maxSplits: 1)
                if kv.count == 2 { permissions[String(kv[0])] = String(kv[1]) }
            }
        }

        func fresh() -> DeskModel {
            let m = DeskModel(live: false)
            m.snapshot = true
            m.shortcuts = shortcuts
            m.permissions = permissions
            m.status?.updated = Date().timeIntervalSince1970
            switch look {
            case .glass: m.theme = "nachtglas"
            case .braunDay: m.theme = "braun"; m.appearance = "day"
            case .braunNight: m.theme = "braun"; m.appearance = "night"
            case nil: break
            }
            return m
        }

        var shots: [(String, DeskModel)] = []
        for section in Section.allCases {
            let m = fresh()
            m.section = section
            shots.append((section.file, m))
        }
        do {
            let m = fresh()
            m.section = .focus
            m.status?.focus = LiveFocus(state: 1, isBreak: false, total: 1500, left: 852, blocks: 3, minutes: 25,
                                        endsAt: Date().timeIntervalSince1970 + 852, todayMinutes: 131)
            m.status?.dnd = LiveDND(enabled: true, shortcuts: "ok", active: true, lastError: "")
            m.shortcuts = (shortcuts ?? []) + [dndOn, dndOff]
            shots.append(("fokus-laeuft", m))
        }
        do {
            let m = fresh()
            m.section = .focus
            m.dndEnabled = true
            m.shortcuts = (shortcuts ?? []).filter { $0 != dndOn && $0 != dndOff }
            shots.append(("fokus-einrichten", m))
        }
        do {
            let m = fresh()
            m.section = .overview
            m.status?.online = false
            shots.append(("ueberblick-offline", m))
        }
        do {
            let m = fresh()
            m.section = .start
            m.tiles[3] = TileSpec()
            m.selected = 3
            shots.append(("startseite-frei", m))
        }
        do {
            let m = fresh()
            m.section = .health
            m.status?.online = false
            m.permissions = ["ax": "0", "terminal": "-600"]
            m.shortcuts = []
            shots.append(("zustand-probleme", m))
        }
        do {
            let m = fresh()
            m.section = .look
            m.placeQuery = "Frankfurt"
            m.places = [Place(name: "Frankfurt am Main", lat: 50.1109, lon: 8.6821, detail: "Hessen, Deutschland"),
                        Place(name: "Frankfurt (Oder)", lat: 52.3471, lon: 14.5506, detail: "Brandenburg, Deutschland")]
            shots.append(("darstellung-suche", m))
        }
        do {
            // auto, with sun times as the host reports them
            let m = fresh()
            m.section = .look
            if m.theme == "braun" { m.appearance = "auto" }
            m.location = .berlin
            m.status?.appearance = LiveAppearance(theme: m.theme, setting: "auto", sunrise: "08:11", sunset: "15:53",
                                                  location: "Berlin", night: look == .braunNight)
            shots.append(("darstellung-auto", m))
        }

        for (name, model) in shots {
            Palette.use(model.look)
            let view = DeskView(model: model).frame(width: 1120, height: 760).environment(\.colorScheme, model.look.dark ? .dark : .light)
            let renderer = ImageRenderer(content: view)
            renderer.scale = 2
            guard let image = renderer.cgImage else { continue }
            let rep = NSBitmapImageRep(cgImage: image)
            let url = URL(fileURLWithPath: folder).appendingPathComponent("mac-\(name)\(suffix)@2x.png")
            try? rep.representation(using: .png, properties: [:])?.write(to: url)
        }
    }

    private static func listShortcuts() -> [String]? {
        let p = Process(), out = Pipe()
        p.executableURL = URL(fileURLWithPath: "/usr/bin/shortcuts")
        p.arguments = ["list"]
        p.standardOutput = out
        p.standardError = FileHandle.nullDevice
        guard (try? p.run()) != nil else { return nil }
        let data = out.fileHandleForReading.readDataToEndOfFile()
        p.waitUntilExit()
        return String(decoding: data, as: UTF8.self).split(separator: "\n").map(String.init).sorted()
    }
}
