import SwiftUI
import UniformTypeIdentifiers

/// The four start tiles, edited by click or drag and drop; every change lands on the deck at once.
struct StartPane: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        VStack(alignment: .leading, spacing: 24) {
            HStack(alignment: .top) {
                PaneTitle(title: "Startseite", subtitle: "Vier Kacheln, ein Tipp. Ziehe ein Ziel auf eine Kachel oder Kacheln aufeinander.")
                Spacer()
                if model.canUndo {
                    PillButton(title: "Rückgängig", icon: "arrow.uturn.backward", compact: true) { model.undo() }
                        .keyboardShortcut("z")
                }
            }
            HStack(alignment: .top, spacing: 24) {
                VStack(alignment: .leading, spacing: 18) {
                    grid
                    TileInspector(model: model)
                }
                .frame(width: 500)
                TargetPicker(model: model)
                    .frame(maxWidth: .infinity)
            }
            if !model.message.isEmpty {
                Text(model.message).font(Ink.font(13, 520)).foregroundStyle(Ink.error)
            }
        }
        .background(shortcuts)
    }

    private var grid: some View {
        VStack(spacing: 12) {
            ForEach(0..<2) { row in
                HStack(spacing: 12) {
                    ForEach(0..<2) { col in TileCard(model: model, index: row * 2 + col) }
                }
            }
        }
        .padding(14)
        .background(Ink.well, in: RoundedRectangle(cornerRadius: 28, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: 28, style: .continuous).strokeBorder(Ink.braun ? Ink.rule : .white.opacity(0.07)))
    }

    /// Keyboard: ⌥1–4 picks a tile, ⌘← / ⌘→ moves it, ⌘⌫ clears it.
    private var shortcuts: some View {
        ZStack {
            ForEach(0..<4) { i in
                Button("") { model.selected = i }.keyboardShortcut(KeyEquivalent(Character("\(i + 1)")), modifiers: .option)
            }
            Button("") { if !inText(#selector(NSResponder.moveToBeginningOfLine(_:))) { model.swap(model.selected, model.selected - 1) } }
                .keyboardShortcut(.leftArrow, modifiers: .command)
            Button("") { if !inText(#selector(NSResponder.moveToEndOfLine(_:))) { model.swap(model.selected, model.selected + 1) } }
                .keyboardShortcut(.rightArrow, modifiers: .command)
            Button("") { if !inText(#selector(NSResponder.deleteToBeginningOfLine(_:))) { model.clear(model.selected) } }
                .keyboardShortcut(.delete, modifiers: .command)
        }
        .opacity(0).allowsHitTesting(false).accessibilityHidden(true)
    }

    /// While a text field is being edited the keys keep their text meaning; true if they were used that way.
    private func inText(_ action: Selector) -> Bool {
        guard let editor = NSApp.keyWindow?.firstResponder as? NSTextView else { return false }
        editor.doCommand(by: action)
        return true
    }
}

struct TileCard: View {
    @ObservedObject var model: DeskModel
    let index: Int
    private var targeted: Bool { model.dropTarget == index }

    var body: some View {
        let t = previewTile(model, index)
        let spec = model.tiles[index]
        let on = model.selected == index
        let waiting = t.state == "WAIT"
        let empty = spec.kind == "empty"
        VStack(alignment: .leading, spacing: 0) {
            HStack(spacing: 6) {
                Image(systemName: kindIcon(spec)).font(.system(size: 10.5, weight: .semibold))
                Text(kindName(spec)).font(Ink.font(11.5, 540))
                Spacer()
                Text("\(index + 1)").font(Ink.numeral(12, 400))
            }
            .foregroundStyle(Ink.dim)
            Spacer(minLength: 6)
            if empty {
                Text("Frei").font(Ink.font(17, 600)).foregroundStyle(Ink.dim)
                Text("Ziel hierher ziehen").font(Ink.font(12.5, 470)).foregroundStyle(Ink.dim).padding(.top, 3)
            } else {
                Text(t.title).font(Ink.font(17, 620)).lineLimit(2).lineSpacing(-1).fixedSize(horizontal: false, vertical: true)
                HStack(spacing: 7) {
                    if (0..<8).contains(t.hue) { RoundedRectangle(cornerRadius: 2.5).fill(Ink.hues[t.hue]).frame(width: 8, height: 8) }
                    Text(t.meta).font(Ink.font(13, 500)).foregroundStyle(Ink.dim).lineLimit(1)
                    Spacer(minLength: 4)
                    Text(Ink.word(t.state)).font(Ink.font(13, waiting ? 640 : 520)).foregroundStyle(Ink.state(t.state))
                }
                .padding(.top, 6)
            }
        }
        .padding(.horizontal, 15).padding(.top, 12).padding(.bottom, 12)
        .frame(width: 229, height: 132, alignment: .topLeading)
        .modifier(TileSurface(waiting: waiting, empty: empty))
        .overlay {
            RoundedRectangle(cornerRadius: 21, style: .continuous)
                .strokeBorder(targeted ? Ink.cool : on ? Ink.amber : .clear, lineWidth: 2)
                .padding(-1)
        }
        .glow(on ? Ink.amber.opacity(0.25) : .clear, radius: 12)
        .contentShape(RoundedRectangle(cornerRadius: 20, style: .continuous))
        .onTapGesture { model.selected = index }
        .modifier(TileDrop(model: model, index: index))
        .accessibilityElement(children: .combine)
        .accessibilityLabel("Kachel \(index + 1): \(empty ? "frei" : t.title)")
        .accessibilityAddTraits(on ? [.isSelected, .isButton] : .isButton)
    }
}

/// A start tile: glass on Nachtglas; on Braun a key as on the deck, an empty place stays a dashed recess.
private struct TileSurface: ViewModifier {
    let waiting: Bool
    let empty: Bool
    func body(content: Content) -> some View {
        let shape = RoundedRectangle(cornerRadius: 20, style: .continuous)
        if Ink.braun {
            if empty {
                content.overlay { shape.strokeBorder(Ink.veil(0.22), style: StrokeStyle(lineWidth: 1, dash: [4, 4])) }
            } else {
                content.modifier(Key(shape: shape))
            }
        } else {
            content
                .glass(20, tint: waiting ? Ink.warm : nil, strength: empty ? 0.6 : 1)
                .overlay {
                    if empty { shape.strokeBorder(.white.opacity(0.14), style: StrokeStyle(lineWidth: 1, dash: [4, 4])) }
                }
        }
    }
}

/// Drag a tile onto another to swap them; drop a target from the list to assign it.
/// Left out in snapshots: AppKit drag sources do not draw offscreen.
struct TileDrop: ViewModifier {
    @ObservedObject var model: DeskModel
    let index: Int
    func body(content: Content) -> some View {
        if model.snapshot { content } else {
            content
                .onDrag { NSItemProvider(object: "slot:\(index)" as NSString) }
                .onDrop(of: [.plainText], isTargeted: Binding(get: { model.dropTarget == index },
                                                              set: { model.dropTarget = $0 ? index : (model.dropTarget == index ? nil : model.dropTarget) })) { providers in
                    guard let p = providers.first else { return false }
                    _ = p.loadObject(ofClass: NSString.self) { obj, _ in
                        guard let s = obj as? String else { return }
                        Task { @MainActor in
                            if s.hasPrefix("slot:"), let from = Int(s.dropFirst(5)) {
                                model.swap(from, index)
                            } else if let spec = TileSpec.fromDrag(s) {
                                model.assign(spec, to: index)
                                model.selected = index
                            }
                        }
                    }
                    return true
                }
        }
    }
}

struct TargetDrag: ViewModifier {
    let snapshot: Bool
    let payload: String
    func body(content: Content) -> some View {
        if snapshot { content } else { content.onDrag { NSItemProvider(object: payload as NSString) } }
    }
}

func kindName(_ s: TileSpec) -> String {
    switch s.kind {
    case "recent": s.source == "codex" ? "Wichtigste Codex-Sitzung" : "Wichtigste Claude-Sitzung"
    case "session": "Sitzung"
    case "app": "App"
    case "shortcut": "Kurzbefehl"
    case "url": "Link"
    default: "Frei"
    }
}

func kindIcon(_ s: TileSpec) -> String {
    switch s.kind {
    case "recent": "sparkles"
    case "session": "terminal"
    case "app": "app"
    case "shortcut": "bolt"
    case "url": "link"
    default: "plus"
    }
}

struct TileInspector: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        let i = model.selected
        let spec = model.tiles[i]
        VStack(alignment: .leading, spacing: 14) {
            HStack(alignment: .firstTextBaseline) {
                CardTitle("Kachel \(i + 1)")
                Text(kindName(spec)).font(Ink.font(13, 480)).foregroundStyle(Ink.dim)
                Spacer()
            }
            if spec.kind == "empty" {
                Hint("Wähle rechts ein Ziel oder zieh es auf die Kachel. Leere Kacheln bleiben auf dem Deck dunkel.")
            } else {
                GlassField(placeholder: "Eigener Titel (optional)", text: $model.tiles[i].label, snapshot: model.snapshot) { model.save() }
                    .onChange(of: model.tiles[i].label) { _, _ in model.labelChanged() }
                if spec.kind == "recent" {
                    Hint("Zeigt immer die Sitzung, die dich gerade am meisten braucht: wartend vor arbeitend vor fertig.")
                }
                HStack(spacing: 10) {
                    PillButton(title: model.testing ? "Wechsle …" : "Am Mac testen", icon: "play.fill", compact: true) { model.test(spec) }
                        .keyboardShortcut("t").disabled(model.testing)
                    PillButton(title: "Leeren", icon: "xmark", compact: true) { model.clear(i) }
                    Spacer()
                }
                if !model.testResult.isEmpty {
                    HStack(alignment: .top, spacing: 8) {
                        Image(systemName: model.testOK == true ? "checkmark.circle.fill" : model.testOK == false ? "exclamationmark.circle.fill" : "clock")
                            .foregroundStyle(model.testOK == true ? Ink.mint : model.testOK == false ? Ink.error : Ink.dim)
                        Text(model.testResult).font(Ink.font(13, 500)).foregroundStyle(model.testOK == false ? Ink.error : Ink.text)
                            .fixedSize(horizontal: false, vertical: true)
                    }
                }
            }
            Text("⌥1–4 wählt eine Kachel · ⌘← ⌘→ verschiebt · ⌘T testet · ⌘Z nimmt zurück")
                .font(Ink.font(11.5, 460)).foregroundStyle(Ink.dim)
        }
        .card(20)
    }
}

/// Everything a tile can open, grouped; click puts it on the selected tile, drag puts it anywhere.
struct TargetPicker: View {
    @ObservedObject var model: DeskModel
    private var query: String { model.query }

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            VStack(alignment: .leading, spacing: 4) {
                CardTitle("Ziele")
                Text("Klick legt es auf Kachel \(model.selected + 1).").font(Ink.font(12.5, 460)).foregroundStyle(Ink.dim)
            }
            HStack(spacing: 8) {
                Image(systemName: "magnifyingglass").font(.system(size: 12)).foregroundStyle(Ink.dim)
                if model.snapshot {
                    Text("Suchen").foregroundStyle(Ink.dim).frame(maxWidth: .infinity, alignment: .leading)
                } else {
                    TextField("Suchen", text: $model.query).textFieldStyle(.plain)
                }
            }
            .font(Ink.font(13.5, 470))
            .padding(.horizontal, 12).frame(height: 34)
            .well(12)

            group("Automatisch", [
                Target(spec: .recent("claude"), title: "Wichtigste Claude-Sitzung", detail: "", icon: "sparkles"),
                Target(spec: .recent("codex"), title: "Wichtigste Codex-Sitzung", detail: "", icon: "sparkles"),
            ])
            group("Sitzungen", model.sessions.sorted { rank($0.state) > rank($1.state) }.map {
                Target(spec: .session($0.id), title: $0.title, detail: $0.project, icon: "terminal", state: $0.state)
            }, empty: "Gerade keine offene Sitzung.")
            group("Apps", model.apps.map { Target(spec: .app($0.bundle, $0.name), title: $0.name, detail: "", icon: "app") },
                  trailing: AnyView(Button { model.chooseApp(for: model.selected) } label: {
                      HStack(spacing: 10) {
                          Image(systemName: "plus").font(.system(size: 11.5, weight: .semibold)).frame(width: 18)
                          Text("Andere App wählen …").font(Ink.font(13.5, 520))
                          Spacer()
                      }
                      .foregroundStyle(Ink.amber)
                      .padding(.horizontal, 8).frame(height: 32).contentShape(Rectangle())
                  }.buttonStyle(.plain)))
            group("Kurzbefehle", (model.shortcuts ?? []).map { Target(spec: .shortcut($0), title: $0, detail: "", icon: "bolt") },
                  empty: model.shortcuts == nil ? "Lädt …" : "Keine Kurzbefehle gefunden.")
            VStack(alignment: .leading, spacing: 8) {
                Text("Link").font(Ink.font(12.5, 560)).foregroundStyle(Ink.dim)
                HStack(spacing: 8) {
                    GlassField(placeholder: "https://… oder claude://…", text: $model.link, snapshot: model.snapshot) { addLink() }
                    PillButton(title: "Ablegen", compact: true) { addLink() }.disabled(URL(string: model.link)?.scheme == nil)
                }
            }
        }
        .card(20)
    }

    private func rank(_ s: String) -> Int { ["WAIT": 3, "WORK": 2, "DONE": 1][s] ?? 0 }

    private func addLink() {
        guard URL(string: model.link)?.scheme != nil else { return }
        model.assign(.link(model.link), to: model.selected)
        model.link = ""
    }

    private func group(_ title: String, _ all: [Target], empty: String? = nil, trailing: AnyView? = nil) -> some View {
        let q = query.trimmingCharacters(in: .whitespaces)
        let hits = q.isEmpty ? all : all.filter { $0.title.localizedCaseInsensitiveContains(q) || $0.detail.localizedCaseInsensitiveContains(q) }
        let limit = q.isEmpty ? 3 : 12
        return Group {
            if !(hits.isEmpty && !q.isEmpty) {
                VStack(alignment: .leading, spacing: 4) {
                    HStack {
                        Text(title).font(Ink.font(12.5, 560)).foregroundStyle(Ink.dim)
                        Spacer()
                        if hits.count > limit {
                            Text("\(hits.count - limit) weitere – suchen").font(Ink.font(11.5, 460)).foregroundStyle(Ink.dim)
                        }
                    }
                    .padding(.bottom, 2)
                    if hits.isEmpty, let empty {
                        Text(empty).font(Ink.font(13, 460)).foregroundStyle(Ink.dim).padding(.vertical, 4)
                    }
                    ForEach(hits.prefix(limit)) { t in TargetRow(model: model, target: t) }
                    if let trailing { trailing }
                }
            }
        }
    }
}

struct Target: Identifiable {
    var id: String { spec.dragText + title }
    let spec: TileSpec
    let title: String
    let detail: String
    let icon: String
    var state: String? = nil
}

struct TargetRow: View {
    @ObservedObject var model: DeskModel
    let target: Target
    private var hover: Bool { model.hovered == target.id }

    var body: some View {
        let current = model.tiles[model.selected] == target.spec
        Button { model.assign(target.spec, to: model.selected) } label: {
            HStack(spacing: 10) {
                Image(systemName: target.icon).font(.system(size: 11.5, weight: .medium)).foregroundStyle(Ink.dim).frame(width: 18)
                ViewThatFits(in: .horizontal) {
                    HStack(spacing: 8) {
                        Text(target.title).font(Ink.font(13.5, 520)).lineLimit(1).fixedSize()
                        if !target.detail.isEmpty {
                            Text(target.detail).font(Ink.font(12, 460)).foregroundStyle(Ink.dim).lineLimit(1).fixedSize()
                        }
                    }
                    Text(target.title).font(Ink.font(13.5, 520)).lineLimit(1)
                }
                .help(target.detail)
                Spacer(minLength: 6)
                if let s = target.state, s == "WAIT" || s == "WORK" {
                    Dot(color: Ink.state(s), size: 6)
                }
                if current { Image(systemName: "checkmark").font(.system(size: 11, weight: .bold)).foregroundStyle(Ink.amber) }
            }
            .padding(.horizontal, 8).frame(height: 32)
            .background(RoundedRectangle(cornerRadius: 9, style: .continuous).fill(Ink.veil(hover ? 0.07 : 0)))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .onHover { model.hovered = $0 ? target.id : (hover ? nil : model.hovered) }
        .modifier(TargetDrag(snapshot: model.snapshot, payload: target.spec.dragText))
        .help("Klick: auf Kachel \(model.selected + 1) legen · ziehen: auf eine beliebige Kachel")
    }
}
