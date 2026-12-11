import SwiftUI

struct ClockPane: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        VStack(alignment: .leading, spacing: 24) {
            PaneTitle(title: "Uhr")
            HStack(alignment: .top, spacing: 22) {
                DeckPreview(model: model, page: .clock)
                VStack(alignment: .leading, spacing: 18) {
                    VStack(alignment: .leading, spacing: 4) {
                        Caption("Zifferblatt")
                        Text(faceNames[model.face])
                            .font(Ink.font(24, 620))
                    }
                    VStack(alignment: .leading, spacing: 8) {
                        Caption("Uhr erscheint nach")
                        Chips(options: (model.saverSeconds == 30 ? [(30, "30 s")] : []) + [(60, "1 min"), (120, "2 min"), (300, "5 min"), (0, "nie")],
                              selection: Binding(get: { model.saverSeconds }, set: { model.setSaver($0) }))
                    }
                    HStack {
                        VStack(alignment: .leading, spacing: 2) {
                            Text("Bewegung reduzieren").font(Ink.font(14, 560))
                            Text("Keine Übergänge").font(Ink.font(12.5, 460)).foregroundStyle(Ink.dim)
                        }
                        Spacer()
                        Switch(on: Binding(get: { model.reduceMotion }, set: { model.setReduceMotion($0) }), label: "Bewegung reduzieren")
                    }
                    PillButton(title: "Jetzt aufs Deck", icon: "arrow.up.forward", compact: true) { model.show(.clock) }
                }
                .card(20)
            }
            FaceGallery(model: model)
        }
    }
}

/// The two clock faces, side by side; the deck switches between them by swiping.
struct FaceGallery: View {
    @ObservedObject var model: DeskModel

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack {
                CardTitle("Zifferblätter")
                Spacer()
                Text("← → wechselt").font(Ink.font(12, 460)).foregroundStyle(Ink.dim)
            }
            HStack(alignment: .top, spacing: 16) {
                ForEach(faceNames.indices, id: \.self) { n in
                    FaceThumb(model: model, face: n).frame(width: 300)
                }
                Spacer(minLength: 0)
            }
        }
        .card(20)
        .background(keys)
    }

    private var keys: some View {
        ZStack {
            Button("") { model.setFace((model.face + faceNames.count - 1) % faceNames.count) }.keyboardShortcut(.leftArrow, modifiers: [])
            Button("") { model.setFace((model.face + 1) % faceNames.count) }.keyboardShortcut(.rightArrow, modifiers: [])
        }
        .opacity(0).allowsHitTesting(false).accessibilityHidden(true)
    }
}

struct FaceThumb: View {
    @ObservedObject var model: DeskModel
    let face: Int

    var body: some View {
        let on = model.face == face
        DeckThumb(image: renderDeck(model, page: .clock, ms: 41_000, face: face), name: faceNames[face], on: on) { model.setFace(face) }
            .accessibilityLabel("Zifferblatt \(faceNames[face])")
    }
}

/// A still of the deck with a name under it, chosen by click; the selection is a ring in the accent.
struct DeckThumb: View {
    let image: CGImage?
    let name: String
    let on: Bool
    var action: () -> Void

    var body: some View {
        Button(action: action) {
            VStack(alignment: .leading, spacing: 8) {
                Group {
                    if let image { Image(decorative: image, scale: 1).resizable().interpolation(.high).aspectRatio(480.0 / 272.0, contentMode: .fit) }
                    else { RoundedRectangle(cornerRadius: 12).fill(Ink.veil(0.05)).aspectRatio(480.0 / 272.0, contentMode: .fit) }
                }
                .clipShape(RoundedRectangle(cornerRadius: 10, style: .continuous))
                .padding(6)
                .overlay(RoundedRectangle(cornerRadius: 15, style: .continuous).strokeBorder(on ? Ink.amber : Ink.veil(0.12), lineWidth: on ? 2 : 1))
                HStack(spacing: 8) {
                    Dot(color: on ? Ink.mint : Palette.current.lampOff, size: 7)
                    Text(name).font(Ink.font(14, on ? 620 : 520)).foregroundStyle(on ? Ink.text : Ink.dim)
                    Spacer()
                }
                .padding(.horizontal, 4)
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(PressStyle())
        .accessibilityAddTraits(on ? .isSelected : [])
    }
}
