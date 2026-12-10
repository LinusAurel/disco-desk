import AppKit
import SwiftUI

struct FocusPane: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        VStack(alignment: .leading, spacing: 24) {
            PaneTitle(title: "Fokus", subtitle: "Ein Tipp startet einen Block. Solange er läuft, schweigt der Mac.")
            HStack(alignment: .top, spacing: 22) {
                TimerCard(model: model).frame(width: 440)
                VStack(spacing: 16) {
                    TodayCard(model: model)
                    DndCard(model: model)
                    if let f = model.status?.focus, f.state == 1 || f.state == 2, !model.waiting.isEmpty {
                        WaitingAfter(model: model)
                    }
                }
                .frame(maxWidth: .infinity)
            }
        }
    }
}

struct TimerCard: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        let f = model.status?.focus
        let state = f?.state ?? 0
        let active = state == 1 || state == 2
        VStack(spacing: 26) {
            TimelineView(.periodic(from: .now, by: 1)) { tl in
                let left = state == 1 ? max(0, Int((f?.endsAt ?? 0) - tl.date.timeIntervalSince1970)) : (f?.left ?? 0)
                let total = max(1, f?.total ?? 1)
                let progress = active ? Double(left) / Double(total) : state == 3 ? 0 : 1
                let color: Color = f?.isBreak == true ? Ink.mint : state == 2 ? Ink.dim : Ink.amber
                ZStack {
                    if Ink.braun { DialScale() } else { Circle().stroke(.white.opacity(0.07), lineWidth: 10) }
                    if active {
                        Circle().trim(from: 0, to: progress)
                            .stroke(AngularGradient(colors: Ink.braun ? [f?.isBreak == true ? Ink.mint : Ink.amber2] :
                                                        f?.isBreak == true ? [Ink.mint.opacity(0.5), Ink.mint] : [Ink.amber2, Ink.amber, Color(hex: 0xFFE2B0)],
                                                    center: .center, startAngle: .degrees(0), endAngle: .degrees(360 * progress)),
                                    style: StrokeStyle(lineWidth: Ink.braun ? 3 : 10, lineCap: Ink.braun ? .butt : .round))
                            .padding(Ink.braun ? 2 : 0)
                            .rotationEffect(.degrees(-90))
                            .glow(color.opacity(0.5), radius: 10)
                            .opacity(state == 2 ? 0.45 : 1)
                    }
                    VStack(spacing: 6) {
                        if active {
                            Text(String(format: "%02d:%02d", left / 60, left % 60)).font(Ink.numeral(60, 200)).foregroundStyle(Ink.text)
                            Text(state == 2 ? "angehalten" : f?.isBreak == true ? "Pause" : "bis \(endTime(left))")
                                .font(Ink.font(14, 520)).foregroundStyle(state == 2 ? Ink.dim : color)
                        } else if state == 3 {
                            Image(systemName: "checkmark").font(.system(size: 34, weight: .light)).foregroundStyle(Ink.mint)
                            Text("Geschafft").font(Ink.font(20, 600))
                            Text("Zeit für eine Pause").font(Ink.font(13.5, 480)).foregroundStyle(Ink.dim)
                        } else {
                            Text("Bereit").font(Ink.font(24, 600))
                            Text("Länge wählen, los geht’s").font(Ink.font(13.5, 480)).foregroundStyle(Ink.dim)
                        }
                    }
                }
                .frame(width: 250, height: 250)
            }
            .background(Circle().fill(RadialGradient(colors: [Ink.amber2.opacity(Ink.braun ? 0 : active && state == 1 ? 0.2 : 0.07), .clear], center: .center, startRadius: 0, endRadius: 125)).frame(width: 250, height: 250))

            controls(state, f)
        }
        .padding(.vertical, 30).padding(.horizontal, 24)
        .frame(maxWidth: .infinity)
        .glass(24)
        .background(keys(state))
    }

    private func endTime(_ left: Int) -> String {
        Date().addingTimeInterval(Double(left)).formatted(.dateTime.hour(.twoDigits(amPM: .omitted)).minute(.twoDigits))
    }

    @ViewBuilder private func controls(_ state: Int, _ f: LiveFocus?) -> some View {
        switch state {
        case 1, 2:
            HStack(spacing: 12) {
                PillButton(title: state == 1 ? "Anhalten" : "Weiter", icon: state == 1 ? "pause.fill" : "play.fill", primary: state == 2) {
                    model.focus(state == 1 ? "pause" : "resume")
                }
                PillButton(title: "Fertig", icon: "checkmark") { model.focus("finish") }.help("Schließt den Block ab und zählt ihn")
            }
        default:
            VStack(spacing: 14) {
                HStack(spacing: 10) {
                    ForEach(focusLengths, id: \.self) { m in
                        Button { model.focus("start", minutes: m) } label: {
                            VStack(spacing: 0) {
                                Text("\(m)").font(Ink.numeral(26, m == 25 ? 330 : 260))
                                Text("min").font(Ink.font(11.5, 500)).foregroundStyle(m == 25 ? (Ink.braun ? Ink.onPrimary.opacity(0.85) : Color(hex: 0x3A1A08)) : Ink.dim)
                            }
                            .foregroundStyle(m == 25 ? Ink.onPrimary : Ink.text)
                            .frame(width: 84, height: 66)
                            .modifier(LengthSurface(primary: m == 25))
                            .contentShape(RoundedRectangle(cornerRadius: 18, style: .continuous))
                        }
                        .buttonStyle(PressStyle())
                        .accessibilityLabel("\(m) Minuten starten")
                    }
                }
                if state == 3 {
                    PillButton(title: "5 min Pause", icon: "cup.and.saucer", compact: true) { model.focus("break") }
                } else {
                    Text("⌥1–4 startet · Leertaste hält an").font(Ink.font(11.5, 460)).foregroundStyle(Ink.dim)
                }
            }
        }
    }

    private func keys(_ state: Int) -> some View {
        ZStack {
            ForEach(Array(focusLengths.enumerated()), id: \.offset) { n, m in
                Button("") { model.focus("start", minutes: m) }.keyboardShortcut(KeyEquivalent(Character("\(n + 1)")), modifiers: .option)
            }
            Button("") { model.focus(state == 1 ? "pause" : "resume") }.keyboardShortcut(.space, modifiers: [])
        }
        .opacity(0).allowsHitTesting(false).accessibilityHidden(true)
    }
}

