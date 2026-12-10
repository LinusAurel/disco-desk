import AppKit
import SwiftUI

// MARK: preview, drawn by the firmware's renderer

struct PreviewTile { var title: String; var meta: String; var state: String; var hue: Int; var icon: Int }

let iconCodes = ["terminal": 0, "desktop": 1, "codex": 2, "app": 3, "shortcut": 4, "url": 5, "empty": 6]

/// What a start tile shows: the host's live version once saved, otherwise a local guess.
@MainActor func previewTile(_ model: DeskModel, _ i: Int) -> PreviewTile {
    let spec = model.tiles[i]
    if model.status?.synced == model.revision, let live = model.status?.tiles, live.indices.contains(i) {
        let t = live[i]
        return PreviewTile(title: t.title, meta: t.meta, state: t.state, hue: t.hue, icon: iconCodes[t.icon] ?? 3)
    }
    let sessions = model.sessions
    switch spec.kind {
    case "recent":
        let pool = sessions.filter { $0.source == spec.source }
        let rank = ["WAIT": 3, "WORK": 2, "DONE": 1]
        if let s = pool.max(by: { (rank[$0.state] ?? 0) < (rank[$1.state] ?? 0) }) {
            return PreviewTile(title: spec.label.isEmpty ? s.title : spec.label, meta: s.project, state: s.state, hue: 0, icon: iconCodes[s.icon] ?? 0)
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
        return PreviewTile(title: spec.label.isEmpty ? (URL(string: spec.url)?.host ?? "Link") : spec.label, meta: URL(string: spec.url)?.scheme ?? "", state: "IDLE", hue: 255, icon: 5)
    default:
        return PreviewTile(title: "", meta: "", state: "EMPTY", hue: 255, icon: 6)
    }
}

/// One frame of the deck as the firmware draws it, in the model's look unless theme, night or face are given.
@MainActor func renderDeck(_ model: DeskModel, page: DeckPage, ms: UInt32 = 100_000, scene: Int? = nil,
                           theme: Int? = nil, night: Bool? = nil, face: Int? = nil) -> CGImage? {
    deck_preview_reset()
    deck_preview_theme(Int32(theme ?? model.deckTheme), (night ?? model.night) ? 1 : 0, Int32(face ?? model.face))
    if page == .sessions {
        let list = Array(model.sessions.prefix(4))
        for i in 0..<4 {
            if list.indices.contains(i) {
                let s = list[i]
                deck_preview_tile(Int32(i), s.title, s.project, s.state, Int32(s.project.unicodeScalars.reduce(0) { ($0 &* 31 &+ Int($1.value)) & 0xFFFF } % 8), Int32(iconCodes[s.icon] ?? 0))
            } else {
                deck_preview_tile(Int32(i), "", "", "EMPTY", 255, 6)
            }
        }
    } else {
        for i in 0..<4 {
            let t = previewTile(model, i)
            deck_preview_tile(Int32(i), t.title, t.meta, t.state, Int32(t.hue), Int32(t.icon))
        }
    }
    let clock = Date().formatted(.dateTime.hour(.twoDigits(amPM: .omitted)).minute(.twoDigits))
    deck_preview_set(deck_preview_page(Int32(page.rawValue)), model.linked ? 1 : 0, clock, Int32(scene ?? model.scene), model.reduceMotion ? 1 : 0, -1)
    if let f = model.status?.focus {
        let left = f.state == 1 ? max(0, Int((f.endsAt ?? 0) - Date().timeIntervalSince1970)) : f.left
        deck_preview_focus(Int32(f.state), f.isBreak ? 1 : 0, Int32(f.total), Int32(left), Int32(f.minutes), Int32(f.blocks), "")
    } else {
        deck_preview_focus(0, 0, 0, 0, 25, 0, "")
    }
    var buffer = Data(count: 480 * 272 * 4)
    buffer.withUnsafeMutableBytes { deck_preview_render(ms, $0.bindMemory(to: UInt32.self).baseAddress!) }
    guard let provider = CGDataProvider(data: buffer as CFData) else { return nil }
    return CGImage(width: 480, height: 272, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: 480 * 4,
                   space: CGColorSpaceCreateDeviceRGB(),
                   bitmapInfo: [.byteOrder32Little, CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipFirst.rawValue)],
                   provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent)
}

