import AppKit
import CoreText
import SwiftUI

/// The look the whole app is drawn in: Braun by day or by night.
enum Look: String {
    case braunDay, braunNight
    var dark: Bool { self == .braunNight }
    var file: String { ["braunDay": "braun-tag", "braunNight": "braun-nacht"][rawValue] ?? rawValue }
}

/// Every colour the app uses, per look. Views read them through `Ink`, so panes work by day and by night.
struct Palette {
    var look: Look
    var ground, text, dim, faint, warm, amber, amber2, cool, mint, error: Color
    var hues: [Color]
    var primaryColors: [Color]
    var primaryStart = UnitPoint.topLeading, primaryEnd = UnitPoint.bottomTrailing
    var onPrimary: Color          // ink on the primary key and on signal badges
    var veil: Color               // overlays, in ink
    var veilScale: Double = 1
    var rule: Color               // hairlines
    var well: Color               // recessed areas: the tile tray, text fields
    var panel: Color              // flat card surface
    var side: Color               // sidebar ground
    var keyHi, key, keyLo: Color  // convex keys, lit from above
    var shade, shade2: Color      // key shadows: contact and soft
    var lampOff: Color
    var second: Color             // the yellow second hand

    /// Braun by day: warm off-white, ink, one signal orange, a green lamp.
    static let braunDay = Palette(
        look: .braunDay,
        ground: Color(hex: 0xE8E4DA), text: Color(hex: 0x22201C), dim: Color(hex: 0x6F6A61), faint: Color(hex: 0xB9B3A6),
        warm: Color(hex: 0xE0561C), amber: Color(hex: 0x22201C), amber2: Color(hex: 0xE0561C), cool: Color(hex: 0x5A8F3C),
        mint: Color(hex: 0x5A8F3C), error: Color(hex: 0xE0561C),
        hues: [0x4F7AA6, 0x4E8F72, 0x85709F, 0xB8693F, 0xA88A2C, 0x4A8B99, 0xA35F7C, 0x6E8A45].map { Color(hex: $0) },
        primaryColors: [Color(hex: 0xF2884F), Color(hex: 0xE0561C), Color(hex: 0xC94D18)], primaryStart: .top, primaryEnd: .bottom,
        onPrimary: .white, veil: Color(hex: 0x22201C), veilScale: 0.9, rule: Color(hex: 0xD3CDC0), well: Color(hex: 0xDED9CD),
        panel: Color(hex: 0xF1EEE6), side: Color(hex: 0xE1DCD1),
        keyHi: .white, key: Color(hex: 0xF4F1E9), keyLo: Color(hex: 0xE2DDD1),
        shade: Color(red: 70 / 255, green: 55 / 255, blue: 30 / 255).opacity(0.22), shade2: Color(red: 70 / 255, green: 55 / 255, blue: 30 / 255).opacity(0.08),
        lampOff: Color(hex: 0xCBC5B8), second: Color(hex: 0xEDB222))

    /// Braun by night: warm near-black, the same signals a little brighter.
    static let braunNight = Palette(
        look: .braunNight,
        ground: Color(hex: 0x151412), text: Color(hex: 0xECE6D8), dim: Color(hex: 0x8F897D), faint: Color(hex: 0x4A453F),
        warm: Color(hex: 0xE8692C), amber: Color(hex: 0xECE6D8), amber2: Color(hex: 0xE8692C), cool: Color(hex: 0x7FB35A),
        mint: Color(hex: 0x7FB35A), error: Color(hex: 0xE8692C),
        hues: [0x7FA3CC, 0x74B396, 0xAA97C6, 0xD99470, 0xCDB25A, 0x73B2BF, 0xC98AA4, 0x97B06E].map { Color(hex: $0) },
        primaryColors: [Color(hex: 0xF2884F), Color(hex: 0xE8692C), Color(hex: 0xC4521C)], primaryStart: .top, primaryEnd: .bottom,
        onPrimary: Color(hex: 0x1A120C), veil: Color(hex: 0xECE6D8), veilScale: 0.8, rule: Color(hex: 0x2E2B27), well: Color(hex: 0x100F0D),
        panel: Color(hex: 0x1C1A17), side: Color(hex: 0x121110),
        keyHi: Color(hex: 0x34312C), key: Color(hex: 0x25231F), keyLo: Color(hex: 0x1D1B18),
        shade: .black.opacity(0.55), shade2: .black.opacity(0.3),
        lampOff: Color(hex: 0x3A3631), second: Color(hex: 0xE9B53A))

    static func of(_ look: Look) -> Palette {
        switch look {
        case .braunDay: braunDay
        case .braunNight: braunNight
        }
    }

