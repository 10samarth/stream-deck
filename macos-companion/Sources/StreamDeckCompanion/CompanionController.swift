import Combine
import CoreGraphics
import Foundation
import ServiceManagement
import Security

enum DeckConfigurationSyncState: Equatable {
    case waiting
    case syncing
    case synced(Date)
    case firmwareUpdateRequired
}

@MainActor
final class CompanionController: ObservableObject {
    private enum Key {
        static let automaticPort = "automaticPort"
        static let portPath = "portPath"
        static let weatherEnabled = "weatherEnabled"
        static let latitude = "latitude"
        static let longitude = "longitude"
        static let temperatureUnit = "temperatureUnit"
        static let deckButtons = "deckButtons"
        static let localStatusEnabled = "localStatusEnabled"
        static let localStatusPort = "localStatusPort"
        static let localStatusExtensionID = "localStatusExtensionID"
        static let localStatusPairingKey = "localStatusPairingKey"
        static let firefoxContextEnabled = "firefoxContextEnabled"
        static let firefoxContextPairingKey = "firefoxContextPairingKey"
    }

    @Published var automaticPort: Bool
    @Published var portPath: String
    @Published var weatherEnabled: Bool
    @Published var latitude: String
    @Published var longitude: String
    @Published var temperatureUnit: TemperatureUnit
    @Published var localStatusEnabled: Bool
    @Published var localStatusPort: String
    @Published var localStatusExtensionID: String
    @Published private(set) var localStatusPairingKey: String
    @Published var firefoxContextEnabled: Bool {
        didSet {
            defaults.set(firefoxContextEnabled, forKey: Key.firefoxContextEnabled)
            configureFirefoxContext()
        }
    }
    let firefoxContextPairingKey: String
    @Published var deckButtons: [DeckButtonConfiguration]
    @Published private(set) var connectionState = DeckConnectionState.searching
    @Published private(set) var lastTelemetryDate: Date?
    @Published private(set) var errorMessage: String?
    @Published private(set) var launchAtLoginEnabled: Bool
    @Published private(set) var deckConfigurationSyncState =
        DeckConfigurationSyncState.waiting

    private let defaults: UserDefaults
    private let deckContext = DeckContextController()
    private var service: CompanionService?
    private var serviceID = UUID()
    private var protocolV2Ready = false
    private var deckCapabilities: UInt8?
    private var savedDeckButtons: [DeckButtonConfiguration]
    var deckFrameHandler: ((DeckFrame) -> Void)?
    var deckReadyHandler: (() -> Void)?

    init(defaults: UserDefaults = .standard) {
        self.defaults = defaults
        defaults.register(defaults: [
            Key.automaticPort: true,
            Key.weatherEnabled: false,
            Key.temperatureUnit: TemperatureUnit.celsius.rawValue
        ])
        automaticPort = defaults.bool(forKey: Key.automaticPort)
        portPath = defaults.string(forKey: Key.portPath) ?? ""
        weatherEnabled = defaults.bool(forKey: Key.weatherEnabled)
        latitude = defaults.string(forKey: Key.latitude) ?? ""
        longitude = defaults.string(forKey: Key.longitude) ?? ""
        temperatureUnit = TemperatureUnit(
            rawValue: defaults.string(forKey: Key.temperatureUnit) ?? ""
        ) ?? .celsius
        localStatusEnabled = defaults.bool(forKey: Key.localStatusEnabled)
        localStatusPort = defaults.string(forKey: Key.localStatusPort) ?? "3977"
        localStatusExtensionID = defaults.string(forKey: Key.localStatusExtensionID) ?? ""
        localStatusPairingKey = Self.loadPairingKey(Key.localStatusPairingKey, from: defaults)
        firefoxContextPairingKey = Self.loadPairingKey(Key.firefoxContextPairingKey, from: defaults)
        firefoxContextEnabled = defaults.bool(forKey: Key.firefoxContextEnabled)
        let savedButtons = Self.loadDeckButtons(from: defaults)
        savedDeckButtons = savedButtons
        deckButtons = savedButtons
        launchAtLoginEnabled = SMAppService.mainApp.status == .enabled

        restart()
        configureFirefoxContext()
    }