/// The deck in its glass bezel, live.
struct DeckPreview: View {
    @ObservedObject var model: DeskModel
    var page: DeckPage
    var scale: CGFloat = 1
    @Environment(\.accessibilityReduceMotion) private var reduce

    var body: some View {
        let animated = page == .clock && !reduce && !model.reduceMotion && !model.snapshot
        TimelineView(.animation(minimumInterval: animated ? 1.0 / 24 : 1, paused: false)) { tl in
            let ms = UInt32(truncatingIfNeeded: Int64(tl.date.timeIntervalSinceReferenceDate * 1000))
            if let image = renderDeck(model, page: page, ms: ms) {
                Image(decorative: image, scale: 1)
                    .interpolation(scale == 1 ? .none : .high)
                    .resizable()
                    .frame(width: 480 * scale, height: 272 * scale)
                    .clipShape(RoundedRectangle(cornerRadius: 6, style: .continuous))
            }
        }
        .padding(12)
        .modifier(Bezel())
        .accessibilityLabel("Vorschau des Decks: \(page.name)")
    }
}

// MARK: shell

struct DeskView: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        let look = model.look
        let _ = Palette.use(look)
        HStack(spacing: 0) {
            Sidebar(model: model)
            scroller {
                Group {
                    switch model.section {
                    case .overview: OverviewPane(model: model)
                    case .start: StartPane(model: model)
                    case .focus: FocusPane(model: model)
                    case .clock: ClockPane(model: model)
                    case .health: HealthPane(model: model)
                    case .look: LookPane(model: model)
                    }
                }
                .padding(.horizontal, 36).padding(.top, 30).padding(.bottom, 36)
                .frame(maxWidth: .infinity, alignment: .topLeading)
            }
        }
        .background(Night(warmth: model.waiting.isEmpty ? 0 : 1))
        .foregroundStyle(Ink.text)
        .font(Ink.font(13.5))
        .tint(Ink.amber)
        .id(look)   // a new look redraws every view, including those whose inputs did not change
        .preferredColorScheme(look.dark ? .dark : .light)
        .background(settingsKey)
    }

    /// ⌘, opens Darstellung, as Settings does in other Mac apps.
    private var settingsKey: some View {
        Button("") { model.section = .look }.keyboardShortcut(",", modifiers: .command)
            .opacity(0).allowsHitTesting(false).accessibilityHidden(true)
    }

    @ViewBuilder private func scroller<C: View>(@ViewBuilder _ content: () -> C) -> some View {
        if model.snapshot {
            Color.clear.overlay(alignment: .top) { content().fixedSize(horizontal: false, vertical: true) }.clipped()
        } else { ScrollView { content() }.scrollIndicators(.never) }
    }
}

struct Sidebar: View {
    @ObservedObject var model: DeskModel

