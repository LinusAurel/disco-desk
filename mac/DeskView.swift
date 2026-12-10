import SwiftUI

struct DeskView: View {
    @ObservedObject var model: DeskModel


    private let saverOptions = [30, 60, 120, 300, 0]
    private let focusOptions = [15, 25, 45, 50]

    var body: some View {
        VStack(spacing: 0) {
            header
            Rectangle().fill(Palette.line).frame(height: 1)
            ScrollView {
                VStack(alignment: .leading, spacing: 16) {
                    Picker("Bereich",selection:$model.section) {
                        Label("Tasten",systemImage:"square.grid.2x2").tag(0)
                        Label("Ambient",systemImage:"sparkles").tag(1)
                    }.pickerStyle(.segmented).frame(maxWidth:280)
                    if model.section==1 { SceneGallery(model:model) } else {
                    HStack(alignment: .top, spacing: 16) {
                        previewPanel
                            .frame(width: 330)
                        editorPanel
                            .frame(maxWidth: .infinity)
                    }
                    }
                    optionsPanel
                }
                .padding(20)
            }
            Rectangle().fill(Palette.line).frame(height: 1)
            footer
        }
        .background(Palette.bg)
        .frame(minWidth: 780, minHeight: 545)
        .preferredColorScheme(.dark)
        .tint(Palette.amber)
    }

    // MARK: Header

    private var header: some View {
        HStack(spacing: 12) {
            Image(systemName: "square.grid.2x2.fill")
                .font(.title2)
                .foregroundStyle(Palette.amber)
            VStack(alignment: .leading, spacing: 2) {
                Text("Disco Desk")
                    .font(.title3.weight(.semibold))
                    .foregroundStyle(Palette.text)
                Text("Aktionstasten, Fokus-Timer und Bildschirmschoner")
                    .font(.caption)
                    .foregroundStyle(Palette.muted)
            }
            Spacer(minLength: 12)
            ConnectionBadge(
                connected: model.connected,
                devicePage: model.devicePage,
                lastSeen: model.lastSeen
            )
        }
        .padding(.horizontal, 20)
        .padding(.vertical, 14)
        .background(Palette.panel)
    }

    // MARK: Preview

    private var previewPanel: some View {
        VStack(alignment: .leading, spacing: 12) {
            SectionTitle(
                title: "Vorschau",
                subtitle: "Entwurf der vier Tasten. Klicke auf eine Taste, um sie zu bearbeiten."
            )
            LazyVGrid(
                columns: [GridItem(.flexible(), spacing: 10), GridItem(.flexible(), spacing: 10)],
                spacing: 10
            ) {
                ForEach(model.drafts.indices, id: \.self) { i in
                    let action = model.drafts[i]
                    SlotTile(
                        number: i + 1,
                        title: action.label.isEmpty ? (action.shortcut.isEmpty ? defaultLabel(i) : action.shortcut) : action.label,
                        detail: action.shortcut.isEmpty
                            ? "Werksfunktion: \(defaultLabel(i))"
                            : "Kurzbefehl: \(action.shortcut)",
                        usesFallback: action.shortcut.isEmpty,
                        isSelected: model.selected == i
                    ) {
                        model.selected = i
                    }
                }
            }
        }
        .modifier(PanelStyle())
    }

    // MARK: Editor

    @ViewBuilder
    private var editorPanel: some View {
        VStack(alignment: .leading, spacing: 14) {
            if model.drafts.indices.contains(model.selected) {
                let i = model.selected
                SectionTitle(
                    title: "Taste \(i + 1) bearbeiten",
                    subtitle: "Werksbelegung: \(defaultLabel(i))"
                )

                FieldBlock(title: "Beschriftung") {
                    TextField("z. B. \(defaultLabel(i))", text: $model.drafts[i].label)
                        .textFieldStyle(.roundedBorder)
                }

                FieldBlock(title: "Kurzbefehl auswählen") {
                    HStack(spacing: 8) {
                        Picker("Kurzbefehl", selection: $model.drafts[i].shortcut) {
                            Text("Werksfunktion verwenden").tag("")
                            Divider()
                            ForEach(shortcutOptions(current: model.drafts[i].shortcut), id: \.self) { name in
                                Text(name).tag(name)
                            }
                        }
                        .labelsHidden()
                        .frame(maxWidth: .infinity)

                        Button {
                            model.refreshShortcuts()
                        } label: {
                            Image(systemName: "arrow.clockwise")
                        }
                        .help("Kurzbefehle dieses Macs neu laden")
                        .accessibilityLabel("Kurzbefehle neu laden")
                    }
                }

                FieldBlock(title: "Oder Namen eingeben") {
                    TextField("Name genau wie in der Kurzbefehle-App", text: $model.drafts[i].shortcut)
                        .textFieldStyle(.roundedBorder)
                }

                shortcutHint(for: i)
            } else {
                SectionTitle(title: "Keine Taste ausgewählt", subtitle: "Wähle links eine Taste aus.")
            }
        }
        .frame(maxWidth: .infinity, alignment: .topLeading)
        .modifier(PanelStyle())
    }