    /// The palette views draw with; DeskView sets it from the model before its body is built.
    nonisolated(unsafe) static var current = Palette.braunDay
    static func use(_ look: Look) { if current.look != look { current = of(look) } }
}

/// Design tokens, read from the current palette. Values match the deck (firmware/src/braun.inc).
enum Ink {
    static var p: Palette { Palette.current }
    static var ground: Color { p.ground }
    static var text: Color { p.text }
    static var dim: Color { p.dim }
    static var faint: Color { p.faint }      // decoration only, too faint for text
    static var warm: Color { p.warm }        // waiting
    static var amber: Color { p.amber }      // accent and selection, in ink
    static var amber2: Color { p.amber2 }
    static var cool: Color { p.cool }        // working
    static var mint: Color { p.mint }        // success
    static var error: Color { p.error }
    static var hues: [Color] { p.hues }
    static var onPrimary: Color { p.onPrimary }
    static var rule: Color { p.rule }
    static var well: Color { p.well }

    static var primary: LinearGradient { LinearGradient(colors: p.primaryColors, startPoint: p.primaryStart, endPoint: p.primaryEnd) }

    /// An overlay at the given strength, in ink.
    static func veil(_ opacity: Double) -> Color { p.veil.opacity(opacity * p.veilScale) }

    static let card: CGFloat = 20

    static func state(_ s: String) -> Color {
        switch s {
        case "WAIT": warm
        case "WORK": cool
        case "DONE": mint
        case "APP": text
        case "ENDED": error
        default: dim
        }
    }

    static func word(_ s: String) -> String {
        ["WAIT": "Wartet", "WORK": "Arbeitet", "DONE": "Fertig", "ENDED": "Beendet", "APP": "Läuft", "OFF": "Aus", "IDLE": "Bereit"][s] ?? ""
    }

    // MARK: type

    /// Mona Sans from the app bundle; width and weight go through the variation axes.
    static func font(_ size: CGFloat, _ weight: CGFloat = 450, width: CGFloat = 100, tabular: Bool = false) -> Font {
        Font(Mona.font(size, weight, width, tabular))
    }

    /// Numerals as on the deck: wide, light, tabular.
    static func numeral(_ size: CGFloat, _ weight: CGFloat = 250) -> Font {
        font(size, weight, width: 125, tabular: true)
    }
}

enum Mona {
    private static var base: CTFontDescriptor?
    private static var cache: [String: CTFont] = [:]

    /// Registers the bundled face for this process; called once at launch.
    static func register() {
        let candidates = [
            Bundle.main.url(forResource: "MonaSans", withExtension: "ttf"),
            URL(fileURLWithPath: CommandLine.arguments[0]).deletingLastPathComponent()
                .appendingPathComponent("../Resources/MonaSans.ttf").standardized,
        ].compactMap { $0 }
        guard let url = candidates.first(where: { FileManager.default.fileExists(atPath: $0.path) }) else { return }
        CTFontManagerRegisterFontsForURL(url as CFURL, .process, nil)
        base = (CTFontManagerCreateFontDescriptorsFromURL(url as CFURL) as? [CTFontDescriptor])?.first
    }

    static func font(_ size: CGFloat, _ weight: CGFloat, _ width: CGFloat, _ tabular: Bool) -> CTFont {
        let key = "\(size)-\(weight)-\(width)-\(tabular)"
        if let f = cache[key] { return f }
        let f: CTFont
        if let base {
            let attrs: [CFString: Any] = [
                kCTFontVariationAttribute: [0x7764_7468: width, 0x7767_6874: weight] as [UInt32: CGFloat] as CFDictionary,
            ]
            // Mona Sans' tabular figures carry a slab-footed 1; the deck uses proportional ones too
            _ = tabular
            let d = CTFontDescriptorCreateCopyWithAttributes(base, attrs as CFDictionary)
            f = CTFontCreateWithFontDescriptor(d, size, nil)
        } else {
            let w: NSFont.Weight = weight >= 650 ? .bold : weight >= 550 ? .semibold : weight >= 450 ? .medium : weight >= 350 ? .regular : .light
            f = NSFont.systemFont(ofSize: size, weight: w) as CTFont
        }
        cache[key] = f
        return f
    }
}

extension Color {
    init(hex: UInt32) {
        self.init(red: Double((hex >> 16) & 255) / 255, green: Double((hex >> 8) & 255) / 255, blue: Double(hex & 255) / 255)
    }
}

// MARK: surfaces

/// The window ground: Braun's flat warm ground.
struct Ground: View {
    var body: some View {
        Ink.ground.ignoresSafeArea()
    }
}