    private func key(lit: Bool) -> some View {
        RoundedRectangle(cornerRadius: 3.5, style: .continuous)
            .fill(lit ? Color(hex: 0xE8541E) : Ink.text.opacity(0.16))
            .frame(width: 11.5, height: 11.5)
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack(spacing: 10) {
                // the app icon in small: four keys, the first one lit
                Grid(horizontalSpacing: 3, verticalSpacing: 3) {
                    GridRow { key(lit: true); key(lit: false) }
                    GridRow { key(lit: false); key(lit: false) }
                }
                .frame(width: 26, height: 26)
                Text("Disco Desk").font(Ink.font(16, 640, width: 110))
            }
            .padding(.horizontal, 10).padding(.bottom, 22).padding(.top, 4)

            ForEach(Array(Section.allCases.enumerated()), id: \.element) { n, s in
                let on = model.section == s
                Button { model.section = s } label: {
                    HStack(spacing: 11) {
                        Image(systemName: s.icon).font(.system(size: 13, weight: .medium)).frame(width: 18)
                            .foregroundStyle(on ? Ink.amber : Ink.dim)
                        Text(s.rawValue).font(Ink.font(14, on ? 600 : 480)).foregroundStyle(on ? Ink.text : Ink.dim)
                        Spacer(minLength: 4)
                        badge(s)
                        Text("⌘\(n + 1)").font(Ink.font(11.5, 450)).foregroundStyle(Ink.dim.opacity(on ? 1 : 0.75))
                    }
                    .padding(.horizontal, 10).frame(height: 36)
                    .modifier(SidebarRow(on: on))
                    .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
                .accessibilityAddTraits(on ? .isSelected : [])
                .keyboardShortcut(KeyEquivalent(Character("\(n + 1)")), modifiers: .command)
            }
            Spacer()
            LinkBadge(model: model)
        }
        .padding(14).padding(.top, 6)
        .frame(width: 228)
        .frame(maxHeight: .infinity)
        .background(Palette.current.side)
        .overlay(alignment: .trailing) { Rectangle().fill(Ink.rule).frame(width: 1) }
    }

    @ViewBuilder private func badge(_ s: Section) -> some View {
        switch s {
        case .overview where !model.waiting.isEmpty:
            count(model.waiting.count, Ink.warm)
        case .health where Health(model: model).problems > 0:
            count(Health(model: model).problems, Ink.error)
        default: EmptyView()
        }
    }

    private func count(_ n: Int, _ color: Color) -> some View {
        Text("\(n)").font(Ink.numeral(11.5, 500)).foregroundStyle(Ink.braun ? Ink.onPrimary : Color(hex: 0x1A0E10))
            .padding(.horizontal, 6).frame(minWidth: 20, minHeight: 18).background(color, in: Capsule())
    }
}

/// The chosen section: a soft glass plate, on Braun a key standing up from the rail.
private struct SidebarRow: ViewModifier {
    let on: Bool
    func body(content: Content) -> some View {
        if !on {
            content
        } else if Ink.braun {
            content.modifier(Key(shape: RoundedRectangle(cornerRadius: 10, style: .continuous)))
        } else {
            content
                .background { RoundedRectangle(cornerRadius: 11, style: .continuous).fill(.white.opacity(0.08)) }
                .overlay { RoundedRectangle(cornerRadius: 11, style: .continuous).strokeBorder(.white.opacity(0.08)) }
        }
    }
}

struct LinkBadge: View {
    @ObservedObject var model: DeskModel
    var body: some View {
        let (title, color, detail) = describe
        VStack(alignment: .leading, spacing: 6) {
            HStack(spacing: 9) {
                Dot(color: color)
                Text(title).font(Ink.font(13.5, 600))
            }
            Text(detail).font(Ink.font(12, 450)).foregroundStyle(Ink.dim).fixedSize(horizontal: false, vertical: true)
        }
        .padding(14)
        .frame(maxWidth: .infinity, alignment: .leading)
        .glass(16)
    }

    private var describe: (String, Color, String) {
        if !model.hostAlive { return ("Hostdienst still", Ink.error, "Unter Zustand neu starten.") }
        let version = model.status?.firmware.map { " · Firmware \($0)" } ?? ""
        switch model.sync {
        case .offline: return ("Deck getrennt", Ink.error, "Änderungen gehen ans Deck, sobald es per USB verbunden ist.")
        case .saving, .pending: return ("Deck verbunden", Ink.cool, "Überträgt die letzte Änderung …")
        case .board: return ("Deck verbunden", Ink.mint, "Alles ist auf dem Deck\(version).")
        }
    }
}

// MARK: overview

