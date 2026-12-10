import SwiftUI

struct ClockPane: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        VStack(alignment: .leading, spacing: 24) {
            PaneTitle(title: "Uhr", subtitle: "Ruht das Deck, zeigt es die Uhr. Seitlich wischen wechselt dort die Szene.")
            HStack(alignment: .top, spacing: 22) {
                DeckPreview(model: model, page: .clock)
                VStack(alignment: .leading, spacing: 18) {
                    VStack(alignment: .leading, spacing: 4) {
                        Text("Szene").font(Ink.font(13, 520)).foregroundStyle(Ink.dim)
                        Text(sceneNames.indices.contains(model.scene) ? sceneNames[model.scene] : "Szene \(model.scene + 1)").font(Ink.font(24, 620))
                    }
                    VStack(alignment: .leading, spacing: 8) {
                        Text("Uhr erscheint nach").font(Ink.font(13, 520)).foregroundStyle(Ink.dim)
                        Chips(options: (model.saverSeconds == 30 ? [(30, "30 s")] : []) + [(60, "1 min"), (120, "2 min"), (300, "5 min"), (0, "nie")],
                              selection: Binding(get: { model.saverSeconds }, set: { model.setSaver($0) }))
                    }
                    HStack {
                        VStack(alignment: .leading, spacing: 2) {
                            Text("Bewegung reduzieren").font(Ink.font(14, 560))
                            Text("Szenen stehen still").font(Ink.font(12.5, 460)).foregroundStyle(Ink.dim)
                        }
                        Spacer()
                        Switch(on: Binding(get: { model.reduceMotion }, set: { model.setReduceMotion($0) }), label: "Bewegung reduzieren")
                    }
                    PillButton(title: "Jetzt aufs Deck", icon: "arrow.up.forward", compact: true) { model.show(.clock) }
                }
                .card(20)
            }
            SceneGallery(model: model)
        }
    }
}

struct SceneGallery: View {
    @ObservedObject var model: DeskModel
    private let columns = Array(repeating: GridItem(.flexible(), spacing: 14), count: 5)

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack {
                CardTitle("Szenen")
                Spacer()
                Text("← → wechselt").font(Ink.font(12, 460)).foregroundStyle(Ink.dim)
            }
            LazyVGrid(columns: columns, spacing: 16) {
                ForEach(sceneNames.indices, id: \.self) { n in
                    SceneThumb(model: model, scene: n)
                }
            }
        }
        .card(20)
        .background(keys)
    }

    private var keys: some View {
        ZStack {
            Button("") { model.setScene((model.scene + sceneNames.count - 1) % sceneNames.count) }.keyboardShortcut(.leftArrow, modifiers: [])
            Button("") { model.setScene((model.scene + 1) % sceneNames.count) }.keyboardShortcut(.rightArrow, modifiers: [])
        }
        .opacity(0).allowsHitTesting(false).accessibilityHidden(true)
    }
}

/// A still of one scene, drawn by the firmware renderer; cached per minute.
@MainActor private var thumbs: [String: CGImage] = [:]

struct SceneThumb: View {
    @ObservedObject var model: DeskModel
    let scene: Int

    var body: some View {
        let on = model.scene == scene
        Button { model.setScene(scene) } label: {
            VStack(alignment: .leading, spacing: 8) {
                Group {
                    if let image { Image(decorative: image, scale: 1).resizable().interpolation(.high).aspectRatio(480.0 / 272.0, contentMode: .fit) }
                    else { RoundedRectangle(cornerRadius: 12).fill(.white.opacity(0.05)).aspectRatio(480.0 / 272.0, contentMode: .fit) }
                }
                .clipShape(RoundedRectangle(cornerRadius: 12, style: .continuous))
                .overlay(RoundedRectangle(cornerRadius: 12, style: .continuous).strokeBorder(on ? Ink.amber : .white.opacity(0.1), lineWidth: on ? 2 : 1))
                .shadow(color: on ? Ink.amber.opacity(0.35) : .clear, radius: 10)
                HStack(spacing: 6) {
                    Text(sceneNames[scene]).font(Ink.font(13, on ? 620 : 500)).foregroundStyle(on ? Ink.text : Ink.dim)
                    Spacer()
                    if on { Image(systemName: "checkmark").font(.system(size: 10.5, weight: .bold)).foregroundStyle(Ink.amber) }
                }
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(PressStyle())
        .accessibilityLabel("Szene \(sceneNames[scene])")
        .accessibilityAddTraits(on ? .isSelected : [])
    }

    private var image: CGImage? {
        let minute = Int(Date().timeIntervalSince1970 / 60)
        let key = "\(scene)-\(minute)-\(model.reduceMotion)"
        if let hit = thumbs[key] { return hit }
        // a fixed moment, so every scene is caught mid-motion rather than at its start
        guard let img = renderDeck(model, page: .clock, ms: 41_000, scene: scene) else { return nil }
        thumbs = thumbs.filter { !$0.key.hasPrefix("\(scene)-") }
        thumbs[key] = img
        return img
    }
}
