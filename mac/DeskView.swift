import AppKit
import SwiftUI

// MARK: preview, drawn by the firmware's renderer

struct PreviewTile { var title: String; var meta: String; var state: String; var hue: Int; var icon: Int }

private let iconCodes = ["terminal": 0, "desktop": 1, "codex": 2, "app": 3, "shortcut": 4, "url": 5, "empty": 6]

@MainActor func previewTile(_ model: DeskModel, _ i: Int) -> PreviewTile {
    let spec = model.tiles[i]
    if model.isSaved(i), let live = model.status?.tiles, live.indices.contains(i) {
        let t = live[i]
        return PreviewTile(title: t.title, meta: t.meta, state: t.state, hue: t.hue, icon: iconCodes[t.icon] ?? 3)
    }
    let sessions = model.status?.sessions ?? []
    switch spec.kind {
    case "recent":
        let pool = sessions.filter { $0.source == spec.source && $0.state != "ENDED" }
        let rank = ["WAIT": 3, "WORK": 2, "DONE": 1]
        if let s = pool.max(by: { (rank[$0.state] ?? 0) < (rank[$1.state] ?? 0) }) {
            return PreviewTile(title: s.title, meta: s.project, state: s.state, hue: 0, icon: iconCodes[s.icon] ?? 0)
        }
        return PreviewTile(title: spec.source == "codex" ? "Codex" : "Claude", meta: "keine offene Sitzung", state: "IDLE", hue: 255, icon: 3)
    case "session":
        let s = sessions.first { $0.id == spec.session }
        return PreviewTile(title: spec.label.isEmpty ? (s?.title ?? "Sitzung") : spec.label, meta: s?.project ?? "", state: s?.state ?? "ENDED", hue: 1, icon: iconCodes[s?.icon ?? "terminal"] ?? 0)
    case "app":
        let app = NSRunningApplication.runningApplications(withBundleIdentifier: spec.bundle).first
        let name = spec.label.isEmpty ? (app?.localizedName ?? spec.bundle.components(separatedBy: ".").last ?? "App") : spec.label
        return PreviewTile(title: name, meta: app == nil ? "Tippen startet" : "", state: app == nil ? "OFF" : "APP", hue: 255, icon: 3)
    case "shortcut":
        return PreviewTile(title: spec.label.isEmpty ? spec.name : spec.label, meta: "Kurzbefehl", state: "IDLE", hue: 255, icon: 4)
    case "url":
        return PreviewTile(title: spec.label.isEmpty ? "Link" : spec.label, meta: URL(string: spec.url)?.scheme ?? "", state: "IDLE", hue: 255, icon: 5)
    default:
        return PreviewTile(title: "", meta: "", state: "EMPTY", hue: 255, icon: 6)
    }
}

@MainActor func renderDeck(_ model: DeskModel, page: Int, pressed: Int = -1, ms: UInt32 = 100_000,
                           feedback: (Int, Int, String)? = nil) -> CGImage? {
    deck_preview_reset()
    for i in 0..<4 {
        let t = previewTile(model, i)
        deck_preview_tile(Int32(i), t.title, t.meta, t.state, Int32(t.hue), Int32(t.icon))
    }
    let clock = Date().formatted(.dateTime.hour(.twoDigits(amPM: .omitted)).minute(.twoDigits))
    deck_preview_set(Int32(page), model.status?.online == true ? 1 : 0, clock, Int32(model.scene), model.reduceMotion ? 1 : 0, Int32(pressed))
    if let f = model.status?.focus {
        let left = f.state == 1 ? max(0, Int((f.endsAt ?? 0) - Date().timeIntervalSince1970)) : f.left
        deck_preview_focus(Int32(f.state), Int32(f.break), Int32(f.total), Int32(left), Int32(f.minutes), Int32(f.blocks), "")
    } else {
        deck_preview_focus(0, 0, 0, 0, Int32(model.focusMinutes), 0, "")
    }
    if let (i, phase, title) = feedback { deck_preview_feedback(Int32(i), Int32(phase), title, ms &- 300) }
    var buffer = Data(count: 480 * 272 * 4)
    buffer.withUnsafeMutableBytes { deck_preview_render(ms, $0.bindMemory(to: UInt32.self).baseAddress!) }
    guard let provider = CGDataProvider(data: buffer as CFData) else { return nil }
    return CGImage(width: 480, height: 272, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: 480 * 4,
                   space: CGColorSpaceCreateDeviceRGB(),
                   bitmapInfo: [.byteOrder32Little, CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipFirst.rawValue)],
                   provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent)
}