/// A flat panel with a hairline; a tint only colours the hairline.
struct Panel<S: InsettableShape>: ViewModifier {
    var shape: S
    var tint: Color? = nil
    var strength: Double = 1
    func body(content: Content) -> some View {
        content
            .background { shape.fill(Palette.current.panel.opacity(min(1, strength))) }
            .overlay { shape.strokeBorder(tint.map { $0.opacity(0.45) } ?? Ink.rule, lineWidth: 1) }
    }
}

/// A Braun key: convex, lit from above, resting on a soft shadow. Pressed keys sink.
struct Key<S: InsettableShape>: ViewModifier {
    var shape: S
    var fill: [Color]? = nil
    var pressed = false
    func body(content: Content) -> some View {
        let p = Palette.current
        content
            .background {
                if pressed {
                    shape.fill(p.well).overlay(shape.strokeBorder(p.shade, lineWidth: 1))
                } else {
                    let stops: [Gradient.Stop] = [.init(color: p.keyHi, location: 0), .init(color: p.key, location: 0.4),
                                                  .init(color: p.key, location: 0.72), .init(color: p.keyLo, location: 1)]
                    shape.fill(LinearGradient(gradient: fill.map { Gradient(colors: $0) } ?? Gradient(stops: stops), startPoint: .top, endPoint: .bottom))
                    .shadow(color: p.shade, radius: 0.5, y: 1)
                    .shadow(color: p.shade2, radius: 5, y: 4)
                }
            }
            .overlay {
                // the lit top edge
                if !pressed {
                    shape.strokeBorder(LinearGradient(colors: [.white.opacity(p.look.dark ? 0.07 : 0.7), .clear], startPoint: .top, endPoint: .center), lineWidth: 1)
                }
            }
    }
}

/// A recessed field.
struct Well<S: InsettableShape>: ViewModifier {
    var shape: S
    func body(content: Content) -> some View {
        content
            .background { shape.fill(Ink.well) }
            .overlay { shape.strokeBorder(LinearGradient(colors: [Palette.current.shade, Ink.rule], startPoint: .top, endPoint: .center), lineWidth: 1) }
    }
}

extension View {
    func panel(_ radius: CGFloat = Ink.card, tint: Color? = nil, strength: Double = 1) -> some View {
        modifier(Panel(shape: RoundedRectangle(cornerRadius: radius, style: .continuous), tint: tint, strength: strength))
    }
    func panelCapsule(tint: Color? = nil, strength: Double = 1) -> some View {
        modifier(Panel(shape: Capsule(), tint: tint, strength: strength))
    }
    /// A padded card.
    func card(_ padding: CGFloat = 20, tint: Color? = nil) -> some View {
        self.padding(padding).frame(maxWidth: .infinity, alignment: .leading).panel(tint: tint)
    }
    /// Something you press: a convex key.
    func raised(_ radius: CGFloat) -> some View {
        modifier(Key(shape: RoundedRectangle(cornerRadius: radius, style: .continuous)))
    }
    func raisedCapsule() -> some View {
        modifier(Key(shape: Capsule()))
    }
    func well(_ radius: CGFloat = 12) -> some View {
        modifier(Well(shape: RoundedRectangle(cornerRadius: radius, style: .continuous)))
    }
}

// MARK: controls

/// Capsule button; primary is the orange key.
struct PillButton: View {
    let title: String
    var icon: String? = nil
    var primary = false
    var compact = false
    var action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(spacing: 7) {
                if let icon { Image(systemName: icon).font(.system(size: compact ? 11 : 12, weight: .semibold)) }
                Text(title).font(Ink.font(compact ? 12.5 : 13.5, 600))
            }
            .padding(.horizontal, compact ? 13 : 18).frame(height: compact ? 30 : 36)
            .foregroundStyle(primary ? Ink.onPrimary : Ink.text)
            .modifier(PillSurface(primary: primary))
            .contentShape(Capsule())
        }
        .buttonStyle(PressStyle())
    }
}

private struct PillSurface: ViewModifier {
    let primary: Bool
    func body(content: Content) -> some View {
        content.modifier(Key(shape: Capsule(), fill: primary ? Palette.current.primaryColors : nil))
    }
}

struct PressStyle: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label
            .opacity(configuration.isPressed ? 0.75 : 1)
            .scaleEffect(configuration.isPressed ? 0.98 : 1)
    }
}

/// Segment of capsules, drawn in SwiftUI so snapshots show it.
/// A recessed track in which the chosen option stands up as a key.
struct Chips<T: Hashable>: View {
    let options: [(T, String)]
    @Binding var selection: T
    var body: some View {
        HStack(spacing: 2) {
            ForEach(options, id: \.0) { value, label in
                let on = value == selection
                Button { selection = value } label: {
                    Text(label).font(Ink.font(12.5, on ? 620 : 500))
                        .foregroundStyle(on ? Ink.text : Ink.dim)
                        .padding(.horizontal, 11).frame(height: 28)
                        .fixedSize()
                        .modifier(ChipSurface(on: on))
                        .contentShape(Capsule())
                }
                .buttonStyle(PressStyle())
                .accessibilityAddTraits(on ? .isSelected : [])
            }
        }
        .padding(3)
        .modifier(ChipTrack())
    }
}