/// Braun's timer dial: sixty precise ticks, every fifth long, numbered by minutes.
private struct DialScale: View {
    var body: some View {
        Canvas { ctx, size in
            let c = CGPoint(x: size.width / 2, y: size.height / 2)
            let r = min(size.width, size.height) / 2 - 2
            for i in 0..<60 {
                let a = Double(i) / 60 * 2 * .pi
                let long = i % 5 == 0
                let r1 = r - (long ? 12 : 6), r2 = r - 1
                var path = Path()
                path.move(to: CGPoint(x: c.x + sin(a) * r1, y: c.y - cos(a) * r1))
                path.addLine(to: CGPoint(x: c.x + sin(a) * r2, y: c.y - cos(a) * r2))
                ctx.stroke(path, with: .color(long ? Ink.text : Ink.dim.opacity(0.7)), lineWidth: long ? 1.4 : 0.8)
            }
        }
    }
}

private struct LengthSurface: ViewModifier {
    let primary: Bool
    func body(content: Content) -> some View {
        let shape = RoundedRectangle(cornerRadius: 18, style: .continuous)
        if Ink.braun {
            content.modifier(Key(shape: shape, fill: primary ? Palette.current.primaryColors : nil))
        } else if primary {
            content.background { shape.fill(Ink.primary) }.shadow(color: Ink.amber2.opacity(0.35), radius: 14, y: 4)
        } else {
            content.glass(18, strength: 1.3)
        }
    }
}

struct TodayCard: View {
    @ObservedObject var model: DeskModel
    var body: some View {
        let f = model.status?.focus
        let blocks = f?.blocks ?? 0
        VStack(alignment: .leading, spacing: 12) {
            Text("Heute").font(Ink.font(13, 520)).foregroundStyle(Ink.dim)
            if blocks == 0 && (f?.todayMinutes ?? 0) == 0 {
                Text("Noch kein Block").font(Ink.font(22, 620))
            } else if let m = f?.todayMinutes {
                HStack(alignment: .firstTextBaseline, spacing: 6) {
                    Text("\(m >= 60 ? m / 60 : m)").font(Ink.numeral(40, 220))
                    Text(m >= 60 ? "h" : "min").font(Ink.font(18, 500)).foregroundStyle(Ink.dim)
                    if m >= 60 { Text(String(format: "%02d", m % 60)).font(Ink.numeral(40, 220)).padding(.leading, 4) }
                    Text("in \(blocks) \(blocks == 1 ? "Block" : "Blöcken")").font(Ink.font(13.5, 500)).foregroundStyle(Ink.dim).padding(.leading, 10)
                }
            } else {
                HStack(alignment: .firstTextBaseline, spacing: 10) {
                    Text("\(blocks)").font(Ink.numeral(40, 220))
                    Text(blocks == 1 ? "Block geschafft" : "Blöcke geschafft").font(Ink.font(13.5, 500)).foregroundStyle(Ink.dim)
                }
            }
            HStack(spacing: 6) {
                ForEach(0..<max(4, min(blocks, 10)), id: \.self) { n in
                    Capsule().fill(n < blocks ? AnyShapeStyle(Ink.braun ? AnyShapeStyle(Ink.text) : AnyShapeStyle(Ink.primary)) : AnyShapeStyle(Ink.veil(0.08)))
                        .frame(width: 30, height: Ink.braun ? 4 : 6)
                }
            }
        }
        .card(20)
    }
}