/// The deck at its real pixel size (or doubled), with the board's bezel; tapping a tile selects it.
struct DeckPreview: View {
    @ObservedObject var model: DeskModel
    var page = 0
    var scale: CGFloat = 1
    var selectable = true
    @Environment(\.accessibilityReduceMotion) private var reduce

    var body: some View {
        TimelineView(.animation(minimumInterval: page == 4 && !reduce ? 1.0 / 30 : 1, paused: false)) { tl in
            let ms = UInt32(truncatingIfNeeded: Int64(tl.date.timeIntervalSinceReferenceDate * 1000))
            if let image = renderDeck(model, page: page, ms: ms) {
                Image(decorative: image, scale: 1)
                    .interpolation(.none)
                    .resizable()
                    .frame(width: 480 * scale, height: 272 * scale)
                    .overlay(alignment: .topLeading) {
                        if selectable && page == 0 {
                            let i = model.selected
                            RoundedRectangle(cornerRadius: 14 * scale)
                                .strokeBorder(Ink.amber, lineWidth: 2)
                                .frame(width: 228 * scale, height: 88 * scale)
                                .offset(x: CGFloat(10 + (i % 2) * 232) * scale, y: CGFloat(40 + (i / 2) * 92) * scale)
                                .allowsHitTesting(false)
                        }
                    }
                    .contentShape(Rectangle())
                    .onTapGesture { p in
                        guard selectable, page == 0 else { return }
                        let x = p.x / scale, y = p.y / scale
                        guard y > 36, y < 224 else { return }
                        model.selected = (y < 130 ? 0 : 2) + (x < 240 ? 0 : 1)
                    }
            }
        }
        .padding(14)
        .background(Color.black, in: RoundedRectangle(cornerRadius: 22, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: 22, style: .continuous).strokeBorder(Color.white.opacity(0.08)))
        .accessibilityLabel("Vorschau des Decks")
    }
}

// MARK: shell

enum Section: String, CaseIterable, Identifiable {
    case deck = "Deck", focus = "Fokus", ambient = "Ruhebild", state = "Zustand"
    var id: String { rawValue }
    var icon: String {
        switch self {
        case .deck: "square.grid.2x2"
        case .focus: "timer"
        case .ambient: "sparkles"
        case .state: "dot.radiowaves.left.and.right"
        }
    }
}

struct DeskView: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        HStack(spacing: 0) {
            sidebar
            Divider().overlay(Ink.line)
            scroller {
                Group {
                    switch model.section {
                    case .deck: DeckEditor(model: model)
                    case .focus: FocusPane(model: model)
                    case .ambient: AmbientPane(model: model)
                    case .state: StatePane(model: model)
                    }
                }
                .padding(28)
                .frame(maxWidth: .infinity, alignment: .topLeading)
            }
        }
        .background(Ink.ground)
        .foregroundStyle(Ink.text)
        .font(Ink.font(13))
    }

    @ViewBuilder private func scroller<C: View>(@ViewBuilder _ content: () -> C) -> some View {
        if model.snapshot { content().frame(maxHeight: .infinity, alignment: .top) } else { ScrollView { content() } }
    }

    private var sidebar: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack(spacing: 10) {
                RoundedRectangle(cornerRadius: 7, style: .continuous).fill(Ink.amber).frame(width: 22, height: 22)
                    .overlay(RoundedRectangle(cornerRadius: 3).fill(Ink.ground).frame(width: 10, height: 7))
                Text("Disco Desk").font(Ink.font(15, .semibold))
            }.padding(.bottom, 18)
            ForEach(Array(Section.allCases.enumerated()), id: \.element) { n, s in
                Button { model.section = s } label: {
                    HStack(spacing: 10) {
                        Image(systemName: s.icon).frame(width: 18)
                        Text(s.rawValue)
                        Spacer()
                        Text("⌘\(n + 1)").font(Ink.font(11)).foregroundStyle(Ink.dim)
                    }
                    .padding(.horizontal, 10).padding(.vertical, 8)
                    .background(model.section == s ? Ink.raise : .clear, in: RoundedRectangle(cornerRadius: Ink.small + 2, style: .continuous))
                    .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
                .accessibilityAddTraits(model.section == s ? .isSelected : [])
                .keyboardShortcut(KeyEquivalent(Character("\(n + 1)")), modifiers: .command)
            }
            Spacer()
            SyncBadge(model: model)
        }
        .padding(18)
        .frame(width: 210)
        .background(Ink.panel)
    }
}

