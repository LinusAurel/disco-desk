import SwiftUI
import Foundation

struct DeckAction: Codable, Equatable {
    var label: String
    var shortcut: String
}

struct DeckSettings: Codable {
    var actions: [DeckAction]
    var saverSeconds: Int
    var focusMinutes: Int
    var scene: Int? = nil
    var revision: String
}

private struct BridgeStatus: Decodable {
    let updated: Double
    let page: Int
    let bank: Int
    let revision: String
}

@MainActor final class DeskModel: ObservableObject {
    let defaults = ["Finder", "Terminal", "Kurzbefehle", "Bambu Studio"]
    @Published var drafts: [DeckAction] = []
    @Published var shortcuts: [String] = []
    @Published var saverSeconds = 120
    @Published var focusMinutes = 25
    @Published var selected = 0
    @Published var section = 0
    @Published var scene = 0
    @Published var connected = false
    @Published var applied = false
    @Published var devicePage = "Atelier"
    @Published var lastSeen = "–"
    @Published var message = ""
    private let folder = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("DiscoDesk")
    private var saved: DeckSettings
    private var ticker: Timer?
    var dirty: Bool { scene != (saved.scene ?? 0) || drafts != saved.actions || saverSeconds != saved.saverSeconds || focusMinutes != saved.focusMinutes }

    init() {
        let baseline = DeckSettings(actions: Array(repeating: DeckAction(label:"", shortcut:""), count:4), saverSeconds:120, focusMinutes:25, revision:"default")
        saved = baseline
        let config = folder.appendingPathComponent("deck.json")
        if let data = try? Data(contentsOf:config),
           let fromDisk = try? JSONDecoder().decode(DeckSettings.self,from:data),
           fromDisk.actions.count == 4 { saved = fromDisk }
        else if let data = try? Data(contentsOf:folder.appendingPathComponent("actions.json")),
                let old = try? JSONDecoder().decode([DeckAction].self, from:data) {
            for (i,action) in old.prefix(4).enumerated(){ saved.actions[i]=action }
        }
        revert()
        updateStatus()
        ticker = Timer.scheduledTimer(withTimeInterval: 1, repeats:true) { [weak self] _ in
            Task { @MainActor in self?.updateStatus() }
        }
        refreshShortcuts()
    }

    private func updateStatus() {
        guard let data=try? Data(contentsOf:folder.appendingPathComponent("status.json")),
              let status=try? JSONDecoder().decode(BridgeStatus.self,from:data) else {
            connected=false; applied=false;return
        }
        let date=Date(timeIntervalSince1970:status.updated)
        connected=Date().timeIntervalSince(date)<10
        applied=connected && status.revision==saved.revision && !dirty
        let pages=["Atelier","Fokus","System","Bildschirmschoner"]
        let banks=["Atelier","Codex","Claude","Aktionen"]
        devicePage=status.page==0 && banks.indices.contains(status.bank) ? banks[status.bank] : pages.indices.contains(status.page) ? pages[status.page] : "Deck"
        lastSeen=date.formatted(date:.omitted,time:.standard)
    }

    func revert() {
        scene=saved.scene ?? 0;drafts=saved.actions;saverSeconds=saved.saverSeconds;focusMinutes=saved.focusMinutes;message=""
    }

    func save() {
        var cleaned=drafts
        for i in cleaned.indices {
            cleaned[i].label=cleaned[i].label.trimmingCharacters(in:.whitespacesAndNewlines)
            cleaned[i].shortcut=cleaned[i].shortcut.trimmingCharacters(in:.whitespacesAndNewlines)
        }
        let new=DeckSettings(actions:cleaned,saverSeconds:saverSeconds,focusMinutes:focusMinutes,scene:scene,revision:UUID().uuidString)
        do {
            try FileManager.default.createDirectory(at:folder,withIntermediateDirectories:true)
            try JSONEncoder().encode(new).write(to:folder.appendingPathComponent("deck.json"),options:.atomic)
            saved=new;drafts=cleaned;applied=false;message="Gespeichert"
        } catch {message=error.localizedDescription}
    }

    func showPage(_ page: Int) {
        guard connected else {message="Deck ist offline";return}
        let request: [String:Any]=["page":page,"id":UUID().uuidString,"time":Date().timeIntervalSince1970]
        do {
            try JSONSerialization.data(withJSONObject:request).write(to:folder.appendingPathComponent("display-request.json"),options:.atomic)
        } catch {message=error.localizedDescription}
    }

    func refreshShortcuts() {
        Task {
            let names=await Task.detached(priority:.utility) { () -> [String]? in
                let p=Process(), output=Pipe();p.executableURL=URL(fileURLWithPath:"/usr/bin/shortcuts")
                p.arguments=["list"];p.standardOutput=output;p.standardError=FileHandle.nullDevice
                do {try p.run()} catch {return nil}
                let data=output.fileHandleForReading.readDataToEndOfFile();p.waitUntilExit()
                guard p.terminationStatus==0 else {return nil}
                return String(decoding:data,as:UTF8.self).split(separator:"\n").map(String.init).sorted()
            }.value
            if let names { shortcuts=names }
            else { message="Liste nicht verfügbar. Du kannst einen Namen eingeben." }
        }
    }
}

@main enum Entry {
    static func main() {
        if CommandLine.arguments.contains("--agent") { AgentServer().run() }
        DiscoDeskApp.main()
    }
}

struct DiscoDeskApp: App {
    @StateObject private var model=DeskModel()
    var body: some Scene {
        WindowGroup("Disco Desk") {
            DeskView(model:model).preferredColorScheme(.dark)
        }.defaultSize(width:930,height:660).windowResizability(.contentMinSize)
    }
}