struct OverviewPane: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        let waiting = model.waiting
        VStack(alignment: .leading, spacing: 24) {
            PaneTitle(title: "Überblick", subtitle: waiting.isEmpty ? "Alles ruhig. Keine Sitzung braucht dich." :
                waiting.count == 1 ? "Eine Sitzung wartet auf dich." : "\(waiting.count) Sitzungen warten auf dich.")
            let health = Health(model: model)
            if let top = health.items.first(where: { $0.level == .problem }) {
                ProblemBanner(item: top, more: health.problems - 1) { model.section = .health }
            }
            HStack(alignment: .top, spacing: 22) {
                VStack(alignment: .leading, spacing: 14) {
                    DeckPreview(model: model, page: model.previewPage)
                    HStack {
                        Chips(options: DeckPage.allCases.map { ($0, $0.name) }, selection: $model.previewPage)
                        Spacer()
                        PillButton(title: "Aufs Deck", icon: "arrow.up.forward", compact: true) { model.show(model.previewPage) }
                            .help("Zeigt diese Seite auf dem Deck")
                    }
                    .frame(width: 504)
                }
                VStack(spacing: 14) {
                    lastSwitch
                    focusCard
                }
                .frame(maxWidth: .infinity)
            }
            waitingList(waiting)
        }
    }

    private var lastSwitch: some View {
        let s = model.status?.lastSwitch
        return VStack(alignment: .leading, spacing: 8) {
            HStack {
                Text("Letzter Wechsel").font(Ink.font(13, 520)).foregroundStyle(Ink.dim)
                Spacer()
                if let at = s?.at {
                    Text(Date(timeIntervalSince1970: at).formatted(.dateTime.hour(.twoDigits(amPM: .omitted)).minute(.twoDigits)))
                        .font(Ink.numeral(13, 400)).foregroundStyle(Ink.dim)
                }
            }
            if let s, s.ok {
                HStack(alignment: .firstTextBaseline, spacing: 6) {
                    Text("\(s.ms)").font(Ink.numeral(34, 230))
                    Text("ms").font(Ink.font(14, 500)).foregroundStyle(Ink.dim)
                }
                Text(clean(s.title)).font(Ink.font(13.5, 520)).lineLimit(1)
            } else if let s {
                Text(s.title.isEmpty ? "Fehlgeschlagen" : s.title).font(Ink.font(20, 620)).foregroundStyle(Ink.error).padding(.top, 4)
                Text(s.detail).font(Ink.font(13, 480)).foregroundStyle(Ink.dim).lineLimit(2).fixedSize(horizontal: false, vertical: true)
            } else {
                Text("Noch keiner").font(Ink.font(20, 620)).padding(.top, 4)
                Hint("Tippe am Deck auf eine Kachel.")
            }
        }
        .card(18, tint: s.map { $0.ok ? nil : Ink.error } ?? nil)
    }

    private var focusCard: some View {
        let f = model.status?.focus
        let state = f?.state ?? 0
        return VStack(alignment: .leading, spacing: 10) {
            Text("Fokus").font(Ink.font(13, 520)).foregroundStyle(Ink.dim)
            if state == 1 || state == 2 {
                TimelineView(.periodic(from: .now, by: 1)) { _ in
                    let left = state == 1 ? max(0, Int((f?.endsAt ?? 0) - Date().timeIntervalSince1970)) : (f?.left ?? 0)
                    Text(String(format: "%02d:%02d", left / 60, left % 60)).font(Ink.numeral(34, 230))
                        .foregroundStyle(state == 1 ? Ink.amber : Ink.dim)
                }
                Text(f?.isBreak == true ? "Pause" : state == 2 ? "Angehalten" : "Block läuft").font(Ink.font(13, 500))
            } else {
                if (f?.blocks ?? 0) == 0 && (f?.todayMinutes ?? 0) == 0 {
                    Text("Heute noch kein Block").font(Ink.font(18, 620)).padding(.top, 4)
                } else {
                    HStack(alignment: .firstTextBaseline, spacing: 8) {
                        Text(todayValue(f)).font(Ink.numeral(34, 230))
                        Text(todayUnit(f)).font(Ink.font(14, 500)).foregroundStyle(Ink.dim)
                    }
                }
                HStack(spacing: 8) {
                    ForEach([25, 50], id: \.self) { m in
                        PillButton(title: "\(m) min", compact: true) { model.focus("start", minutes: m) }
                    }
                }
                .padding(.top, 2)
            }
        }
        .card(18, tint: state == 1 ? Ink.amber2 : nil)
    }

    private func todayValue(_ f: LiveFocus?) -> String {
        guard let m = f?.todayMinutes else { return "\(f?.blocks ?? 0)" }
        return m >= 60 ? "\(m / 60):\(String(format: "%02d", m % 60))" : "\(m)"
    }
    private func todayUnit(_ f: LiveFocus?) -> String {
        guard let m = f?.todayMinutes else { return (f?.blocks ?? 0) == 1 ? "Block heute" : "Blöcke heute" }
        return m >= 60 ? "h heute" : "min heute"
    }

    private func waitingList(_ waiting: [LiveSession]) -> some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                CardTitle("Wartet auf dich")
                Spacer()
                if !model.sessions.isEmpty {
                    Text("\(model.sessions.count) Sitzungen offen").font(Ink.font(12.5, 480)).foregroundStyle(Ink.dim)
                }
            }
            if waiting.isEmpty {
                HStack(spacing: 12) {
                    Image(systemName: "moon.zzz").font(.system(size: 16)).foregroundStyle(Ink.dim)
                    Text("Niemand wartet. Das Deck färbt sich warm, sobald dich eine Sitzung braucht.").font(Ink.font(13.5, 470)).foregroundStyle(Ink.dim)
                }
                .padding(.vertical, 6)
            } else {
                VStack(spacing: 0) {
                    ForEach(Array(waiting.prefix(4).enumerated()), id: \.element.id) { n, s in
                        if n > 0 { Rectangle().fill(Ink.rule).frame(height: 1) }
                        SessionRow(session: s) { model.test(.session(s.id)) }
                    }
                }
                if waiting.count > 4 {
                    Text("und \(waiting.count - 4) weitere").font(Ink.font(12.5, 480)).foregroundStyle(Ink.dim)
                }
            }
        }
        .card(20)
    }
}