struct SyncBadge: View {
    @ObservedObject var model: DeskModel
    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            switch model.sync {
            case .unsaved: Pill(text: "Ungespeichert", color: Ink.amber)
            case .local: Pill(text: "Nur lokal gespeichert", color: Ink.blue)
            case .board: Pill(text: "Auf dem Deck", color: Ink.jade)
            case .offline: Pill(text: "Deck offline", color: Ink.coral)
            }
            Text(detail).font(Ink.font(11)).foregroundStyle(Ink.dim).fixedSize(horizontal: false, vertical: true)
        }
    }
    var detail: String {
        switch model.sync {
        case .unsaved: "⌘S speichert und schickt die Änderung ans Deck."
        case .local: "Lokal gespeichert, wird ans Deck gesendet …"
        case .board: "Das Deck hat diese Einstellung übernommen."
        case .offline: "Lokal gespeichert. Geht ans Deck, sobald es verbunden ist."
        }
    }
}

// MARK: deck editor

struct DeckEditor: View {
    @ObservedObject var model: DeskModel
    private var doubled: Bool { model.doubled }

    var body: some View {
        VStack(alignment: .leading, spacing: 22) {
            header
            HStack(alignment: .top, spacing: 24) {
                VStack(alignment: .leading, spacing: 10) {
                    DeckPreview(model: model, page: 0, scale: doubled ? 2 : 1)
                    HStack {
                        Text(doubled ? "2× vergrößert" : "1:1 – so groß wie auf dem Deck").font(Ink.font(11)).foregroundStyle(Ink.dim)
                        Spacer()
                        Toggle("2×", isOn: $model.doubled).toggleStyle(.switch).controlSize(.mini)
                    }.frame(width: 480 * (doubled ? 2 : 1) + 28)
                }
                if !doubled { inspector.frame(minWidth: 300, maxWidth: 380) }
            }
            if doubled { inspector.frame(maxWidth: 520) }
        }
    }

    private var header: some View {
        HStack(alignment: .firstTextBaseline) {
            VStack(alignment: .leading, spacing: 4) {
                Text("Startseite").font(Ink.font(26, .semibold))
                Text("Vier Plätze, ein Tipp. Wähle einen Platz in der Vorschau.").foregroundStyle(Ink.dim)
            }
            Spacer()
            Button("Verwerfen") { model.revert() }.disabled(!model.dirty).keyboardShortcut(.escape, modifiers: [])
            Button("Speichern") { model.save() }.disabled(!model.dirty).keyboardShortcut("s").buttonStyle(.borderedProminent).tint(Ink.amber)
        }
    }

