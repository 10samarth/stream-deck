import SwiftUI

@MainActor
struct ContentView: View {
    @EnvironmentObject private var controller: CompanionController
    @State private var selectedSection = Section.deckButtons

    private enum Section: String, CaseIterable, Identifiable {
        case deckButtons = "Deck Buttons"
        case agentHarness = "Agent Harness"
        case connection = "Connection & Data"

        var id: Self { self }
    }

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 20) {
                header
                sectionPicker
                statusCard
                if selectedSection == .deckButtons {
                    DeckButtonsView()
                    contextCard
                } else if selectedSection == .agentHarness {
                    AgentHarnessView()
                } else {
                    connectionCard
                    weatherCard
                    localStatusCard
                    optionsCard
                    footer
                }
            }
            .padding(28)
        }
        .background(Color(nsColor: .windowBackgroundColor))
        .alert(
            "Stream Deck Companion",
            isPresented: Binding(
                get: { controller.errorMessage != nil },
                set: { if !$0 { controller.dismissError() } }
            )
        ) {
            Button("OK") { controller.dismissError() }
        } message: {
            Text(controller.errorMessage ?? "Unknown error")
        }
    }

    private var header: some View {
        HStack(spacing: 16) {
            ZStack {
                RoundedRectangle(cornerRadius: 15)
                    .fill(
                        LinearGradient(
                            colors: [.blue, .indigo],
                            startPoint: .topLeading,
                            endPoint: .bottomTrailing
                        )
                    )
                Image(systemName: "rectangle.grid.2x2.fill")
                    .font(.system(size: 27, weight: .semibold))
                    .foregroundStyle(.white)
            }
            .frame(width: 58, height: 58)

            VStack(alignment: .leading, spacing: 3) {
                Text("Stream Deck Companion")
                    .font(.title2.weight(.semibold))
                Text("Live macOS data for your ESP32-S3 deck")
                    .foregroundStyle(.secondary)
            }
        }
    }

    private var sectionPicker: some View {
        Picker("Section", selection: $selectedSection) {
            ForEach(Section.allCases) { section in
                Text(section.rawValue).tag(section)
            }
        }
        .labelsHidden()
        .pickerStyle(.segmented)
    }

    private var statusCard: some View {
        Card {
            HStack(spacing: 13) {
                Circle()
                    .fill(statusColor)
                    .frame(width: 11, height: 11)
                    .shadow(color: statusColor.opacity(0.45), radius: 4)
                VStack(alignment: .leading, spacing: 3) {
                    Text(statusTitle)
                        .font(.headline)
                    Text(statusDetail)
                        .font(.callout)
                        .foregroundStyle(.secondary)
                        .lineLimit(1)
                }
                Spacer()
                if case .searching = controller.connectionState {
                    ProgressView()
                        .controlSize(.small)
                }
            }
        }
    }

    private var connectionCard: some View {
        Card(title: "USB connection", systemImage: "cable.connector") {
            Toggle("Detect the Stream Deck automatically", isOn: $controller.automaticPort)
            HStack {
                Text("Serial device")
                    .frame(width: 100, alignment: .leading)
                TextField("/dev/cu.usbmodem…", text: $controller.portPath)
                    .textFieldStyle(.roundedBorder)
                    .disabled(controller.automaticPort)
            }
        }
    }

    private var weatherCard: some View {
        Card(title: "Weather", systemImage: "cloud.sun") {
            Toggle("Send current weather to the deck", isOn: $controller.weatherEnabled)
            HStack {
                TextField("Latitude", text: $controller.latitude)
                TextField("Longitude", text: $controller.longitude)
            }
            .textFieldStyle(.roundedBorder)
            .disabled(!controller.weatherEnabled)

            Picker("Temperature", selection: $controller.temperatureUnit) {
                ForEach(TemperatureUnit.allCases) { unit in
                    Text(unit.displayName).tag(unit)
                }
            }
            .pickerStyle(.segmented)
            .disabled(!controller.weatherEnabled)

            Text("Weather is fetched directly from Open-Meteo. Your coordinates stay in this app's local preferences.")
                .font(.caption)
                .foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
        }
    }

    private var optionsCard: some View {
        Card(title: "App", systemImage: "gearshape") {
            Toggle(
                "Open Stream Deck Companion when I log in",
                isOn: Binding(
                    get: { controller.launchAtLoginEnabled },
                    set: { controller.setLaunchAtLogin($0) }
                )
            )
            Text("The companion uses no Accessibility permission and reconnects automatically when the deck is unplugged or reset.")
                .font(.caption)
                .foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
        }
    }

    private var localStatusCard: some View {
        Card(title: "USVSB local status display", systemImage: "dot.radiowaves.left.and.right") {
            Toggle("Accept status from the Chrome extension", isOn: $controller.localStatusEnabled)
            HStack {
                Text("Loopback port").frame(width: 100, alignment: .leading)
                TextField("3977", text: $controller.localStatusPort)
                    .textFieldStyle(.roundedBorder)
                    .frame(width: 100)
            }
            HStack {
                Text("Extension ID").frame(width: 100, alignment: .leading)
                TextField("32-character Chrome extension ID", text: $controller.localStatusExtensionID)
                    .textFieldStyle(.roundedBorder)
            }
            HStack(alignment: .top) {
                Text("Pairing key").frame(width: 100, alignment: .leading)
                Text(controller.localStatusPairingKey)
                    .font(.system(.caption, design: .monospaced))
                    .textSelection(.enabled)
                Spacer()
                Button("Regenerate") { controller.regenerateLocalStatusKey() }
            }
            Text("In the extension, enable Local status display and enter http://127.0.0.1:\(controller.localStatusPort) with this key. The path is /api/bookmyslot/status. Save to apply changes.")
                .font(.caption)
                .foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
        }
    }

    private var contextCard: some View {
        Card(title: "Context mode", systemImage: "rectangle.2.swap") {
            Text("Swipe up on the deck’s button pages to open Context. Swipe down or sideways to return.")
                .foregroundStyle(.secondary)
            Button("Allow Keyboard Shortcuts") { controller.requestContextShortcutAccess() }
            Toggle("Enable Firefox context add-on", isOn: $controller.firefoxContextEnabled)
            if controller.firefoxContextEnabled {
                Text("Paste this pairing key into the Stream Deck Context Firefox add-on.")
                    .foregroundStyle(.secondary)
                Text(controller.firefoxContextPairingKey)
                    .font(.system(.caption, design: .monospaced))
                    .textSelection(.enabled)
            }
        }
    }

    private var footer: some View {
        HStack {
            Text("Settings take effect after saving.")
                .font(.caption)
                .foregroundStyle(.secondary)
            Spacer()
            Button("Save & Restart Connection") {
                controller.saveAndRestart()
            }
            .buttonStyle(.borderedProminent)
            .keyboardShortcut(.defaultAction)
        }
    }

    private var statusTitle: String {
        switch controller.connectionState {
        case .searching: return "Looking for your Stream Deck"
        case .connected: return "Connected"
        case .stopped: return "Companion stopped"
        }
    }

    private var statusDetail: String {
        switch controller.connectionState {
        case .searching:
            return controller.automaticPort
                ? "Connect the deck over USB; retrying automatically"
                : "Waiting for \(controller.portPath)"
        case .connected(let path):
            if let date = controller.lastTelemetryDate {
                return "\(path) • Last update \(date.formatted(date: .omitted, time: .standard))"
            }
            return path
        case .stopped:
            return "Save settings to start it again"
        }
    }

    private var statusColor: Color {
        switch controller.connectionState {
        case .searching: return .orange
        case .connected: return .green
        case .stopped: return .secondary
        }
    }
}

@MainActor
private struct Card<Content: View>: View {
    private let title: String?
    private let systemImage: String?
    private let content: Content

    init(
        title: String? = nil,
        systemImage: String? = nil,
        @ViewBuilder content: () -> Content
    ) {
        self.title = title
        self.systemImage = systemImage
        self.content = content()
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 13) {
            if let title, let systemImage {
                Label(title, systemImage: systemImage)
                    .font(.headline)
            }
            content
        }
        .padding(18)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(
            RoundedRectangle(cornerRadius: 14)
                .fill(Color(nsColor: .controlBackgroundColor))
        )
        .overlay(
            RoundedRectangle(cornerRadius: 14)
                .stroke(Color.primary.opacity(0.08), lineWidth: 1)
        )
    }
}
