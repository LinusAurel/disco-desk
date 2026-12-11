import AppKit
import MapKit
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
    static func recent(_ source: String) -> TileSpec { var t = TileSpec(); t.kind = "recent"; t.source = source; return t }
    static func session(_ id: String) -> TileSpec { var t = TileSpec(); t.kind = "session"; t.session = id; return t }
    static func app(_ bundle: String, _ name: String) -> TileSpec { var t = TileSpec(); t.kind = "app"; t.bundle = bundle; t.label = name; return t }
    static func shortcut(_ name: String) -> TileSpec { var t = TileSpec(); t.kind = "shortcut"; t.name = name; return t }
    static func link(_ url: String) -> TileSpec { var t = TileSpec(); t.kind = "url"; t.url = url; return t }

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

    /// A drag payload for the start-page editor.
    var dragText: String {
        (try? String(decoding: JSONSerialization.data(withJSONObject: json), as: UTF8.self)) ?? ""
    }
    static func fromDrag(_ s: String) -> TileSpec? {
        guard let d = (try? JSONSerialization.jsonObject(with: Data(s.utf8))) as? [String: Any], d["kind"] != nil else { return nil }
        return TileSpec(d)
    }
}

/// The place whose sunrise and sunset switch Braun between day and night; stored in deck.json under "location".
struct Place: Equatable, Identifiable {
    var name: String
    var lat: Double
    var lon: Double
    var detail = ""     // region and country, shown in search results only
    var id: String { "\(name)|\(lat)|\(lon)" }

    static let berlin = Place(name: "Berlin", lat: 52.52, lon: 13.405)

    init(name: String, lat: Double, lon: Double, detail: String = "") {
        self.name = name; self.lat = lat; self.lon = lon; self.detail = detail
    }
    init?(_ d: [String: Any]?) {
        guard let d, let name = d["name"] as? String, let lat = (d["lat"] as? NSNumber)?.doubleValue,
              let lon = (d["lon"] as? NSNumber)?.doubleValue else { return nil }
        self.init(name: name, lat: lat, lon: lon)
    }
    var json: [String: Any] { ["name": name, "lat": (lat * 1e4).rounded() / 1e4, "lon": (lon * 1e4).rounded() / 1e4] }
    static func == (a: Place, b: Place) -> Bool { a.name == b.name && a.lat == b.lat && a.lon == b.lon }

    /// "52,52° N · 13,41° O"
    var coordinates: String {
        let f = FloatingPointFormatStyle<Double>.number.precision(.fractionLength(2))
        return "\(abs(lat).formatted(f))° \(lat >= 0 ? "N" : "S") · \(abs(lon).formatted(f))° \(lon >= 0 ? "O" : "W")"
    }
}

// MARK: live state from status.json, parsed defensively: the host adds keys over time

struct LiveTile { var title = "", meta = "", state = "IDLE", hue = 255, icon = "app" }
struct LiveSession: Identifiable { var id = "", title = "", project = "", state = "IDLE", icon = "terminal", source = "claude" }
struct LiveFocus {
    var state = 0, isBreak = false, total = 0, left = 0, blocks = 0, minutes = 25
    var endsAt: Double?
    var todayMinutes: Int?
}
struct LiveSwitch { var ok = false, title = "", code = "", detail = "", ms = 0; var at: Double? }
struct LiveDND {
    var enabled = true
    var shortcuts = ""      // "ok" or "missing"
    var active = false
    var lastError = ""
}

/// What the host derived for the look: the effective night and today's sun times.
struct LiveAppearance {
    var theme = "", setting = "", sunrise = "", sunset = "", location = ""
    var night: Bool?
}

struct LiveStatus {
    var updated: Double = 0
    var online = false
    var board = ""
    var revision = ""
    var synced = ""
    var focus: LiveFocus?
    var lastSwitch: LiveSwitch?
    var tiles: [LiveTile] = []
    var sessions: [LiveSession] = []
    var dnd: LiveDND?
    var appearance: LiveAppearance?

