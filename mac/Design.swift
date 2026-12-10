import SwiftUI

/// Shared tokens; the deck uses the same values in firmware/src/visual.inc.
enum Ink {
    static let ground = Color(hex: 0x0A0E1A)
    static let panel = Color(hex: 0x121829)
    static let raise = Color(hex: 0x182036)
    static let raise2 = Color(hex: 0x1F2942)
    static let line = Color(hex: 0x263150)
    static let line2 = Color(hex: 0x323F63)
    static let text = Color(hex: 0xECEFF4)
    static let soft = Color(hex: 0xB8C0D0)
    static let dim = Color(hex: 0x8E99B0)
    static let amber = Color(hex: 0xFFB842)
    static let jade = Color(hex: 0x5ED6B0)
    static let blue = Color(hex: 0x7AA2FF)
    static let coral = Color(hex: 0xFF7A66)
    static let hues: [Color] = [0x6FB7FF, 0x5ED6B0, 0xC9A0FF, 0xFF9E7A, 0xE8D36A, 0x7FDCEB, 0xF28DB2, 0xA8C97A].map { Color(hex: $0) }

    static let small: CGFloat = 6
    static let medium: CGFloat = 12
    static let large: CGFloat = 18

    static func state(_ s: String) -> Color {
        switch s {
        case "WAIT": amber
        case "WORK": blue
        case "DONE", "APP": jade
        case "ENDED": coral
        default: dim
        }
    }

    static func word(_ s: String) -> String {
        ["WAIT": "wartet", "WORK": "arbeitet", "DONE": "fertig", "ENDED": "beendet", "APP": "läuft", "OFF": "aus", "IDLE": "bereit"][s] ?? ""
    }
}

extension Color {
    init(hex: UInt32) {
        self.init(red: Double((hex >> 16) & 255) / 255, green: Double((hex >> 8) & 255) / 255, blue: Double(hex & 255) / 255)
    }
}

struct Panel: ViewModifier {
    var radius = Ink.large
    func body(content: Content) -> some View {
        content.padding(18)
            .background(Ink.panel, in: RoundedRectangle(cornerRadius: radius, style: .continuous))
            .overlay(RoundedRectangle(cornerRadius: radius, style: .continuous).strokeBorder(Ink.line, lineWidth: 1))
    }
}

extension View {
    func panel(_ radius: CGFloat = Ink.large) -> some View { modifier(Panel(radius: radius)) }
}

struct Eyebrow: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View {
        Text(text.uppercased()).font(.system(size: 11, weight: .semibold)).tracking(1.2).foregroundStyle(Ink.dim)
    }
}

struct Pill: View {
    let text: String
    let color: Color
    var body: some View {
        HStack(spacing: 6) {
            Circle().fill(color).frame(width: 7, height: 7)
            Text(text).font(.system(size: 12, weight: .medium))
        }
        .padding(.horizontal, 10).padding(.vertical, 5)
        .background(color.opacity(0.12), in: Capsule())
        .overlay(Capsule().strokeBorder(color.opacity(0.35)))
        .foregroundStyle(Ink.text)
    }
}
