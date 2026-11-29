import Foundation

enum DeckConnectionState: Equatable, Sendable {
    case searching
    case connected(String)
    case stopped
}

enum CompanionEvent: Sendable {
    case connectionChanged(DeckConnectionState)
    case telemetrySent(Date)
    case weatherFailed(String)
    case localStatusFailed(String)
    case deckConfigurationSent(Date)
    case deckConfigurationFailed
    case deckFrameReceived(DeckFrame)
}

final class CompanionService: @unchecked Sendable {
    typealias EventHandler = @Sendable (CompanionEvent) -> Void

    private let configuration: CompanionConfiguration
    private let eventHandler: EventHandler
    private let link: SerialDeckLink
    private let lock = NSLock()
    private let deckUpdateQueue = DispatchQueue(label: "DeckUpdates")
    private var tasks: [Task<Void, Never>] = []
    private var localStatusReceiver: LocalStatusReceiver?
    private var inFlightSince: Date?

    init(
        configuration: CompanionConfiguration,
        eventHandler: @escaping EventHandler
    ) {
        self.configuration = configuration
        self.eventHandler = eventHandler
        link = SerialDeckLink(
            requestedPath: configuration.portPath,
            stateHandler: { state in
                eventHandler(.connectionChanged(state))
            },
            frameHandler: { frame in
                eventHandler(.deckFrameReceived(frame))
            }
        )
    }

    func start() {
        lock.lock()
        guard tasks.isEmpty else {
            lock.unlock()
            return
        }
        tasks = [
            Task.detached { [self] in await runTelemetry() },
            Task.detached { [self] in await runBattery() },
            Task.detached { [self] in await runWeather() }
        ]
        if configuration.localStatusEnabled {
            let receiver = LocalStatusReceiver(
                port: configuration.localStatusPort,
                extensionID: configuration.localStatusExtensionID,
                pairingKey: configuration.localStatusPairingKey
            ) { [weak self] snapshot in
                self?.receiveLocalStatus(snapshot)
            }
            do {
                try receiver.start()
                localStatusReceiver = receiver
            } catch {
                eventHandler(.localStatusFailed(error.localizedDescription))
            }
        }
        link.startReceiving()
        lock.unlock()
    }

    func stop() {
        lock.lock()
        let runningTasks = tasks
        tasks.removeAll()
        let receiver = localStatusReceiver
        localStatusReceiver = nil
        lock.unlock()

        runningTasks.forEach { $0.cancel() }
        receiver?.stop()
        link.stopReceiving()
        link.disconnect()
        eventHandler(.connectionChanged(.stopped))
    }

    func sendDeckConfiguration(_ lines: [String]) {
        deckUpdateQueue.async { [self] in
            lock.lock()
            guard !tasks.isEmpty else {
                lock.unlock()
                return
            }
            let sent = link.send(lines: lines)
            lock.unlock()
            if sent {
                eventHandler(.deckConfigurationSent(Date()))
            } else {
                eventHandler(.deckConfigurationFailed)
            }
        }
    }

    func sendDeckFrame(type: DeckMessageType, payload: Data) {
        Task.detached { [self] in
            _ = link.send(type: type, payload: payload)
        }
    }

    func sendContextSnapshot(_ payload: Data) {
        deckUpdateQueue.async { [self] in
            lock.withLock {
                guard !tasks.isEmpty else { return }
                _ = link.send(type: .contextSnapshot, payload: payload)
            }
        }
    }

    private func receiveLocalStatus(_ snapshot: USVSBStatus) {
        let now = Date()
        lock.lock()
        if snapshot.activeCheck.inFlight {
            if inFlightSince == nil { inFlightSince = now }
        } else {
            inFlightSince = nil
        }
        let since = inFlightSince
        lock.unlock()
        _ = link.send(type: .usvsbStatus,
                      payload: USVSBStatusPayload.encode(snapshot, now: now, inFlightSince: since))
    }

    private func runTelemetry() async {
        let metrics = SystemMetricsSampler()
        let calendar = Calendar.current

        while !Task.isCancelled {
            let components = calendar.dateComponents(
                [.weekday, .month, .day, .hour, .minute, .second],
                from: Date()
            )
            var sent = false
            if let hour = components.hour,
               let minute = components.minute,
               let second = components.second {
                sent = link.send("TIME \(hour) \(minute) \(second)") || sent
            }
            if let weekday = components.weekday,
               let month = components.month,
               let day = components.day {
                sent = link.send("DATE \(weekday) \(month) \(day)") || sent
            }

            if let reading = metrics.sample() {
                let cpuTenths = Int((reading.cpuPercent * 10).rounded())
                let ramTenths = Int((reading.ramPercent * 10).rounded())
                sent = link.send("METRICS \(cpuTenths) \(ramTenths)") || sent
            }

            if let volume = SystemVolumeReader.read() {
                sent = link.send(
                    "VOLUME \(volume.percent) \(volume.muted ? 1 : 0)"
                ) || sent
            }

            if sent {
                eventHandler(.telemetrySent(Date()))
            }
            try? await Task.sleep(for: .seconds(1))
        }
    }

    private func runBattery() async {
        while !Task.isCancelled {
            if let percent = MacBatteryReader.readPercent() {
                _ = link.send("BATTERY \(percent)")
            }
            try? await Task.sleep(for: .seconds(30))
        }
    }

    private func runWeather() async {
        guard let latitude = configuration.latitude,
              let longitude = configuration.longitude else {
            return
        }

        let client = WeatherClient(
            latitude: latitude,
            longitude: longitude,
            unit: configuration.temperatureUnit
        )
        while !Task.isCancelled {
            do {
                let reading = try await client.fetch()
                _ = link.send(
                    "WEATHER \(reading.temperatureTenths) " +
                    "\(reading.unit.protocolValue) \(reading.code) " +
                    reading.description
                )
            } catch is CancellationError {
                return
            } catch {
                eventHandler(.weatherFailed(error.localizedDescription))
            }
            try? await Task.sleep(for: .seconds(900))
        }
    }
}
