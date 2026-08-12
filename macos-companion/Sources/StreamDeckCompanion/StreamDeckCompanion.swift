import SwiftUI

@main
@MainActor
struct StreamDeckCompanionApp: App {
    @StateObject private var controller = CompanionController()

    var body: some Scene {
        WindowGroup("Stream Deck Companion") {
            ContentView()
                .environmentObject(controller)
                .frame(minWidth: 700, minHeight: 760)
        }
        .defaultSize(width: 760, height: 860)
        .windowResizability(.contentMinSize)

        Settings {
            ContentView()
                .environmentObject(controller)
                .frame(width: 720, height: 780)
        }
    }
}