    init() {}
    init(_ d: [String: Any]) {
        func num(_ v: Any?) -> Double? { (v as? NSNumber)?.doubleValue }
        func int(_ v: Any?, _ fallback: Int = 0) -> Int { num(v).map { Int($0) } ?? fallback }
        func str(_ v: Any?) -> String { v as? String ?? "" }
        updated = num(d["updated"]) ?? 0
        online = d["online"] as? Bool ?? false
        board = str(d["board"])
        revision = str(d["revision"])
        synced = str(d["synced"])
        if let f = d["focus"] as? [String: Any] {
            focus = LiveFocus(state: int(f["state"]), isBreak: int(f["break"]) != 0, total: int(f["total"]), left: int(f["left"]),
                              blocks: int(f["blocks"]), minutes: int(f["minutes"], 25), endsAt: num(f["endsAt"]),
                              todayMinutes: num(f["todayMinutes"] ?? f["today"]).map { Int($0) })
        }
        if let s = d["lastSwitch"] as? [String: Any] {
            lastSwitch = LiveSwitch(ok: s["ok"] as? Bool ?? false, title: str(s["title"]), code: str(s["code"]), detail: str(s["detail"]),
                                    ms: int(s["ms"]), at: num(s["at"]))
        }
        tiles = (d["tiles"] as? [[String: Any]] ?? []).map {
            LiveTile(title: str($0["title"]), meta: str($0["meta"]), state: str($0["state"]), hue: int($0["hue"], 255), icon: str($0["icon"]))
        }
        sessions = (d["sessions"] as? [[String: Any]] ?? []).map {
            LiveSession(id: str($0["id"]), title: str($0["title"]), project: str($0["project"]), state: str($0["state"]),
                        icon: str($0["icon"]), source: str($0["source"]))
        }
        if let n = d["dnd"] as? [String: Any] {
            dnd = LiveDND(enabled: n["enabled"] as? Bool ?? true, shortcuts: str(n["shortcuts"]), active: n["active"] as? Bool ?? false,
                          lastError: str(n["last_error"] ?? n["lastError"]))
        }
        if let a = d["appearance"] as? [String: Any] {
            appearance = LiveAppearance(theme: str(a["theme"]), setting: str(a["setting"]), sunrise: str(a["sunrise"]),
                                        sunset: str(a["sunset"]), location: str(a["location"]), night: a["night"] as? Bool)
        }
    }