    @ViewBuilder
    private func shortcutHint(for i: Int) -> some View {
        let shortcut = model.drafts[i].shortcut
        if shortcut.isEmpty {
            HintRow(
                symbol: "gearshape",
                color: Palette.muted,
                text: "Ohne Kurzbefehl führt die Taste ihre Werksfunktion „\(defaultLabel(i))“ aus."
            )
        } else if !model.shortcuts.contains(shortcut) {
            HintRow(
                symbol: "exclamationmark.triangle.fill",
                color: Palette.amber,
                text: "„\(shortcut)“ steht nicht in der Liste der Kurzbefehle dieses Macs."
            )
        } else {
            HintRow(
                symbol: "checkmark.circle.fill",
                color: Palette.ok,
                text: "Kurzbefehl auf diesem Mac gefunden."
            )
        }
        if model.shortcuts.isEmpty {
            HintRow(
                symbol: "info.circle",
                color: Palette.muted,
                text: "Keine Kurzbefehle gefunden. Du kannst den Namen trotzdem eingeben."
            )
        }
    }

    // MARK: Options

    private var optionsPanel: some View {
        HStack(alignment: .top, spacing: 16) {
            VStack(alignment: .leading, spacing: 10) {
                Label("Fokus-Timer", systemImage: "timer")
                    .font(.headline)
                    .foregroundStyle(Palette.text)
                Picker("Fokus-Timer", selection: $model.focusMinutes) {
                    ForEach(focusOptions, id: \.self) { minutes in
                        Text("\(minutes) Min.").tag(minutes)
                    }
                }
                .pickerStyle(.segmented)
                .labelsHidden()
                Text("Dauer einer Fokus-Sitzung.")
                    .font(.caption)
                    .foregroundStyle(Palette.muted)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .modifier(PanelStyle())

            VStack(alignment: .leading, spacing: 10) {
                Label("Bildschirmschoner", systemImage: "moon.stars")
                    .font(.headline)
                    .foregroundStyle(Palette.text)
                Picker("Bildschirmschoner", selection: $model.saverSeconds) {
                    ForEach(saverOptions, id: \.self) { seconds in
                        Text(saverLabel(seconds)).tag(seconds)
                    }
                }
                .pickerStyle(.segmented)
                .labelsHidden()
                Text(model.saverSeconds == 0
                     ? "Der Bildschirmschoner ist ausgeschaltet."
                     : "Startet nach \(saverLabel(model.saverSeconds)) ohne Eingabe.")
                    .font(.caption)
                    .foregroundStyle(Palette.muted)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .modifier(PanelStyle())
        }
    }

    // MARK: Footer

    private var footer: some View {
        HStack(spacing: 12) {
            statusView
            if !model.message.isEmpty {
                Text(model.message)
                    .font(.callout)
                    .foregroundStyle(Palette.muted)
                    .lineLimit(2)
                    .truncationMode(.tail)
                    .help(model.message)
            }
            Spacer(minLength: 12)
            Button("Verwerfen") {
                model.revert()
            }
            .disabled(!model.dirty)
            .keyboardShortcut(.cancelAction)

            Button {
                model.save()
            } label: {
                Label("Speichern", systemImage: "square.and.arrow.down")
            }
            .buttonStyle(.borderedProminent)
            .keyboardShortcut("s", modifiers: .command)
            .disabled(!model.dirty)
        }
        .padding(.horizontal, 20)
        .padding(.vertical, 12)
        .background(Palette.panel)
    }

    @ViewBuilder
    private var statusView: some View {
        if model.dirty {
            Label("Ungespeicherte Änderungen", systemImage: "pencil.circle.fill")
                .foregroundStyle(Palette.amber)
                .font(.callout.weight(.medium))
                .fixedSize()
        } else if model.applied {
            Label("Vom Gerät übernommen", systemImage: "checkmark.circle.fill")
                .foregroundStyle(Palette.ok)
                .font(.callout.weight(.medium))
                .fixedSize()
        } else {
            Label("Wartet auf Bestätigung des Geräts", systemImage: "clock")
                .foregroundStyle(Palette.muted)
                .font(.callout.weight(.medium))
                .fixedSize()
        }
    }

    // MARK: Helpers

    private func defaultLabel(_ i: Int) -> String {
        model.defaults.indices.contains(i) ? model.defaults[i] : "Taste \(i + 1)"
    }

    private func shortcutOptions(current: String) -> [String] {
        var seen = Set<String>()
        var result: [String] = []
        for name in model.shortcuts where !name.isEmpty && seen.insert(name).inserted {
            result.append(name)
        }
        if !current.isEmpty && !seen.contains(current) {
            result.append(current)
        }
        return result
    }

    private func saverLabel(_ seconds: Int) -> String {
        switch seconds {
        case 0: return "Aus"
        case ..<60: return "\(seconds) s"
        default: return "\(seconds / 60) Min."
        }
    }
}

// MARK: - Palette

private enum Palette {
    static let bg = Color(red: 0.055, green: 0.078, blue: 0.137)
    static let panel = Color(red: 0.078, green: 0.110, blue: 0.188)
    static let tile = Color(red: 0.102, green: 0.141, blue: 0.235)
    static let line = Color(red: 0.180, green: 0.227, blue: 0.333)
    static let text = Color(red: 0.925, green: 0.937, blue: 0.957)
    static let muted = Color(red: 0.600, green: 0.650, blue: 0.740)
    static let amber = Color(red: 1.000, green: 0.722, blue: 0.259)
    static let ok = Color(red: 0.400, green: 0.820, blue: 0.560)
    static let off = Color(red: 0.950, green: 0.420, blue: 0.420)
}

// MARK: - Supporting views

private struct PanelStyle: ViewModifier {
    func body(content: Content) -> some View {
        content
            .padding(16)
            .background(RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Palette.panel))
            .overlay(
                RoundedRectangle(cornerRadius: 14, style: .continuous)
                    .strokeBorder(Palette.line, lineWidth: 1)
            )
    }
}

private struct SectionTitle: View {
    let title: String
    let subtitle: String