    private var inspector: some View {
        let i = model.selected
        return VStack(alignment: .leading, spacing: 14) {
            HStack {
                Picker("Platz", selection: $model.selected) {
                    ForEach(0..<4, id: \.self) { Text("Platz \($0 + 1)").tag($0) }
                }
                .pickerStyle(.segmented).labelsHidden().fixedSize()
                Spacer()
                Button { model.move(i, by: -1) } label: { Image(systemName: "arrow.left") }.accessibilityLabel("Nach vorn verschieben")
                    .disabled(i == 0).help("Nach vorn verschieben (⌘←)").keyboardShortcut(.leftArrow, modifiers: .command)
                Button { model.move(i, by: 1) } label: { Image(systemName: "arrow.right") }.accessibilityLabel("Nach hinten verschieben")
                    .disabled(i == 3).help("Nach hinten verschieben (⌘→)").keyboardShortcut(.rightArrow, modifiers: .command)
            }
            Picker("Belegung", selection: assignment(i)) {
                Text("Wichtigste Claude-Sitzung").tag("recent-claude")
                Text("Wichtigste Codex-Sitzung").tag("recent-codex")
                Text("Bestimmte Sitzung").tag("session")
                Text("App").tag("app")
                Text("Kurzbefehl").tag("shortcut")
                Text("Link").tag("url")
                Text("Frei").tag("empty")
            }
            .pickerStyle(.menu)
            detail(i)
            TextField("Eigener Titel (optional)", text: $model.tiles[i].label).textFieldStyle(.roundedBorder)
            if model.tiles[i].kind == "recent" {
                Text("Zeigt die Sitzung, die dich gerade am meisten braucht: wartend vor arbeitend vor fertig.")
                    .font(Ink.font(11)).foregroundStyle(Ink.dim).fixedSize(horizontal: false, vertical: true)
            }
            Divider().overlay(Ink.line)
            HStack {
                Button { model.test(model.tiles[i]) } label: { Label("Am Mac testen", systemImage: "play.fill") }
                    .disabled(model.testing || model.tiles[i].kind == "empty").keyboardShortcut("t")
                if model.testing { ProgressView().controlSize(.small) }
            }
            if !model.testResult.isEmpty {
                HStack(alignment: .top, spacing: 8) {
                    Image(systemName: model.testOK == true ? "checkmark.circle.fill" : model.testOK == false ? "exclamationmark.triangle.fill" : "clock")
                        .foregroundStyle(model.testOK == true ? Ink.jade : model.testOK == false ? Ink.coral : Ink.dim)
                    Text(model.testResult).fixedSize(horizontal: false, vertical: true)
                }.font(Ink.font(12))
            }
        }
        .panel()
    }

    private func assignment(_ i: Int) -> Binding<String> {
        Binding(
            get: { model.tiles[i].kind == "recent" ? "recent-" + model.tiles[i].source : model.tiles[i].kind },
            set: { v in
                if v.hasPrefix("recent-") {
                    model.tiles[i].kind = "recent"
                    model.tiles[i].source = String(v.dropFirst(7))
                } else {
                    model.tiles[i].kind = v
                }
            })
    }

    @ViewBuilder private func detail(_ i: Int) -> some View {
        switch model.tiles[i].kind {
        case "session":
            Picker("Sitzung", selection: $model.tiles[i].session) {
                Text("Wählen …").tag("")
                ForEach(model.status?.sessions ?? []) { s in
                    Text("\(s.title) · \(s.project)").tag(s.id)
                }
            }.pickerStyle(.menu)
        case "app":
            Picker("App", selection: $model.tiles[i].bundle) {
                Text("Wählen …").tag("")
                if !model.tiles[i].bundle.isEmpty && !model.runningApps.contains(where: { $0.0 == model.tiles[i].bundle }) {
                    Text(model.tiles[i].bundle).tag(model.tiles[i].bundle)
                }
                ForEach(model.runningApps, id: \.0) { app in Text(app.1).tag(app.0) }
            }.pickerStyle(.menu)
        case "shortcut":
            Picker("Kurzbefehl", selection: $model.tiles[i].name) {
                Text("Wählen …").tag("")
                ForEach(model.shortcuts, id: \.self) { Text($0).tag($0) }
            }.pickerStyle(.menu)
        case "url":
            TextField("codex://… oder claude://…", text: $model.tiles[i].url).textFieldStyle(.roundedBorder)
        default:
            EmptyView()
        }
    }
}

// MARK: focus