    func saveAndRestart() {
        do {
            let configuration = try currentConfiguration()
            defaults.set(automaticPort, forKey: Key.automaticPort)
            defaults.set(portPath, forKey: Key.portPath)
            defaults.set(weatherEnabled, forKey: Key.weatherEnabled)
            defaults.set(latitude, forKey: Key.latitude)
            defaults.set(longitude, forKey: Key.longitude)
            defaults.set(temperatureUnit.rawValue, forKey: Key.temperatureUnit)
            defaults.set(localStatusEnabled, forKey: Key.localStatusEnabled)
            defaults.set(localStatusPort, forKey: Key.localStatusPort)
            defaults.set(localStatusExtensionID, forKey: Key.localStatusExtensionID)
            defaults.set(localStatusPairingKey, forKey: Key.localStatusPairingKey)
            errorMessage = nil
            start(configuration: configuration)
        } catch {
            errorMessage = error.localizedDescription
        }
    }

    func restart() {
        do {
            let configuration = try currentConfiguration()
            errorMessage = nil
            start(configuration: configuration)
        } catch {
            errorMessage = error.localizedDescription
        }
    }

    func setLaunchAtLogin(_ enabled: Bool) {
        do {
            if enabled {
                try SMAppService.mainApp.register()
            } else {
                try SMAppService.mainApp.unregister()
            }
            launchAtLoginEnabled = SMAppService.mainApp.status == .enabled
            errorMessage = nil
        } catch {
            launchAtLoginEnabled = SMAppService.mainApp.status == .enabled
            errorMessage = "Could not update launch at login: \(error.localizedDescription)"
        }
    }

    func saveAndSyncDeckButtons() {
        do {
            let lines = try DeckButtonConfiguration.protocolLines(for: deckButtons)
            let data = try JSONEncoder().encode(deckButtons)
            defaults.set(data, forKey: Key.deckButtons)
            savedDeckButtons = deckButtons
            errorMessage = nil
            syncDeckButtons(lines)
        } catch {
            errorMessage = error.localizedDescription
        }
    }

    var deckPageCount: Int { deckButtons.count / DeckButtonConfiguration.buttonsPerPage }

    func addDeckPage() {
        guard deckPageCount < DeckButtonConfiguration.maximumPageCount else { return }
        let firstSlot = deckButtons.count
        let endSlot = firstSlot + DeckButtonConfiguration.buttonsPerPage
        deckButtons.append(contentsOf: (firstSlot..<endSlot).map(DeckButtonConfiguration.empty(at:)))
    }

    func deleteDeckPage(at page: Int) -> Bool {
        guard let remaining = DeckButtonConfiguration.removingPage(page, from: deckButtons) else {
            return false
        }
        deckButtons = remaining
        return true
    }

    func restoreDefaultDeckButtons() {
        deckButtons = DeckButtonConfiguration.defaults
    }

    func dismissError() {
        errorMessage = nil
    }

    func regenerateLocalStatusKey() {
        localStatusPairingKey = Self.generatePairingKey()
        defaults.set(localStatusPairingKey, forKey: Key.localStatusPairingKey)
    }

    func sendDeckFrame(type: DeckMessageType, payload: Data) {
        guard protocolV2Ready else { return }
        service?.sendDeckFrame(type: type, payload: payload)
    }

    func requestContextShortcutAccess() {
        _ = CGRequestPostEventAccess()
    }

    private func configureFirefoxContext() {
        do {
            try deckContext.configureFirefox(enabled: firefoxContextEnabled,
                                             pairingKey: firefoxContextPairingKey)
        } catch {
            errorMessage = error.localizedDescription
        }
    }

    private func currentConfiguration() throws -> CompanionConfiguration {
        try CompanionConfiguration.validated(
            automaticPort: automaticPort,
            portPath: portPath,
            weatherEnabled: weatherEnabled,
            latitude: latitude,
            longitude: longitude,
            temperatureUnit: temperatureUnit,
            localStatusEnabled: localStatusEnabled,
            localStatusPort: localStatusPort,
            localStatusExtensionID: localStatusExtensionID,
            localStatusPairingKey: localStatusPairingKey
        )
    }

    private func start(configuration: CompanionConfiguration) {
        let newServiceID = UUID()
        serviceID = newServiceID
        service?.stop()
        deckContext.stop()
        connectionState = .searching
        protocolV2Ready = false
        deckCapabilities = nil
        lastTelemetryDate = nil
        deckConfigurationSyncState = .waiting

        let newService = CompanionService(configuration: configuration) {
            [weak self] event in
            DispatchQueue.main.async { [weak self] in
                self?.handle(event, serviceID: newServiceID)
            }
        }
        service = newService
        newService.start()
    }

