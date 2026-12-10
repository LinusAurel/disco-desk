import SwiftUI

/// Darstellung: the look of deck and app, when it turns to night, and where the sun is reckoned.
struct LookPane: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        VStack(alignment: .leading, spacing: 24) {
            HStack(alignment: .top) {
                PaneTitle(title: "Darstellung", subtitle: "Wie Deck und App aussehen. Jede Änderung gilt sofort auf beiden.")
                Spacer()
                if model.canUndo {
                    PillButton(title: "Rückgängig", icon: "arrow.uturn.backward", compact: true) { model.undo() }
                        .keyboardShortcut("z")
                }
            }
            styleCard
            HStack(alignment: .top, spacing: 22) {
                VStack(alignment: .leading, spacing: 22) {
                    DayNightCard(model: model)
                    PresenceCard()
                }
                .frame(width: 400)
                PlaceCard(model: model)
            }
            if !model.message.isEmpty {
                Text(model.message).font(Ink.font(13, 520)).foregroundStyle(Ink.error)
            }
        }
    }

    private var styleCard: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack {
                CardTitle("Stil")
                Spacer()
                Text("Gilt für Deck und App").font(Ink.font(12, 460)).foregroundStyle(Ink.dim)
            }
            HStack(alignment: .top, spacing: 16) {
                DeckThumb(image: renderDeck(model, page: .start, theme: 1), name: "Braun",
                          detail: "hell am Tag, dunkel in der Nacht", on: model.theme == "braun") { model.setTheme("braun") }
                    .frame(width: 330).accessibilityLabel("Stil Braun")
                DeckThumb(image: renderDeck(model, page: .start, theme: 0), name: "Nachtglas",
                          detail: "dunkles Glas, zehn Szenen", on: model.theme == "nachtglas") { model.setTheme("nachtglas") }
                    .frame(width: 330).accessibilityLabel("Stil Nachtglas")
                Spacer(minLength: 0)
            }
        }
        .card(20)
    }
}

struct DayNightCard: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        let a = model.status?.appearance
        // the host's times belong to the place it reckoned with; after a change they are stale until it writes again
        let sun = a.flatMap { $0.location == model.location.name && !$0.sunrise.isEmpty ? $0 : nil }
        VStack(alignment: .leading, spacing: 16) {
            VStack(alignment: .leading, spacing: 3) {
                CardTitle("Tag und Nacht")
                Text(model.theme == "nachtglas" ? "Gilt für Braun. Nachtglas bleibt immer dunkel." : "Braun wechselt zwischen hellem und dunklem Grund.")
                    .font(Ink.font(12.5, 470)).foregroundStyle(Ink.dim)
            }
            Chips(options: [("auto", "Automatisch"), ("day", "Immer Tag"), ("night", "Immer Nacht")],
                  selection: Binding(get: { model.appearance }, set: { model.setAppearance($0) }))
            if model.appearance == "auto" {
                if let sun {
                    HStack(alignment: .top, spacing: 28) {
                        value("Aufgang", sun.sunrise)
                        value("Untergang", sun.sunset)
                        VStack(alignment: .leading, spacing: 4) {
                            Caption("Ort")
                            Text(sun.location).font(Ink.font(17, 600)).lineLimit(1).padding(.top, 8)
                        }
                        Spacer(minLength: 0)
                    }
                    .help("Von Untergang bis Aufgang ist Nacht.")
                } else {
                    VStack(alignment: .leading, spacing: 4) {
                        Caption("Ort")
                        Text(model.location.name).font(Ink.font(20, 620))
                    }
                    Hint("Auf- und Untergang stehen hier, sobald der Hostdienst sie berechnet hat. Bis dahin folgt die App dem Mac.")
                }
            }
            Rectangle().fill(Ink.rule).frame(height: 1)
            HStack(spacing: 9) {
                Image(systemName: model.night ? "moon" : "sun.max").font(.system(size: 13, weight: .medium)).foregroundStyle(Ink.dim).frame(width: 18)
                Text(model.night ? "Jetzt Nacht" : "Jetzt Tag").font(Ink.font(13.5, 600))
                Spacer()
                Text(model.theme == "nachtglas" ? "Nachtglas" : model.night ? "Braun Nacht" : "Braun Tag")
                    .font(Ink.font(12.5, 480)).foregroundStyle(Ink.dim)
            }
        }
        .card(20)
    }

    private func value(_ label: String, _ v: String) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            Caption(label)
            Text(v).font(Ink.numeral(30, 260))
        }
    }
}

