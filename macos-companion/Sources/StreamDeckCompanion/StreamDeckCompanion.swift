import SwiftUI

@main
@MainActor
struct StreamDeckCompanionApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var appDelegate
    @StateObject private var controller: CompanionController
    @StateObject private var agentHarness: AgentHarnessController

    init() {
        let controller = CompanionController()
        let agentHarness = AgentHarnessController()
        agentHarness.attachDeckSender { [weak controller] type, payload in
            controller?.sendDeckFrame(type: type, payload: payload)
        }
        controller.deckFrameHandler = { [weak agentHarness] frame in
            agentHarness?.handleDeckFrame(frame)
        }
        controller.deckReadyHandler = { [weak agentHarness] in
            agentHarness?.syncDeck()
        }
        _controller = StateObject(wrappedValue: controller)
        _agentHarness = StateObject(wrappedValue: agentHarness)
    }

    var body: some Scene {
        WindowGroup("Stream Deck Companion", id: "main") {
            ContentView()
                .environmentObject(controller)
                .environmentObject(agentHarness)
                .frame(minWidth: 700, minHeight: 760)
        }
        .defaultSize(width: 760, height: 860)
        .windowResizability(.contentMinSize)

        Settings {
            ContentView()
                .environmentObject(controller)
                .environmentObject(agentHarness)
                .frame(width: 720, height: 780)
        }
    }
}
