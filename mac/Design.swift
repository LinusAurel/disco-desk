import AppKit
import CoreText
import SwiftUI

/// Nachtglas: the tokens the deck uses too (firmware/src/visual.inc).
enum Ink {
    static let ground = Color(hex: 0x09081A)
    static let text = Color(hex: 0xF4F1FF)
    static let dim = Color(hex: 0xA6A2C6)
    static let faint = Color(hex: 0x5F5B82)   // decoration only, too dark for text
    static let warm = Color(hex: 0xFF9A76)    // waiting
    static let amber = Color(hex: 0xFFC46B)
    static let amber2 = Color(hex: 0xFF8A5C)
    static let cool = Color(hex: 0x7FE0FF)    // working
    static let mint = Color(hex: 0x8CF0C4)    // success
    static let error = Color(hex: 0xFF9C9C)
    static let violet = Color(hex: 0x6E3CAA)
    static let hues: [Color] = [0x6FB7FF, 0x5ED6B0, 0xC9A0FF, 0xFF9E7A, 0xE8D36A, 0x7FDCEB, 0xF28DB2, 0xA8C97A].map { Color(hex: $0) }

    static let primary = LinearGradient(colors: [amber, amber2], startPoint: .topLeading, endPoint: .bottomTrailing)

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
        ["WAIT": "wartet", "WORK": "arbeitet", "DONE": "fertig", "ENDED": "beendet", "APP": "läuft", "OFF": "aus", "IDLE": "bereit"][s] ?? ""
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
            var attrs: [CFString: Any] = [
                kCTFontVariationAttribute: [0x7764_7468: width, 0x7767_6874: weight] as [UInt32: CGFloat] as CFDictionary,
            ]
            if tabular {
                attrs[kCTFontFeatureSettingsAttribute] = [[kCTFontOpenTypeFeatureTag: "tnum", kCTFontOpenTypeFeatureValue: 1]] as CFArray
            }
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

/// The night ground with its violet and deep-blue haze.
struct Night: View {
    var warmth: Double = 0
    var body: some View {
        ZStack {
            Ink.ground
            RadialGradient(colors: [Color(hex: 0x2A1B4A).opacity(0.9), .clear], center: UnitPoint(x: 0.05, y: -0.05), startRadius: 0, endRadius: 720)
            RadialGradient(colors: [Ink.violet.opacity(0.22), .clear], center: UnitPoint(x: 0.35, y: 0.1), startRadius: 0, endRadius: 520)
            RadialGradient(colors: [Color(hex: 0x0F2A44).opacity(0.85), .clear], center: UnitPoint(x: 1.0, y: 1.05), startRadius: 0, endRadius: 760)
            if warmth > 0 {
                RadialGradient(colors: [Color(hex: 0xFF7850).opacity(0.14 * warmth), .clear], center: UnitPoint(x: 0.95, y: 0.95), startRadius: 0, endRadius: 600)
            }
        }
        .ignoresSafeArea()
    }
}

/// Glass: white at 5 to 8 percent, a 1 px top highlight and a hairline.
struct Glass<S: InsettableShape>: ViewModifier {
    var shape: S
    var tint: Color? = nil
    var strength: Double = 1
    func body(content: Content) -> some View {
        content
            .background {
                ZStack {
                    shape.fill(LinearGradient(colors: [.white.opacity(0.075 * strength), .white.opacity(0.035 * strength)], startPoint: .top, endPoint: .bottom))
                    if let tint {
                        shape.fill(RadialGradient(colors: [tint.opacity(0.34), tint.opacity(0.04)], center: UnitPoint(x: 1, y: 1.1), startRadius: 0, endRadius: 320))
                    }
                }
            }
            .overlay {
                shape.strokeBorder((tint ?? .white).opacity(tint == nil ? 0.075 : 0.3), lineWidth: 1)
            }
            .overlay {
                shape.strokeBorder(LinearGradient(stops: [.init(color: .white.opacity(tint == nil ? 0.16 : 0.3), location: 0), .init(color: .clear, location: 0.12)], startPoint: .top, endPoint: .bottom), lineWidth: 1)
            }
    }
}

extension View {
    func glass(_ radius: CGFloat = Ink.card, tint: Color? = nil, strength: Double = 1) -> some View {
        modifier(Glass(shape: RoundedRectangle(cornerRadius: radius, style: .continuous), tint: tint, strength: strength))
    }
    func glassCapsule(tint: Color? = nil, strength: Double = 1) -> some View {
        modifier(Glass(shape: Capsule(), tint: tint, strength: strength))
    }
    /// A padded glass card.
    func card(_ padding: CGFloat = 20, tint: Color? = nil) -> some View {
        self.padding(padding).frame(maxWidth: .infinity, alignment: .leading).glass(tint: tint)
    }
}

// MARK: controls

/// Capsule button; primary is the amber focus gradient with dark ink.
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
            .foregroundStyle(primary ? Color(hex: 0x2A1206) : Ink.text)
            .background { if primary { Capsule().fill(Ink.primary) } }
            .modifier(PillSurface(primary: primary))
            .contentShape(Capsule())
        }
        .buttonStyle(PressStyle())
    }
}