private struct ChipSurface: ViewModifier {
    let on: Bool
    func body(content: Content) -> some View {
        if on { content.modifier(Key(shape: Capsule())) } else { content }
    }
}

private struct ChipTrack: ViewModifier {
    func body(content: Content) -> some View {
        content.modifier(Well(shape: Capsule()))
    }
}

/// A switch in the deck's style: a key that slides in a well, the track lit green when on.
struct Switch: View {
    @Binding var on: Bool
    var label: String
    var body: some View {
        Button { on.toggle() } label: {
            ZStack(alignment: on ? .trailing : .leading) {
                Capsule().fill(on ? Ink.mint : Ink.well)
                    .overlay(Capsule().strokeBorder(Palette.current.shade.opacity(on ? 0.6 : 1), lineWidth: 1))
                Circle().fill(.clear).frame(width: 20, height: 20).modifier(Key(shape: Circle())).padding(3)
            }
            .frame(width: 46, height: 26)
            .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .accessibilityLabel(label)
        .accessibilityValue(on ? "an" : "aus")
    }
}

/// A status light: a small lamp with a bezel.
struct Dot: View {
    let color: Color
    var size: CGFloat = 8
    var body: some View {
        Circle().fill(color).frame(width: size, height: size)
            .overlay(Circle().fill(LinearGradient(colors: [.white.opacity(0.28), .clear, .black.opacity(0.22)], startPoint: .top, endPoint: .bottom)))
            .padding(1.5)
            .background(Circle().fill(Palette.current.keyLo))
    }
}

/// Status line with a coloured dot.
struct StatusTag: View {
    let text: String
    let color: Color
    var body: some View {
        HStack(spacing: 8) {
            Dot(color: color, size: 7)
            Text(text).font(Ink.font(12.5, 560)).foregroundStyle(Ink.text)
        }
        .padding(.horizontal, 12).frame(height: 28)
        .panelCapsule()
    }
}

struct PaneTitle: View {
    let title: String
    var subtitle: String? = nil
    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(title).font(Ink.font(28, 640, width: 108)).foregroundStyle(Ink.text)
            if let subtitle { Text(subtitle).font(Ink.font(14, 450)).foregroundStyle(Ink.dim) }
        }
    }
}

struct CardTitle: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View {
        Text(text).font(Ink.font(15, 620)).foregroundStyle(Ink.text)
    }
}

/// A small grey label over a value; lowercase, as on the deck's scales.
struct Caption: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View {
        Text(text.lowercased()).font(Ink.font(13, 520)).foregroundStyle(Ink.dim)
    }
}

struct Hint: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View {
        Text(text).font(Ink.font(12.5, 450)).foregroundStyle(Ink.dim).fixedSize(horizontal: false, vertical: true).lineSpacing(2)
    }
}

/// Text field that renders as plain text in offscreen snapshots (AppKit fields do not draw there).
struct InputField: View {
    let placeholder: String
    @Binding var text: String
    var snapshot = false
    var onCommit: () -> Void = {}
    var body: some View {
        Group {
            if snapshot {
                Text(text.isEmpty ? placeholder : text).foregroundStyle(text.isEmpty ? Ink.dim : Ink.text)
                    .frame(maxWidth: .infinity, alignment: .leading)
            } else {
                TextField(placeholder, text: $text).textFieldStyle(.plain).onSubmit(onCommit)
            }
        }
        .font(Ink.font(13.5, 470))
        .padding(.horizontal, 14).frame(height: 36)
        .well(12)
    }
}

/// The deck's bezel around a live render: a quiet housing.
struct Bezel: ViewModifier {
    var radius: CGFloat = 24
    func body(content: Content) -> some View {
        let shape = RoundedRectangle(cornerRadius: radius, style: .continuous)
        content
            .background(Color(hex: Ink.p.look == .braunDay ? 0x2A2825 : 0x0B0A09), in: shape)
            .overlay(shape.strokeBorder(Ink.p.look == .braunDay ? Color.black.opacity(0.25) : Ink.rule))
            .overlay(shape.strokeBorder(LinearGradient(colors: [.white.opacity(0.14), .clear], startPoint: .top, endPoint: UnitPoint(x: 0.5, y: 0.1))))
            .shadow(color: Palette.current.shade, radius: 1, y: 1)
            .shadow(color: Palette.current.shade2.opacity(2), radius: 16, y: 10)
    }
}