    var body: some View {
        VStack(alignment: .leading, spacing: 3) {
            Text(title)
                .font(.headline)
                .foregroundStyle(Palette.text)
            Text(subtitle)
                .font(.caption)
                .foregroundStyle(Palette.muted)
                .fixedSize(horizontal: false, vertical: true)
        }
    }
}

private struct FieldBlock<Content: View>: View {
    let title: String
    @ViewBuilder let content: () -> Content

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title)
                .font(.caption.weight(.semibold))
                .foregroundStyle(Palette.muted)
            content()
        }
    }
}

private struct HintRow: View {
    let symbol: String
    let color: Color
    let text: String

    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 6) {
            Image(systemName: symbol)
                .foregroundStyle(color)
            Text(text)
                .foregroundStyle(Palette.muted)
                .fixedSize(horizontal: false, vertical: true)
        }
        .font(.caption)
    }
}

private struct ConnectionBadge: View {
    let connected: Bool
    let devicePage: String
    let lastSeen: String

    var body: some View {
        VStack(alignment: .trailing, spacing: 4) {
            HStack(spacing: 6) {
                Circle()
                    .fill(connected ? Palette.ok : Palette.off)
                    .frame(width: 8, height: 8)
                Text(connected ? "Verbunden" : "Nicht verbunden")
                    .font(.callout.weight(.semibold))
                    .foregroundStyle(Palette.text)
            }
            .padding(.horizontal, 10)
            .padding(.vertical, 5)
            .background(Capsule().fill(Palette.tile))
            .overlay(Capsule().strokeBorder(connected ? Palette.ok.opacity(0.5) : Palette.off.opacity(0.5), lineWidth: 1))

            if !devicePage.isEmpty || !lastSeen.isEmpty {
                HStack(spacing: 10) {
                    if !devicePage.isEmpty {
                        Text("Seite: \(devicePage)")
                    }
                    if !lastSeen.isEmpty {
                        Text("Zuletzt gesehen: \(lastSeen)")
                    }
                }
                .font(.caption)
                .foregroundStyle(Palette.muted)
                .lineLimit(1)
            }
        }
        .accessibilityElement(children: .combine)
    }
}

private struct SlotTile: View {
    let number: Int
    let title: String
    let detail: String
    let usesFallback: Bool
    let isSelected: Bool
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            VStack(alignment: .leading, spacing: 8) {
                HStack {
                    Text("\(number)")
                        .font(.caption.weight(.bold).monospacedDigit())
                        .foregroundStyle(isSelected ? Palette.bg : Palette.text)
                        .frame(width: 22, height: 22)
                        .background(Circle().fill(isSelected ? Palette.amber : Palette.line))
                    Spacer()
                    Image(systemName: usesFallback ? "gearshape" : "command")
                        .foregroundStyle(usesFallback ? Palette.muted : Palette.amber)
                }
                Spacer(minLength: 0)
                Text(title.isEmpty ? "Ohne Beschriftung" : title)
                    .font(.headline)
                    .foregroundStyle(title.isEmpty ? Palette.muted : Palette.text)
                    .lineLimit(2)
                    .minimumScaleFactor(0.8)
                Text(detail)
                    .font(.caption)
                    .foregroundStyle(Palette.muted)
                    .lineLimit(2)
            }
            .padding(12)
            .frame(maxWidth: .infinity, minHeight: 116, alignment: .topLeading)
            .background(RoundedRectangle(cornerRadius: 12, style: .continuous).fill(Palette.tile))
            .overlay(
                RoundedRectangle(cornerRadius: 12, style: .continuous)
                    .strokeBorder(isSelected ? Palette.amber : Palette.line, lineWidth: isSelected ? 2 : 1)
            )
            .contentShape(RoundedRectangle(cornerRadius: 12, style: .continuous))
        }
        .buttonStyle(.plain)
        .accessibilityLabel("Taste \(number): \(title.isEmpty ? "Ohne Beschriftung" : title), \(detail)")
        .accessibilityAddTraits(isSelected ? .isSelected : [])
    }
}