    private func handle(_ event: CompanionEvent, serviceID: UUID) {
        guard self.serviceID == serviceID, service != nil else { return }
        switch event {
        case .connectionChanged(let state):
            connectionState = state
            switch state {
            case .connected:
                syncSavedDeckButtons()
            case .searching, .stopped:
                deckContext.stop()
                protocolV2Ready = false
                deckCapabilities = nil
                deckConfigurationSyncState = .waiting
            }
        case .telemetrySent(let date):
            lastTelemetryDate = date
        case .weatherFailed(let message):
            errorMessage = "Weather update failed: \(message)"
        case .localStatusFailed(let message):
            errorMessage = "Local status display: \(message)"
        case .deckConfigurationSent(let date):
            deckConfigurationSyncState = .synced(date)
        case .deckConfigurationFailed:
            deckConfigurationSyncState = .waiting
        case .deckFrameReceived(let frame):
            if frame.type == .hello,
               case .connected = connectionState,
               frame.payload.first == DeckProtocolV2.version {
                protocolV2Ready = true
                deckCapabilities = frame.payload.dropFirst().first ?? 0
                if deckConfigurationSyncState == .waiting {
                    syncSavedDeckButtons()
                }
                if let deckCapabilities, deckCapabilities & DeckProtocolV2.contextCapability != 0,
                   let service {
                    deckContext.start { [weak service] payload in
                        service?.sendContextSnapshot(payload)
                    }
                }
                deckReadyHandler?()
            } else if frame.type == .runShellCommand {
                runShellCommand(from: frame.payload)
            } else if frame.type == .contextTap {
                if let deckCapabilities, deckCapabilities & DeckProtocolV2.contextCapability != 0,
                   !deckContext.handleTap(frame.payload) {
                    errorMessage = "In Deck Buttons, use Allow Keyboard Shortcuts to give the companion macOS Accessibility access."
                }
            } else {
                deckFrameHandler?(frame)
            }
        }
    }

    private func syncSavedDeckButtons() {
        do {
            syncDeckButtons(try DeckButtonConfiguration.protocolLines(for: savedDeckButtons))
        } catch {
            deckConfigurationSyncState = .waiting
            errorMessage = error.localizedDescription
        }
    }

    private func syncDeckButtons(_ lines: [String]) {
        guard case .connected = connectionState, let service else {
            deckConfigurationSyncState = .waiting
            return
        }
        var requiredCapabilities: UInt8 = 0
        if savedDeckButtons.count > DeckButtonConfiguration.defaults.count {
            requiredCapabilities |= DeckProtocolV2.expandedPagesCapability
        }
        if savedDeckButtons.contains(where: { $0.kind == .shellCommand }) {
            requiredCapabilities |= DeckProtocolV2.shellCommandCapability
        }
        if requiredCapabilities != 0 {
            guard let deckCapabilities else {
                deckConfigurationSyncState = .waiting
                return
            }
            guard deckCapabilities & requiredCapabilities == requiredCapabilities else {
                deckConfigurationSyncState = .firmwareUpdateRequired
                return
            }
        }
        deckConfigurationSyncState = .syncing
        service.sendDeckConfiguration(lines)
    }

    private func runShellCommand(from payload: Data) {
        guard case .connected = connectionState, let deckCapabilities,
              deckCapabilities & DeckProtocolV2.shellCommandCapability != 0,
              let identifier = String(data: payload, encoding: .ascii),
              let commandID = UUID(uuidString: identifier),
              let button = savedDeckButtons.first(where: {
                  $0.kind == .shellCommand && $0.shellCommand?.id == commandID
              }),
              let command = button.shellCommand else { return }

        Task {
            do {
                try await command.run()
            } catch {
                errorMessage = "\(button.label): \(error.localizedDescription)"
            }
        }
    }

    private static func loadDeckButtons(
        from defaults: UserDefaults
    ) -> [DeckButtonConfiguration] {
        guard let data = defaults.data(forKey: Key.deckButtons),
              let buttons = try? JSONDecoder().decode(
                [DeckButtonConfiguration].self,
                from: data
              ),
              (try? DeckButtonConfiguration.protocolLines(for: buttons)) != nil else {
            return DeckButtonConfiguration.defaults
        }
        return buttons
    }

    private static func generatePairingKey() -> String {
        var bytes = [UInt8](repeating: 0, count: 32)
        let result = SecRandomCopyBytes(kSecRandomDefault, bytes.count, &bytes)
        precondition(result == errSecSuccess, "Secure random generation failed")
        return bytes.map { String(format: "%02x", $0) }.joined()
    }

    private static func loadPairingKey(_ preference: String, from defaults: UserDefaults) -> String {
        if let key = defaults.string(forKey: preference), (32...64).contains(key.count) {
            return key
        }
        let key = generatePairingKey()
        defaults.set(key, forKey: preference)
        return key
    }
}