    /// "DECK 3 LCD=…" → "3"
    var firmware: String? {
        guard let r = board.range(of: #"DECK\s+(\S+)"#, options: .regularExpression) else { return nil }
        return String(board[r].split(separator: " ").last ?? "")
    }
}

enum Sync: Equatable { case saving, board, pending, offline }

enum Section: String, CaseIterable, Identifiable {
    case overview = "Überblick", start = "Startseite", focus = "Fokus", clock = "Uhr", health = "Zustand", look = "Darstellung"
    var id: String { rawValue }
    var icon: String {
        switch self {
        case .overview: "sparkle"
        case .start: "square.grid.2x2"
        case .focus: "circle.dashed"
        case .clock: "moon.stars"
        case .health: "stethoscope"
        case .look: "circle.lefthalf.filled"
        }
    }
    var file: String {
        switch self {
        case .overview: "ueberblick"
        case .start: "startseite"
        case .focus: "fokus"
        case .clock: "uhr"
        case .health: "zustand"
        case .look: "darstellung"
        }
    }
}

/// Deck pages as the Mac names them; DeckBridge maps them to the firmware's enum.
enum DeckPage: Int, CaseIterable {
    case start = 0, sessions = 1, focus = 2, clock = 3
    var name: String { ["Start", "Sitzungen", "Fokus", "Uhr"][rawValue] }
}

let sceneNames = ["Orbit", "Relief", "Aurora", "Lichtlinie", "Sternbahnen", "Gezeiten", "Dämmerung", "Pendel", "Glut", "Regenglas"]
/// Braun clock faces, in the firmware's order (BRAUN_FACES).
let faceNames = ["Zeiger", "Ziffern"]
let focusLengths = [15, 25, 50, 90]
/// Today's focus time as the deck writes it: "25" "min" or "1 h 05" "".
func focusToday(_ minutes: Int) -> (value: String, unit: String) {
    minutes >= 60 ? ("\(minutes / 60) h \(String(format: "%02d", minutes % 60))", "") : ("\(minutes)", "min")
}

let dndOn = "Disco Desk Fokus an"
let dndOff = "Disco Desk Fokus aus"

@MainActor final class DeskModel: ObservableObject {
    @Published var tiles: [TileSpec] = Array(repeating: TileSpec(), count: 4)
    @Published var saverSeconds = 120
    @Published var scene = 3
    @Published var reduceMotion = false
    @Published var dndEnabled = true
    @Published var theme = "braun"          // "braun" or "nachtglas"
    @Published var appearance = "auto"      // "auto", "day" or "night"
    @Published var face = 0                 // Braun clock face
    @Published var location = Place.berlin
    @Published var selected = 0 { didSet { if selected != oldValue { testResult = "" } } }
    @Published var section: Section = .overview
    @Published var previewPage: DeckPage = .start
    @Published var status: LiveStatus?
    @Published var shortcuts: [String]? = nil
    @Published var testResult = ""
    @Published var testOK: Bool? = nil
    @Published var testing = false
    @Published var permissions: [String: String]? = nil   // nil: not asked yet
    @Published var hostReachable: Bool? = nil
    @Published var message = ""
    @Published var canUndo = false
    // view state that would be @State, which plain swiftc cannot expand without the SwiftUI macro plugin
    @Published var query = ""
    @Published var link = ""
    @Published var dropTarget: Int? = nil
    @Published var hovered: String? = nil
    @Published var placeQuery = ""
    @Published var places: [Place] = []
    @Published var placeSearching = false
    @Published var placeMessage = ""
    var snapshot = false

    let folder = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
        .appendingPathComponent("DiscoDesk")
    private var stored: [String: Any] = [:]
    private var storedStamp: Date?
    private var savedAt: Date?
    private var history: [Undoable] = []
    private var geocoding: MKGeocodingRequest?
    private var ticker: Timer?
    private var labelSave: DispatchWorkItem?

    init(live: Bool = true) {
        load()
        refresh()
        guard live else { return }
        ticker = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in
            Task { @MainActor in self?.tick() }
        }
        loadShortcuts()
        checkPermissions()
    }

    // MARK: settings, saved as soon as they change

    private var deckURL: URL { folder.appendingPathComponent("deck.json") }

    /// Set while deck.json exists but cannot be read; saving then waits so the file is not overwritten.
    private var unreadable = false

