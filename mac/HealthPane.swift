import SwiftUI

struct HealthFix { let title: String; let action: () -> Void }

struct HealthItem: Identifiable {
    enum Level { case ok, problem, unknown, info }
    let id: String
    let level: Level
    let title: String
    let detail: String
    var fix: HealthFix? = nil
}

/// Every check the setup depends on, each with one obvious fix.
@MainActor struct Health {
    let model: DeskModel

    var items: [HealthItem] {
        var list: [HealthItem] = []
        let s = model.status

        if !model.hostAlive {
            list.append(HealthItem(id: "host", level: .problem, title: "Hostdienst antwortet nicht",
                                   detail: "Er verbindet Deck und Mac. Ein Neustart behebt das meist.",
                                   fix: HealthFix(title: "Neu starten") { model.restart("de.disco-desk.host") }))
        } else {
            list.append(HealthItem(id: "host", level: .ok, title: "Hostdienst läuft", detail: "Verbindet Deck und Mac."))
        }

        if model.hostAlive {
            if s?.online == true {
                list.append(HealthItem(id: "deck", level: .ok, title: "Deck verbunden",
                                       detail: s?.firmware.map { "Firmware \($0) über USB." } ?? "Über USB."))
            } else {
                list.append(HealthItem(id: "deck", level: .problem, title: "Deck nicht verbunden",
                                       detail: "USB-Kabel am Deck und am Mac prüfen. Der Hostdienst verbindet sich dann von selbst.",
                                       fix: HealthFix(title: "Neu verbinden") { model.restart("de.disco-desk.host") }))
            }
        }

        if model.linked {
            let synced = s?.synced == model.revision
            list.append(HealthItem(id: "sync", level: synced ? .ok : .info,
                                   title: synced ? "Einstellungen auf dem Deck" : "Einstellungen werden übertragen",
                                   detail: synced ? "Startseite, Uhr und Fokus sind übernommen." : "Dauert meist nur eine Sekunde."))
        }

        let p = model.permissions
        if model.hostAlive {
            if let p, p["ax"] == nil {
                list.append(HealthItem(id: "agent", level: .problem, title: "Wechsel-Helfer antwortet nicht",
                                       detail: "Er holt Fenster nach vorn, wenn du am Deck tippst.",
                                       fix: HealthFix(title: "Neu starten") { model.restart("de.disco-desk.agent") }))
            }
            let ax = p?["ax"].map { $0 == "1" }
            list.append(HealthItem(id: "ax", level: ax == nil ? .unknown : ax! ? .ok : .problem, title: "Bedienungshilfen",
                                   detail: ax == false ? "Disco Desk einschalten, sonst kommen Apps nur manchmal nach vorn." : "Damit Apps zuverlässig nach vorn kommen.",
                                   fix: ax == false ? HealthFix(title: "Einstellungen öffnen") { model.openSettings("Privacy_Accessibility") } : nil))
            // -600: Terminal is not running, so macOS cannot answer yet
            let term = p?["terminal"]
            let termOK: Bool? = term == nil || term == "-600" ? nil : term == "0"
            list.append(HealthItem(id: "terminal", level: termOK == nil ? .unknown : termOK! ? .ok : .problem, title: "Automation › Terminal",
                                   detail: term == "-600" ? "Terminal ist zu. macOS fragt beim ersten Tab-Wechsel." :
                                       termOK == false ? "Disco Desk darf Terminal noch nicht steuern." : "Damit der richtige Terminal-Tab nach vorn kommt.",
                                   fix: termOK == false ? HealthFix(title: "Erlauben") { model.requestPermissions() } : nil))
        }

        let missing = model.missingShortcuts
        if model.dndEnabled {
            if !missing.isEmpty {
                list.append(HealthItem(id: "dnd", level: .problem, title: "Nicht stören: Kurzbefehle fehlen",
                                       detail: "Lege „\(missing.joined(separator: "“ und „"))“ an. Siehe Fokus.",
                                       fix: HealthFix(title: "Kurzbefehle öffnen") { model.openShortcuts() }))
            } else if let err = model.status?.dnd?.lastError, !err.isEmpty {
                list.append(HealthItem(id: "dnd", level: .problem, title: "Nicht stören hat nicht geschaltet", detail: err,
                                       fix: HealthFix(title: "Kurzbefehle öffnen") { model.openShortcuts() }))
            } else if model.dndShortcuts == "ok" {
                list.append(HealthItem(id: "dnd", level: .ok, title: "Nicht stören folgt dem Fokus", detail: "Beide Kurzbefehle sind da."))
            }
        }

        if let sw = s?.lastSwitch, !sw.ok, sw.code != "locked" {
            list.append(HealthItem(id: "switch", level: .info, title: "Letzter Wechsel fehlgeschlagen",
                                   detail: [sw.title, sw.detail].filter { !$0.isEmpty }.joined(separator: ". ")))
        }
        return list
    }

