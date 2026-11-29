import Foundation

struct FirefoxContextReport: Decodable, Equatable, Sendable {
    enum Kind: String, Decodable, Sendable {
        case browsing, playing, paused, chatgpt
    }

    let kind: Kind
    let target: UUID?
}

final class FirefoxContextBridge: @unchecked Sendable {
    enum Action: String, Encodable, Sendable {
        case play, pause, newChat, closeOtherTabs, toggleBookmark
    }

    private struct Command: Encodable {
        let action: Action
        let target: UUID
    }

    static let port: UInt16 = 3978
    private let clock = ContinuousClock()
    private let lock = NSLock()
    private var latest: (report: FirefoxContextReport, receivedAt: ContinuousClock.Instant)?
    private var pending: (command: Command, expiresAt: ContinuousClock.Instant)?

    func makeReceiver(pairingKey: String) -> LocalStatusReceiver {
        LocalStatusReceiver(
            port: Self.port,
            label: "Firefox Context",
            path: "/api/context/firefox",
            pairingKey: pairingKey,
            allowsOrigin: { origin in
                let prefix = "moz-extension://"
                return origin.hasPrefix(prefix) &&
                    UUID(uuidString: String(origin.dropFirst(prefix.count))) != nil
            },
            handleJSON: { [weak self] in self?.exchange($0) }
        )
    }

    func current() -> FirefoxContextReport? {
        lock.withLock {
            guard let latest, latest.receivedAt.duration(to: clock.now) < .seconds(2) else {
                return nil
            }
            return latest.report
        }
    }

    func enqueue(_ action: Action, for report: FirefoxContextReport) {
        lock.withLock {
            guard let latest, latest.report == report, let target = report.target,
                  latest.receivedAt.duration(to: clock.now) < .seconds(2) else { return }
            pending = (Command(action: action, target: target), clock.now + .seconds(1))
        }
    }

    func exchange(_ body: Data) -> Data? {
        guard let report = try? JSONDecoder().decode(FirefoxContextReport.self, from: body),
              report.kind == .browsing || report.target != nil else { return nil }

        return lock.withLock {
            let now = clock.now
            defer { latest = (report, now) }
            guard let pending else { return Data() }
            self.pending = nil
            guard pending.expiresAt > now, latest?.report == report,
                  pending.command.target == report.target else { return Data() }
            return try? JSONEncoder().encode(pending.command)
        }
    }
}
