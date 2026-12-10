import AppKit
import SwiftUI

@main enum Entry {
    static func main() {
        if CommandLine.arguments.contains("--agent") { AgentServer().run() }
        Mona.register()
        if let i = CommandLine.arguments.firstIndex(of: "--snapshot"), CommandLine.arguments.count > i + 1 {
            MainActor.assumeIsolated { Snapshot.run(to: CommandLine.arguments[i + 1]) }
            return
        }
        DiscoDeskApp.main()
    }
}

struct DiscoDeskApp: App {
    @StateObject private var model = DeskModel()
    var body: some Scene {
        WindowGroup("Disco Desk") {
            DeskView(model: model)
                .frame(minWidth: 1040, minHeight: 680)
                .preferredColorScheme(.dark)
        }
        .defaultSize(width: 1120, height: 760)
        .windowResizability(.contentMinSize)
        .windowStyle(.hiddenTitleBar)
    }
}

/// Renders each pane offscreen to PNG at 2x, for reviews without screen access.
/// Variants put the panes into states that are rare in daily use (running block, missing setup, offline).
@MainActor enum Snapshot {
    static func run(to folder: String) {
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

        for (name, model) in shots {
            let view = DeskView(model: model).frame(width: 1120, height: 760).environment(\.colorScheme, .dark)
            let renderer = ImageRenderer(content: view)
            renderer.scale = 2
            guard let image = renderer.cgImage else { continue }
            let rep = NSBitmapImageRep(cgImage: image)
            let url = URL(fileURLWithPath: folder).appendingPathComponent("mac-\(name)@2x.png")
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