    var problems: Int { items.filter { $0.level == .problem }.count }
}

struct HealthPane: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        let health = Health(model: model)
        let items = health.items
        let problems = health.problems
        VStack(alignment: .leading, spacing: 24) {
            HStack(alignment: .top) {
                PaneTitle(title: "Zustand", subtitle: problems == 0 ? "Alles bereit." : problems == 1 ? "Eine Sache braucht dich." : "\(problems) Dinge brauchen dich.")
                Spacer()
                PillButton(title: "Erneut prüfen", icon: "arrow.clockwise", compact: true) {
                    model.checkPermissions()
                    model.loadShortcuts()
                    model.refresh()
                }
                .keyboardShortcut("r")
            }
            let sorted = items.filter { $0.level == .problem } + items.filter { $0.level != .problem }
            VStack(spacing: 0) {
                ForEach(Array(sorted.enumerated()), id: \.element.id) { n, item in
                    if n > 0 { Rectangle().fill(.white.opacity(0.06)).frame(height: 1).padding(.leading, 52) }
                    HealthRow(item: item, primary: n == 0)
                }
            }
            .padding(.horizontal, 20).padding(.vertical, 6)
            .glass()
            facts
        }
    }

    private var facts: some View {
        let s = model.status
        return HStack(spacing: 14) {
            fact("Firmware", s?.firmware ?? "–")
            fact("Letzter Wechsel", s?.lastSwitch.map { $0.ok ? "\($0.ms) ms" : "fehlgeschlagen" } ?? "–")
            fact("Mac-App", (Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String) ?? "–")
        }
    }

    private func fact(_ k: String, _ v: String) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(k).font(Ink.font(12.5, 480)).foregroundStyle(Ink.dim)
            Text(v).font(Ink.numeral(24, 260))
        }
        .card(18)
    }
}

struct HealthRow: View {
    let item: HealthItem
    var primary = false
    var body: some View {
        HStack(spacing: 16) {
            icon.frame(width: 26)
            VStack(alignment: .leading, spacing: 3) {
                Text(item.title).font(Ink.font(14.5, 580))
                Text(item.detail).font(Ink.font(12.5, 460)).foregroundStyle(Ink.dim).fixedSize(horizontal: false, vertical: true)
            }
            Spacer(minLength: 12)
            if let fix = item.fix { PillButton(title: fix.title, primary: primary, compact: true, action: fix.action) }
        }
        .padding(.vertical, 14)
    }

    @ViewBuilder private var icon: some View {
        switch item.level {
        case .ok: Image(systemName: "checkmark.circle.fill").font(.system(size: 18)).foregroundStyle(Ink.mint)
        case .problem: Image(systemName: "exclamationmark.circle.fill").font(.system(size: 18)).foregroundStyle(Ink.error)
        case .info: Image(systemName: "info.circle.fill").font(.system(size: 18)).foregroundStyle(Ink.cool)
        case .unknown: Image(systemName: "circle.dashed").font(.system(size: 18)).foregroundStyle(Ink.dim)
        }
    }
}