struct FocusPane: View {
    @ObservedObject var model: DeskModel
    var body: some View {
        let f = model.status?.focus
        let state = f?.state ?? 0
        VStack(alignment: .leading, spacing: 22) {
            Text("Fokusblock").font(Ink.font(26, .semibold))
            HStack(alignment: .top, spacing: 24) {
                DeckPreview(model: model, page: 2, selectable: false)
                VStack(alignment: .leading, spacing: 14) {
                    TimelineView(.periodic(from: .now, by: 1)) { _ in
                        let left = state == 1 ? max(0, Int((f?.endsAt ?? 0) - Date().timeIntervalSince1970)) : (f?.left ?? model.focusMinutes * 60)
                        Text(String(format: "%02d:%02d", left / 60, left % 60))
                            .font(Ink.font(64, .light)).monospacedDigit()
                            .foregroundStyle(state == 2 ? Ink.dim : state == 3 ? Ink.jade : Ink.text)
                    }
                    Text(["Bereit", "Läuft", "Pausiert – die Zeit steht", "Geschafft"][min(state, 3)])
                        .foregroundStyle([Ink.dim, Ink.amber, Ink.soft, Ink.jade][min(state, 3)])
                    HStack {
                        switch state {
                        case 1:
                            Button("Pause") { model.focus("pause") }.keyboardShortcut("p")
                            Button("Fertig") { model.focus("finish") }.help("Schließt den Block ab und zählt ihn")
                        case 2:
                            Button("Weiter") { model.focus("resume") }.buttonStyle(.borderedProminent).tint(Ink.amber).keyboardShortcut("p")
                            Button("Fertig") { model.focus("finish") }.help("Schließt den Block ab und zählt ihn")
                        case 3:
                            Button("Neuer Block") { model.focus("start") }.buttonStyle(.borderedProminent).tint(Ink.amber)
                            Button("Kurze Pause · 5 min") { model.focus("break") }
                        default:
                            Button("Start") { model.focus("start") }.buttonStyle(.borderedProminent).tint(Ink.amber).keyboardShortcut(.return, modifiers: .command)
                        }
                    }
                    Text("Das Deck zählt auch ohne Mac weiter. Startet das Deck neu, setzt der Mac den Block mit der richtigen Restzeit fort.")
                        .font(Ink.font(11)).foregroundStyle(Ink.dim).fixedSize(horizontal: false, vertical: true)
                    Divider().overlay(Ink.line)
                    SectionHeading("Blocklänge")
                    Picker("Blocklänge", selection: $model.focusMinutes) {
                        ForEach([15, 25, 45, 50], id: \.self) { Text("\($0) min").tag($0) }
                    }.pickerStyle(.segmented).labelsHidden()
                    if model.dirty { Button("Speichern") { model.save() }.keyboardShortcut("s") }
                    Text("Heute: \(f?.blocks ?? 0) \((f?.blocks ?? 0) == 1 ? "Block" : "Blöcke")").foregroundStyle(Ink.dim)
                }.panel().frame(maxWidth: 380)
            }
        }
    }
}

// MARK: ambient

struct AmbientPane: View {
    @ObservedObject var model: DeskModel
    private let scenes = [(3, "Lichtlinie", "Eine Lichtspur wandert langsam durchs Dunkel."),
                          (0, "Orbit", "Ein Planet mit Ringen und Monden."),
                          (1, "Relief", "Höhenlinien einer ruhigen Landschaft."),
                          (2, "Aurora", "Polarlicht über dem Horizont.")]
    var body: some View {
        VStack(alignment: .leading, spacing: 22) {
            Text("Ruhebild").font(Ink.font(26, .semibold))
            HStack(alignment: .top, spacing: 24) {
                DeckPreview(model: model, page: 4, selectable: false)
                VStack(alignment: .leading, spacing: 10) {
                    ForEach(scenes, id: \.0) { s in
                        Button { model.scene = s.0 } label: {
                            HStack(alignment: .top) {
                                VStack(alignment: .leading, spacing: 2) {
                                    Text(s.1).font(Ink.font(14, .medium))
                                    Text(s.2).font(Ink.font(11)).foregroundStyle(Ink.dim)
                                }
                                Spacer()
                                if model.scene == s.0 { Image(systemName: "checkmark.circle.fill").foregroundStyle(Ink.amber) }
                            }
                            .padding(12)
                            .background(model.scene == s.0 ? Ink.raise : Ink.panel, in: RoundedRectangle(cornerRadius: Ink.medium, style: .continuous))
                            .overlay(RoundedRectangle(cornerRadius: Ink.medium, style: .continuous).strokeBorder(model.scene == s.0 ? Ink.amber.opacity(0.6) : Ink.line))
                            .contentShape(Rectangle())
                        }.buttonStyle(.plain)
                    }
                    Picker("Ruhebild nach", selection: $model.saverSeconds) {
                        Text("30 s").tag(30); Text("1 min").tag(60); Text("2 min").tag(120); Text("5 min").tag(300); Text("Nie").tag(0)
                    }
                    Toggle("Bewegung reduzieren", isOn: $model.reduceMotion)
                    HStack {
                        Button("Speichern") { model.save() }.disabled(!model.dirty).keyboardShortcut("s")
                        Button("Auf dem Deck zeigen") { if model.dirty { model.save() }; model.show(4) }
                    }
                    Text("Auf dem Deck weckt die erste Berührung nur das Display.").font(Ink.font(11)).foregroundStyle(Ink.dim)
                }.frame(maxWidth: 340)
            }
        }
    }
}

