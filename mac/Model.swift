import AppKit
import Foundation
import SwiftUI

/// One start tile as stored in deck.json under "tiles". Unknown keys elsewhere in the file are preserved.
struct TileSpec: Equatable, Identifiable {
    var id = UUID()
    var kind = "empty"        // recent, session, app, shortcut, url, empty
    var source = "claude"     // recent: claude or codex
    var bundle = ""           // app
    var name = ""             // shortcut
    var url = ""
    var session = ""          // session id, e.g. claude:<uuid>
    var label = ""

    init() {}
    init(_ d: [String: Any]) {
        kind = d["kind"] as? String ?? "empty"
        source = d["source"] as? String ?? "claude"
        bundle = d["bundle"] as? String ?? ""
        name = d["name"] as? String ?? ""
        url = d["url"] as? String ?? ""
        session = d["id"] as? String ?? ""
        label = d["label"] as? String ?? ""
    }

    var json: [String: Any] {
        var d: [String: Any] = ["kind": kind]
        switch kind {
        case "recent": d["source"] = source
        case "app": d["bundle"] = bundle
        case "shortcut": d["name"] = name
        case "url": d["url"] = url
        case "session": d["id"] = session
        default: break
        }
        if !label.trimmingCharacters(in: .whitespaces).isEmpty { d["label"] = label.trimmingCharacters(in: .whitespaces) }
        return d
    }

    static func == (a: TileSpec, b: TileSpec) -> Bool {
        NSDictionary(dictionary: a.json).isEqual(to: b.json)
    }
}

struct LiveTile: Decodable { let title: String; let meta: String; let state: String; let hue: Int; let icon: String }
struct LiveSession: Decodable, Identifiable { let id: String; let title: String; let project: String; let state: String; let icon: String; let source: String }
struct LiveFocus: Decodable { let state: Int; let `break`: Int; let total: Int; let left: Int; let blocks: Int; let minutes: Int; let endsAt: Double? }
struct LiveSwitch: Decodable { let ok: Bool; let title: String?; let code: String?; let ms: Int?; let at: Double?; let detail: String? }
struct LiveStatus: Decodable {
    let updated: Double
    let online: Bool
    let board: String?
    let revision: String?
    let synced: String?
    let focus: LiveFocus?
    let lastSwitch: LiveSwitch?
    let tiles: [LiveTile]?
    let sessions: [LiveSession]?
}

enum Sync: Equatable { case unsaved, local, board, offline }

@MainActor final class DeskModel: ObservableObject {
    @Published var tiles: [TileSpec] = Array(repeating: TileSpec(), count: 4)
    @Published var saverSeconds = 120
    @Published var focusMinutes = 25
    @Published var scene = 3
    @Published var reduceMotion = false
    @Published var selected = 0
    @Published var section: Section = .deck
    @Published var doubled = false
    var snapshot = false
    @Published var status: LiveStatus?
    @Published var shortcuts: [String] = []
    @Published var testResult: String = ""
    @Published var testOK: Bool? = nil
    @Published var testing = false
    @Published var permissions = "–"
    @Published var message = ""

    let folder = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        .appendingPathComponent("DiscoDesk")
    private var stored: [String: Any] = [:]
    private var savedTiles: [TileSpec] = []
    private var ticker: Timer?