private struct PillSurface: ViewModifier {
    let primary: Bool
    func body(content: Content) -> some View {
        if primary {
            content.overlay(Capsule().strokeBorder(.white.opacity(0.35), lineWidth: 1).mask(LinearGradient(colors: [.white, .clear], startPoint: .top, endPoint: .center)))
                .shadow(color: Ink.amber2.opacity(0.35), radius: 14, y: 4)
        } else {
            content.glassCapsule(strength: 1.4)
        }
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
struct Chips<T: Hashable>: View {
    let options: [(T, String)]
    @Binding var selection: T
    var body: some View {
        HStack(spacing: 6) {
            ForEach(options, id: \.0) { value, label in
                let on = value == selection
                Button { selection = value } label: {
                    Text(label).font(Ink.font(12.5, on ? 620 : 500))
                        .foregroundStyle(on ? Ink.text : Ink.dim)
                        .padding(.horizontal, 11).frame(height: 30)
                        .fixedSize()
                        .background { if on { Capsule().fill(.white.opacity(0.13)) } }
                        .overlay { if on { Capsule().strokeBorder(.white.opacity(0.18)) } }
                        .contentShape(Capsule())
                }
                .buttonStyle(PressStyle())
                .accessibilityAddTraits(on ? .isSelected : [])
            }
        }
        .padding(3)
        .glassCapsule()
    }
}

/// A switch in the deck's style.
struct Switch: View {
    @Binding var on: Bool
    var label: String
    var body: some View {
        Button { on.toggle() } label: {
            ZStack(alignment: on ? .trailing : .leading) {
                Capsule().fill(on ? AnyShapeStyle(Ink.primary) : AnyShapeStyle(Color.white.opacity(0.1)))
                    .overlay(Capsule().strokeBorder(.white.opacity(on ? 0.25 : 0.12)))
                Circle().fill(on ? Color(hex: 0xFFF4E6) : Ink.dim).frame(width: 20, height: 20).padding(3)
                    .shadow(color: .black.opacity(0.3), radius: 2, y: 1)
            }
            .frame(width: 46, height: 26)
            .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .accessibilityLabel(label)
        .accessibilityValue(on ? "an" : "aus")
    }
}

struct Dot: View {
    let color: Color
    var size: CGFloat = 8
    var glow = true
    var body: some View {
        Circle().fill(color).frame(width: size, height: size)
            .shadow(color: glow ? color.opacity(0.8) : .clear, radius: 5)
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
        .glassCapsule()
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

struct Hint: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View {
        Text(text).font(Ink.font(12.5, 450)).foregroundStyle(Ink.dim).fixedSize(horizontal: false, vertical: true).lineSpacing(2)
    }
}

/// Text field that renders as plain text in offscreen snapshots (AppKit fields do not draw there).
struct GlassField: View {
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
        .glass(12, strength: 0.9)
    }
}