    private func load() {
        storedStamp = (try? FileManager.default.attributesOfItem(atPath: deckURL.path))?[.modificationDate] as? Date
        if FileManager.default.fileExists(atPath: deckURL.path) {
            guard let data = try? Data(contentsOf: deckURL),
                  let parsed = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any] else {
                unreadable = true
                message = "deck.json nicht lesbar · Speichern angehalten"
                return
            }
            stored = parsed
        } else {
            stored = [:]
        }
        if unreadable { unreadable = false; message = "" }
        let list = (stored["tiles"] as? [[String: Any]] ?? []).map(TileSpec.init)
        tiles = list.count == 4 ? list : [.recent("claude"), .recent("codex"), TileSpec(), TileSpec()]
        saverSeconds = stored["saverSeconds"] as? Int ?? 120
        scene = stored["scene"] as? Int ?? 3
        reduceMotion = stored["reduceMotion"] as? Bool ?? false
        dndEnabled = stored["focusDnd"] as? Bool ?? true
        theme = stored["theme"] as? String == "nachtglas" ? "nachtglas" : "braun"
        let look = stored["appearance"] as? String ?? "auto"
        appearance = ["auto", "day", "night"].contains(look) ? look : "auto"
        face = min(max(stored["face"] as? Int ?? 0, 0), faceNames.count - 1)
        location = Place(stored["location"] as? [String: Any]) ?? .berlin
    }

    /// The deck can change the scene by swiping; the host writes that back into deck.json.
    private func reloadIfChanged() {
        let stamp = (try? FileManager.default.attributesOfItem(atPath: deckURL.path))?[.modificationDate] as? Date
        guard let stamp, stamp != storedStamp else { return }
        let selected = self.selected
        load()
        self.selected = selected
    }

    var revision: String { stored["revision"] as? String ?? "" }

    func save() {
        var next = stored
        next["tiles"] = tiles.map(\.json)
        next["saverSeconds"] = saverSeconds
        next["scene"] = scene
        next["reduceMotion"] = reduceMotion
        next["focusDnd"] = dndEnabled
        next["theme"] = theme
        next["appearance"] = appearance
        next["face"] = face
        next["location"] = location.json
        next["version"] = 3
        guard !NSDictionary(dictionary: next).isEqual(to: stored) else { return }
        next["revision"] = UUID().uuidString
        guard !snapshot else { stored = next; return }
        guard !unreadable else { return }
        do {
            try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
            let data = try JSONSerialization.data(withJSONObject: next, options: [.prettyPrinted, .sortedKeys])
            try data.write(to: deckURL, options: .atomic)
            stored = next
            storedStamp = (try? FileManager.default.attributesOfItem(atPath: deckURL.path))?[.modificationDate] as? Date
            savedAt = Date()
            message = ""
        } catch { message = "Nicht gespeichert: \(error.localizedDescription)" }
    }

    var sync: Sync {
        guard linked else { return .offline }
        if let savedAt, Date().timeIntervalSince(savedAt) < 1.2 { return .saving }
        return status?.synced == revision ? .board : .pending
    }

    // MARK: undo, shared by the start tiles and the look

    /// The settings ⌘Z restores.
    private struct Undoable {
        var tiles: [TileSpec], theme: String, appearance: String, location: Place
    }

    private func remember() {
        history.append(Undoable(tiles: tiles, theme: theme, appearance: appearance, location: location))
        if history.count > 30 { history.removeFirst() }
        canUndo = true
    }

    func assign(_ spec: TileSpec, to i: Int) {
        guard tiles.indices.contains(i), tiles[i] != spec else { return }
        remember()
        var spec = spec
        spec.id = tiles[i].id
        tiles[i] = spec
        testResult = ""
        save()
    }

    func swap(_ i: Int, _ j: Int) {
        guard tiles.indices.contains(i), tiles.indices.contains(j), i != j else { return }
        remember()
        tiles.swapAt(i, j)
        if selected == i { selected = j } else if selected == j { selected = i }
        save()
    }

    func clear(_ i: Int) { assign(TileSpec(), to: i) }

    func undo() {
        guard let last = history.popLast() else { return }
        tiles = last.tiles
        theme = last.theme
        appearance = last.appearance
        location = last.location
        canUndo = !history.isEmpty
        save()
    }

    /// Label edits save after a short pause, not per keystroke.
    func labelChanged() {
        labelSave?.cancel()
        let work = DispatchWorkItem { [weak self] in Task { @MainActor in self?.save() } }
        labelSave = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.8, execute: work)
    }

    func setScene(_ n: Int) { scene = n; save() }
    func setSaver(_ s: Int) { saverSeconds = s; save() }
    func setReduceMotion(_ on: Bool) { reduceMotion = on; save() }
    func setDnd(_ on: Bool) { dndEnabled = on; save() }

    // MARK: look

    func setTheme(_ t: String) { guard t != theme else { return }; remember(); theme = t; save() }
    func setAppearance(_ a: String) { guard a != appearance else { return }; remember(); appearance = a; save() }
    func setFace(_ n: Int) { face = n; save() }
    func setLocation(_ p: Place) {
        guard p != location else { return }
        remember()
        location = Place(name: p.name, lat: p.lat, lon: p.lon)
        places = []
        placeQuery = ""
        save()
    }

    /// Forward geocoding through MapKit (CLGeocoder is deprecated since macOS 26): it needs no location
    /// permission and never asks for the Mac's position.
    func searchPlaces() {
        let q = placeQuery.trimmingCharacters(in: .whitespaces)
        geocoding?.cancel()
        guard !q.isEmpty, let request = MKGeocodingRequest(addressString: q) else { places = []; placeMessage = ""; return }
        request.preferredLocale = Locale(identifier: "de_DE")
        geocoding = request
        placeSearching = true
        placeMessage = ""
        request.getMapItems { items, _ in
            MainActor.assumeIsolated {
                guard self.geocoding === request else { return }
                self.placeSearching = false
                self.places = (items ?? []).map { item in
                    let r = item.addressRepresentations
                    let name = r?.cityName ?? item.name ?? q
                    let detail = [r?.regionName].compactMap { $0 }.filter { $0 != name }.joined(separator: ", ")
                    let c = item.location.coordinate
                    return Place(name: name, lat: c.latitude, lon: c.longitude, detail: detail)
                }
                self.placeMessage = self.places.isEmpty ? "Kein Ort gefunden" : ""
            }
        }
    }

    /// The deck's look as the firmware numbers it: 0 nachtglas, 1 braun.
    var deckTheme: Int { theme == "nachtglas" ? 0 : 1 }

    /// Night right now: fixed by the setting, in auto from the host's sun times; until the host has
    /// computed them, the Mac's own light or dark appearance stands in.
    var night: Bool {
        switch appearance {
        case "day": return false
        case "night": return true
        default:
            if let a = status?.appearance, a.setting == "auto", let n = a.night { return n }
            return UserDefaults.standard.string(forKey: "AppleInterfaceStyle") == "Dark"
        }
    }

    var look: Look { theme == "nachtglas" ? .glass : night ? .braunNight : .braunDay }

    // MARK: live state

    private func tick() {
        refresh()
        reloadIfChanged()
    }

    func refresh() {
        guard !snapshot || status == nil else { return }
        let url = folder.appendingPathComponent("status.json")
        if let data = try? Data(contentsOf: url), let d = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any] {
            status = LiveStatus(d)
        }
    }

    /// The host wrote status recently.
    var hostAlive: Bool {
        guard let s = status else { return false }
        return snapshot || Date().timeIntervalSince1970 - s.updated < 10
    }
    var linked: Bool { hostAlive && status?.online == true }

    var sessions: [LiveSession] { (status?.sessions ?? []).filter { $0.state != "ENDED" } }
    var waiting: [LiveSession] { sessions.filter { $0.state == "WAIT" } }

    /// Shortcuts for Nicht stören: "ok", "missing" or nil while unknown.
    var dndShortcuts: String? {
        if let list = shortcuts { return list.contains(dndOn) && list.contains(dndOff) ? "ok" : "missing" }
        let s = status?.dnd?.shortcuts ?? ""
        return s.isEmpty ? nil : s
    }
    var missingShortcuts: [String] {
        guard let list = shortcuts else { return status?.dnd?.shortcuts == "missing" ? [dndOn, dndOff] : [] }
        return [dndOn, dndOff].filter { !list.contains($0) }
    }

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

    func focus(_ action: String, minutes: Int? = nil) {
        var cmd: [String: Any] = ["cmd": "focus", "action": action]
        if let minutes { cmd["minutes"] = minutes }
        Task.detached { _ = DeskModel.host(cmd) }
    }

    func show(_ page: DeckPage) {
        let id = Int(deck_preview_page(Int32(page.rawValue)))
        Task.detached { _ = DeskModel.host(["cmd": "show", "page": id]) }
    }

    /// Switches the Mac exactly as a tap on the deck would.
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
                    self.testResult = "Hostdienst antwortet nicht"
                    return
                }
                let ok = reply["ok"] as? Bool ?? false
                let ms = reply["total"] as? Int ?? reply["ms"] as? Int ?? 0
                let window = (reply["window"] as? String ?? "").replacingOccurrences(of: #"\s*\(via [^)]*\)$"#, with: "", options: .regularExpression)
                self.testOK = ok
                self.testResult = ok
                    ? "Vorn: \(window.isEmpty ? (reply["title"] as? String ?? "") : window) · \(ms) ms"
                    : [reply["title"] as? String ?? "Fehlgeschlagen", reply["detail"] as? String ?? ""].filter { !$0.isEmpty }.joined(separator: " – ")
            }
        }
    }

    func checkPermissions() {
        Task.detached {
            let reply = DeskModel.host(["cmd": "test", "request": ["kind": "probe", "target": ""]], timeout: 5)
            let detail = reply?["detail"] as? String ?? ""
            var found: [String: String] = [:]
            for part in detail.split(whereSeparator: { $0 == " " || $0 == "," }) {
                let kv = part.split(separator: "=", maxSplits: 1)
                if kv.count == 2 { found[String(kv[0])] = String(kv[1]) }
            }
            let result = found
            await MainActor.run {
                self.hostReachable = reply != nil
                self.permissions = result
            }
        }
    }

    func requestPermissions() {
        Task.detached {
            _ = DeskModel.host(["cmd": "test", "request": ["kind": "permissions", "target": ""]])
            await MainActor.run { self.checkPermissions() }
        }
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
            let names = String(decoding: data, as: UTF8.self).split(separator: "\n").map(String.init)
                .sorted { $0.localizedCaseInsensitiveCompare($1) == .orderedAscending }
            await MainActor.run { self.shortcuts = names }
        }
    }

    /// Restarts one of the launch agents; the fix for a silent host or helper.
    func restart(_ label: String) {
        Task.detached {
            let p = Process()
            p.executableURL = URL(fileURLWithPath: "/bin/launchctl")
            p.arguments = ["kickstart", "-k", "gui/\(getuid())/\(label)"]
            try? p.run()
            p.waitUntilExit()
            try? await Task.sleep(nanoseconds: 2_000_000_000)
            await MainActor.run { self.checkPermissions() }
        }
    }

    func openShortcuts() {
        NSWorkspace.shared.open(URL(fileURLWithPath: "/System/Applications/Shortcuts.app"))
    }

    func openSettings(_ pane: String) {
        if let url = URL(string: "x-apple.systempreferences:com.apple.preference.security?\(pane)") { NSWorkspace.shared.open(url) }
    }

    var apps: [(bundle: String, name: String)] {
        var seen = Set<String>()
        var list: [(String, String)] = []
        for app in NSWorkspace.shared.runningApplications where app.activationPolicy == .regular {
            guard let id = app.bundleIdentifier, id != Bundle.main.bundleIdentifier, seen.insert(id).inserted else { continue }
            list.append((id, app.localizedName ?? id))
        }
        return list.sorted { $0.1.localizedCaseInsensitiveCompare($1.1) == .orderedAscending }
    }

    func chooseApp(for i: Int) {
        let panel = NSOpenPanel()
        panel.allowedContentTypes = [.application]
        panel.directoryURL = URL(fileURLWithPath: "/Applications")
        panel.prompt = "Auf Platz \(i + 1) legen"
        guard panel.runModal() == .OK, let url = panel.url, let bundle = Bundle(url: url), let id = bundle.bundleIdentifier else { return }
        let name = FileManager.default.displayName(atPath: url.path).replacingOccurrences(of: ".app", with: "")
        assign(.app(id, name), to: i)
    }
}