    init() {
        load()
        refresh()
        ticker = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in
            Task { @MainActor in self?.refresh() }
        }
        loadShortcuts()
        checkPermissions()
    }

    // MARK: settings

    private func load() {
        let url = folder.appendingPathComponent("deck.json")
        stored = (try? JSONSerialization.jsonObject(with: Data(contentsOf: url))) as? [String: Any] ?? [:]
        let list = (stored["tiles"] as? [[String: Any]] ?? []).map(TileSpec.init)
        tiles = list.count == 4 ? list : Array(repeating: TileSpec(), count: 4)
        savedTiles = tiles
        saverSeconds = stored["saverSeconds"] as? Int ?? 120
        focusMinutes = stored["focusMinutes"] as? Int ?? 25
        scene = stored["scene"] as? Int ?? 3
        reduceMotion = stored["reduceMotion"] as? Bool ?? false
    }

    var dirty: Bool {
        tiles != savedTiles || saverSeconds != (stored["saverSeconds"] as? Int ?? 120)
            || focusMinutes != (stored["focusMinutes"] as? Int ?? 25) || scene != (stored["scene"] as? Int ?? 3)
            || reduceMotion != (stored["reduceMotion"] as? Bool ?? false)
    }

    var revision: String { stored["revision"] as? String ?? "" }

    var sync: Sync {
        if dirty { return .unsaved }
        guard let s = status, s.online, Date().timeIntervalSince1970 - s.updated < 10 else { return .offline }
        return s.synced == revision ? .board : .local
    }

    func save() {
        var next = stored
        next["tiles"] = tiles.map(\.json)
        next["saverSeconds"] = saverSeconds
        next["focusMinutes"] = focusMinutes
        next["scene"] = scene
        next["reduceMotion"] = reduceMotion
        next["version"] = 3
        next["revision"] = UUID().uuidString
        do {
            try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
            let data = try JSONSerialization.data(withJSONObject: next, options: [.prettyPrinted, .sortedKeys])
            try data.write(to: folder.appendingPathComponent("deck.json"), options: .atomic)
            stored = next
            savedTiles = tiles
            message = ""
        } catch { message = error.localizedDescription }
    }

    func revert() { load() }

    func isSaved(_ i: Int) -> Bool { savedTiles.indices.contains(i) && savedTiles[i] == tiles[i] }

    func move(_ i: Int, by delta: Int) {
        let j = i + delta
        guard tiles.indices.contains(i), tiles.indices.contains(j) else { return }
        tiles.swapAt(i, j)
        selected = j
    }

    // MARK: live state

    func refresh() {
        let url = folder.appendingPathComponent("status.json")
        if let data = try? Data(contentsOf: url) { status = try? JSONDecoder().decode(LiveStatus.self, from: data) }
    }

    var online: Bool { sync != .offline || (status.map { $0.online && Date().timeIntervalSince1970 - $0.updated < 10 } ?? false) }

    // MARK: host and agent

    nonisolated static func host(_ command: [String: Any], timeout: Int = 40) -> [String: Any]? {
        let path = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
            .appendingPathComponent("DiscoDesk/host.sock").path
        let fd = socket(AF_UNIX, SOCK_STREAM, 0)
        guard fd >= 0 else { return nil }
        defer { close(fd) }
        var tv = timeval(tv_sec: timeout, tv_usec: 0)
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, socklen_t(MemoryLayout<timeval>.size))
        var addr = sockaddr_un()
        addr.sun_family = sa_family_t(AF_UNIX)
        withUnsafeMutableBytes(of: &addr.sun_path) { raw in
            path.utf8CString.withUnsafeBytes { src in raw.copyMemory(from: UnsafeRawBufferPointer(rebasing: src.prefix(raw.count - 1))) }
        }
        let ok = withUnsafePointer(to: &addr) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { connect(fd, $0, socklen_t(MemoryLayout<sockaddr_un>.size)) }
        }
        guard ok == 0, var data = try? JSONSerialization.data(withJSONObject: command) else { return nil }
        data.append(10)
        _ = data.withUnsafeBytes { write(fd, $0.baseAddress, data.count) }
        var reply = Data()
        var buffer = [UInt8](repeating: 0, count: 65536)
        while !reply.contains(10) {
            let n = read(fd, &buffer, buffer.count)
            if n <= 0 { break }
            reply.append(contentsOf: buffer[0..<n])
        }
        return (try? JSONSerialization.jsonObject(with: reply)) as? [String: Any]
    }

    func focus(_ action: String) {
        Task.detached { _ = DeskModel.host(["cmd": "focus", "action": action]) }
    }

    func show(_ page: Int) {
        Task.detached { _ = DeskModel.host(["cmd": "show", "page": page]) }
    }

    func test(_ spec: TileSpec) {
        testing = true
        testOK = nil
        testResult = "Wechsle …"
        let json = spec.json
        Task.detached {
            let reply = DeskModel.host(["cmd": "test_spec", "spec": json])
            await MainActor.run {
                self.testing = false
                guard let reply else {
                    self.testOK = false
                    self.testResult = "Hostdienst nicht erreichbar"
                    return
                }
                let ok = reply["ok"] as? Bool ?? false
                let ms = reply["total"] as? Int ?? reply["ms"] as? Int ?? 0
                let window = (reply["window"] as? String ?? "").replacingOccurrences(of: #"\s*\(via [^)]*\)$"#, with: "", options: .regularExpression)
                self.testOK = ok
                self.testResult = ok
                    ? "Vorn: \(window.isEmpty ? (reply["title"] as? String ?? "") : window) · \(ms) ms"
                    : "\(reply["title"] as? String ?? "Fehlgeschlagen") – \(reply["detail"] as? String ?? "")"
            }
        }
    }

    func checkPermissions() {
        Task.detached {
            let reply = DeskModel.host(["cmd": "test", "request": ["kind": "probe", "target": ""]], timeout: 5)
            let detail = reply?["detail"] as? String ?? ""
            await MainActor.run { self.permissions = detail.isEmpty ? "Agent nicht erreichbar" : detail }
        }
    }

    func requestPermissions() {
        Task.detached { _ = DeskModel.host(["cmd": "test", "request": ["kind": "permissions", "target": ""]]) }
    }

    func loadShortcuts() {
        Task.detached {
            let p = Process(), out = Pipe()
            p.executableURL = URL(fileURLWithPath: "/usr/bin/shortcuts")
            p.arguments = ["list"]
            p.standardOutput = out
            p.standardError = FileHandle.nullDevice
            guard (try? p.run()) != nil else { return }
            let data = out.fileHandleForReading.readDataToEndOfFile()
            p.waitUntilExit()
            let names = String(decoding: data, as: UTF8.self).split(separator: "\n").map(String.init).sorted()
            await MainActor.run { self.shortcuts = names }
        }
    }

    var runningApps: [(String, String)] {
        NSWorkspace.shared.runningApplications
            .filter { $0.activationPolicy == .regular }
            .compactMap { app in app.bundleIdentifier.map { ($0, app.localizedName ?? $0) } }
            .sorted { $0.1.localizedCaseInsensitiveCompare($1.1) == .orderedAscending }
    }
}