func clean(_ s: String) -> String {
    s.replacingOccurrences(of: #"\s*\(via [^)]*\)$"#, with: "", options: .regularExpression)
}

struct SessionRow: View {
    let session: LiveSession
    var action: () -> Void
    var body: some View {
        HStack(spacing: 12) {
            Dot(color: Ink.state(session.state), size: 8)
            VStack(alignment: .leading, spacing: 2) {
                Text(session.title).font(Ink.font(14, 580)).lineLimit(1)
                Text("\(session.project) · \(session.source == "codex" ? "Codex" : "Claude")").font(Ink.font(12, 460)).foregroundStyle(Ink.dim)
            }
            Spacer()
            Text(Ink.word(session.state)).font(Ink.font(12.5, 600)).foregroundStyle(Ink.state(session.state))
            PillButton(title: "Holen", compact: true, action: action).help("Holt die Sitzung am Mac nach vorn")
        }
        .padding(.vertical, 9)
    }
}

struct ProblemBanner: View {
    let item: HealthItem
    let more: Int
    var open: () -> Void
    var body: some View {
        HStack(spacing: 14) {
            Image(systemName: "exclamationmark.circle.fill").font(.system(size: 18)).foregroundStyle(Ink.error)
            VStack(alignment: .leading, spacing: 2) {
                Text(item.title).font(Ink.font(14, 600))
                Text(item.detail + (more > 0 ? " Dazu \(more) weitere\(more == 1 ? "r Punkt" : " Punkte")." : "")).font(Ink.font(12.5, 460)).foregroundStyle(Ink.dim).lineLimit(2)
            }
            Spacer()
            if let fix = item.fix { PillButton(title: fix.title, primary: true, compact: true, action: fix.action) }
            PillButton(title: "Zustand", compact: true, action: open)
        }
        .padding(.horizontal, 18).padding(.vertical, 14)
        .glass(18, tint: Ink.error)
    }
}