// MARK: state

struct StatePane: View {
    @ObservedObject var model: DeskModel
    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            Text("Zustand").font(Ink.font(26, .semibold))
            HStack(alignment: .top, spacing: 16) {
                card("Deck", model.status?.online == true ? "verbunden" : "nicht verbunden",
                     model.status?.board.map { $0.contains("DECK 3") ? "Firmware v3" : $0 } ?? "Kabel und Hostdienst prüfen",
                     model.status?.online == true ? Ink.jade : Ink.coral)
                let s = model.status?.lastSwitch
                card("Letzter Wechsel", s.map { $0.ok ? "\($0.ms ?? 0) ms" : "fehlgeschlagen" } ?? "–",
                     s.map { sw in
                         let what = (sw.ok ? (sw.title ?? "") : "\(sw.title ?? "") – \(sw.detail ?? "")")
                             .replacingOccurrences(of: #"\s*\(via [^)]*\)$"#, with: "", options: .regularExpression)
                         let when = sw.at.map { Date(timeIntervalSince1970: $0).formatted(date: .omitted, time: .shortened) } ?? ""
                         return when.isEmpty ? what : "\(when) · \(what)"
                     } ?? "",
                     s.map { $0.ok ? Ink.jade : Ink.coral } ?? Ink.dim)
            }
            VStack(alignment: .leading, spacing: 10) {
                SectionHeading("Berechtigungen")
                let known = model.permissions.contains("ax=")
                let ax: Bool? = known ? model.permissions.contains("ax=1") : nil
                // -600: Terminal is not running, so macOS cannot answer yet
                let term: Bool? = !known || model.permissions.contains("terminal=-600") ? nil : model.permissions.contains("terminal=0")
                row("Bedienungshilfen", ax, "Ohne sie holt macOS Apps von einem Hintergrunddienst nur manchmal nach vorn.",
                    "x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility")
                row("Automation › Terminal", term, term == nil && known ? "Terminal läuft gerade nicht; macOS fragt beim ersten Tab-Wechsel." : "Nötig, um den richtigen Terminal-Tab auszuwählen.",
                    "x-apple.systempreferences:com.apple.preference.security?Privacy_Automation")
                HStack {
                    Button("Erneut prüfen") { model.checkPermissions() }
                    Button("Berechtigungen anfragen") { model.requestPermissions() }
                }
            }.panel()
        }
    }

    private func card(_ title: String, _ value: String, _ detail: String, _ color: Color) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            SectionHeading(title)
            Text(value).font(Ink.font(22, .medium)).foregroundStyle(color)
            Text(detail).font(Ink.font(12)).foregroundStyle(Ink.dim).lineLimit(2)
        }.frame(maxWidth: .infinity, alignment: .leading).panel()
    }

    private func row(_ name: String, _ ok: Bool?, _ why: String, _ url: String) -> some View {
        HStack(alignment: .top, spacing: 10) {
            Image(systemName: ok == true ? "checkmark.circle.fill" : ok == false ? "exclamationmark.circle.fill" : "questionmark.circle")
                .foregroundStyle(ok == true ? Ink.jade : ok == false ? Ink.amber : Ink.dim)
            VStack(alignment: .leading, spacing: 2) {
                Text(name).font(Ink.font(13, .medium))
                Text(why).font(Ink.font(11)).foregroundStyle(Ink.dim)
            }
            Spacer()
            if ok == false { Button("Öffnen") { NSWorkspace.shared.open(URL(string: url)!) } }
        }
    }
}
