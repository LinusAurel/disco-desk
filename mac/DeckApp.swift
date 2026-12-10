import AppKit
import SwiftUI

@main enum Entry {
    static func main() {
        if CommandLine.arguments.contains("--agent") { AgentServer().run() }
        if let i = CommandLine.arguments.firstIndex(of: "--snapshot"), CommandLine.arguments.count > i + 1 {
            MainActor.assumeIsolated { Snapshot.run(to: CommandLine.arguments[i + 1]) }
            return
        }
        DiscoDeskApp.main()
    }
}

struct DiscoDeskApp: App {
    @StateObject private var model=DeskModel()
    var body: some Scene {
        WindowGroup("Disco Desk") {
            DeskView(model:model).preferredColorScheme(.dark)
        }.defaultSize(width:1080,height:700).windowResizability(.contentMinSize)
    }
}

/// Renders each section offscreen to PNG, for reviews without screen access.
@MainActor enum Snapshot {
    static func run(to folder: String) {
        _ = NSApplication.shared
        let model = DeskModel()
        model.snapshot = true
        for section in Section.allCases {
            model.section = section
            let view = DeskView(model: model).frame(width: 1120, height: 720).environment(\.colorScheme, .dark)
            let renderer = ImageRenderer(content: view)
            renderer.scale = 2
            guard let image = renderer.cgImage else { continue }
            let rep = NSBitmapImageRep(cgImage: image)
            let url = URL(fileURLWithPath: folder).appendingPathComponent("mac-\(section.rawValue.lowercased()).png")
            try? rep.representation(using: .png, properties: [:])?.write(to: url)
        }
    }
}