/// Dock, menu bar or both: a setting of this Mac app only, so it is not in deck.json.
struct PresenceCard: View {
    @AppStorage(Presence.key) private var presence = Presence.dock.rawValue

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            VStack(alignment: .leading, spacing: 3) {
                CardTitle("App anzeigen")
                Text(presence == Presence.menu.rawValue
                     ? "Nur in der Menüleiste. Dort öffnest du das Fenster wieder."
                     : "Wo Disco Desk erscheint, solange es läuft.")
                    .font(Ink.font(12.5, 470)).foregroundStyle(Ink.dim).fixedSize(horizontal: false, vertical: true)
            }
            Chips(options: Presence.allCases.map { ($0.rawValue, $0.label) }, selection: $presence)
        }
        .card(20)
    }
}

struct PlaceCard: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            VStack(alignment: .leading, spacing: 3) {
                CardTitle("Ort")
                Text("Für Sonnenauf- und -untergang. Die App fragt nicht nach deinem Standort.")
                    .font(Ink.font(12.5, 470)).foregroundStyle(Ink.dim).fixedSize(horizontal: false, vertical: true)
            }
            HStack(alignment: .firstTextBaseline, spacing: 10) {
                Text(model.location.name).font(Ink.font(20, 620)).lineLimit(1)
                Text(model.location.coordinates).font(Ink.numeral(12.5, 400)).foregroundStyle(Ink.dim)
            }
            HStack(spacing: 8) {
                GlassField(placeholder: "Stadt suchen", text: $model.placeQuery, snapshot: model.snapshot) { model.searchPlaces() }
                PillButton(title: model.placeSearching ? "Sucht …" : "Suchen", compact: true) { model.searchPlaces() }
                    .disabled(model.placeQuery.trimmingCharacters(in: .whitespaces).isEmpty || model.placeSearching)
            }
            if !model.places.isEmpty {
                VStack(spacing: 0) {
                    ForEach(Array(model.places.prefix(5).enumerated()), id: \.element.id) { n, p in
                        if n > 0 { Rectangle().fill(Ink.rule).frame(height: 1) }
                        PlaceRow(model: model, place: p)
                    }
                }
            }
            if !model.placeMessage.isEmpty {
                Text(model.placeMessage).font(Ink.font(12.5, 500)).foregroundStyle(Ink.error).fixedSize(horizontal: false, vertical: true)
            }
        }
        .card(20)
    }
}

struct PlaceRow: View {
    @ObservedObject var model: DeskModel
    let place: Place
    private var hover: Bool { model.hovered == "place:" + place.id }

    var body: some View {
        Button { model.setLocation(place) } label: {
            HStack(spacing: 10) {
                Image(systemName: "mappin").font(.system(size: 11.5, weight: .medium)).foregroundStyle(Ink.dim).frame(width: 18)
                VStack(alignment: .leading, spacing: 1) {
                    Text(place.name).font(Ink.font(13.5, 560)).lineLimit(1)
                    Text([place.detail, place.coordinates].filter { !$0.isEmpty }.joined(separator: " · "))
                        .font(Ink.font(12, 460)).foregroundStyle(Ink.dim).lineLimit(1)
                }
                Spacer(minLength: 6)
                Image(systemName: "arrow.turn.down.left").font(.system(size: 10.5, weight: .medium)).foregroundStyle(Ink.dim).opacity(hover ? 1 : 0)
            }
            .padding(.horizontal, 8).frame(height: 46)
            .background(RoundedRectangle(cornerRadius: 9, style: .continuous).fill(Ink.veil(hover ? 0.07 : 0)))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .onHover { model.hovered = $0 ? "place:" + place.id : (hover ? nil : model.hovered) }
        .help("Als Ort übernehmen")
    }
}