/// The deck holds these back until the block ends and shows them in the break.
struct WaitingAfter: View {
    @ObservedObject var model: DeskModel
    var body: some View {
        let list = model.waiting
        VStack(alignment: .leading, spacing: 10) {
            HStack(spacing: 8) {
                Dot(color: Ink.warm, size: 7)
                Text(list.count == 1 ? "1 wartet bis danach" : "\(list.count) warten bis danach").font(Ink.font(15, 620))
            }
            ForEach(list.prefix(3)) { s in
                Text(s.title).font(Ink.font(13, 480)).foregroundStyle(Ink.dim).lineLimit(1)
            }
            Hint("Das Deck zeigt sie dir in der Pause.")
        }
        .card(20)
    }
}

struct DndCard: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        let dnd = model.status?.dnd
        let missing = model.missingShortcuts
        VStack(alignment: .leading, spacing: 14) {
            HStack(alignment: .center) {
                VStack(alignment: .leading, spacing: 3) {
                    CardTitle("Nicht stören")
                    Text(summary(dnd, missing)).font(Ink.font(12.5, 470)).foregroundStyle(Ink.dim)
                }
                Spacer()
                Switch(on: Binding(get: { model.dndEnabled }, set: { model.setDnd($0) }), label: "Nicht stören folgt dem Fokus")
            }
            if model.dndEnabled {
                if !missing.isEmpty {
                    setup(missing)
                } else if let err = dnd?.lastError, !err.isEmpty {
                    HStack(alignment: .top, spacing: 8) {
                        Image(systemName: "exclamationmark.circle.fill").foregroundStyle(Ink.error)
                        Text(err).font(Ink.font(13, 500)).foregroundStyle(Ink.error).fixedSize(horizontal: false, vertical: true)
                    }
                }
            }
        }
        .card(20, tint: model.dndEnabled && !missing.isEmpty ? Ink.warm : nil)
    }

    private func summary(_ dnd: LiveDND?, _ missing: [String]) -> String {
        if !model.dndEnabled { return "Aus. Der Mac bleibt auch im Block laut." }
        if !missing.isEmpty { return missing.count == 1 ? "Fast fertig: ein Kurzbefehl fehlt noch." : "Fast fertig: zwei Kurzbefehle fehlen noch." }
        if dnd?.active == true { return "Gerade an, bis der Block endet." }
        return "Schaltet mit jedem Block ein und danach aus."
    }

    private func setup(_ missing: [String]) -> some View {
        VStack(alignment: .leading, spacing: 10) {
            step(1, "Kurzbefehle öffnen und einen neuen Kurzbefehl anlegen.")
            ForEach(Array(missing.enumerated()), id: \.element) { n, name in
                HStack(alignment: .top, spacing: 10) {
                    Text("\(n + 2)").font(Ink.numeral(12.5, 500)).foregroundStyle(Ink.dim).frame(width: 14).padding(.top, 6)
                    VStack(alignment: .leading, spacing: 4) {
                        Button { copy(name) } label: {
                            HStack(spacing: 6) {
                                Text(name).font(Ink.font(13, 600))
                                Image(systemName: "doc.on.doc").font(.system(size: 10.5)).foregroundStyle(Ink.dim)
                            }
                            .padding(.horizontal, 10).frame(height: 26)
                            .raisedCapsule(strength: 1.3)
                        }
                        .buttonStyle(PressStyle())
                        .help("Namen kopieren")
                        Text(name == dndOn ? "Aktion „Fokus“ hinzufügen, „Nicht stören“ einschalten." : "Aktion „Fokus“ hinzufügen, „Nicht stören“ ausschalten.")
                            .font(Ink.font(12.5, 460)).foregroundStyle(Ink.dim)
                    }
                }
            }
            HStack(spacing: 10) {
                PillButton(title: "Kurzbefehle öffnen", icon: "arrow.up.forward.app", primary: true, compact: true) { model.openShortcuts() }
                PillButton(title: "Erneut prüfen", compact: true) { model.loadShortcuts() }
            }
            .padding(.top, 4)
        }
    }

    private func step(_ n: Int, _ text: String) -> some View {
        HStack(alignment: .firstTextBaseline, spacing: 10) {
            Text("\(n)").font(Ink.numeral(12.5, 500)).foregroundStyle(Ink.dim).frame(width: 14)
            Text(text).font(Ink.font(13, 480))
        }
    }

    private func copy(_ s: String) {
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(s, forType: .string)
    }
}
