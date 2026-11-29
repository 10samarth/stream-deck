import AppKit
import Carbon
import Combine
import CoreGraphics
import Foundation

enum DeckContextProfile: UInt8 {
    case launcher = 0
    case firefoxPlaying = 2
    case firefoxPaused = 3
    case vsCode = 4
    case chatGPT = 5
    case chatGPTWeb = 6
    // Keep the previous Firefox layout (1) from sending taps for these actions.
    case firefox = 7
}

enum DeckContextPayload {
    static func snapshot(_ profile: DeckContextProfile, generation: UInt32) -> Data {
        var littleEndian = generation.littleEndian
        return Data([1, profile.rawValue]) + withUnsafeBytes(of: &littleEndian) { Data($0) }
    }

    static func tap(_ payload: Data) -> (slot: Int, generation: UInt32)? {
        guard payload.count == 6, payload.first == 1 else { return nil }
        let bytes = Array(payload)
        guard bytes[1] < 4 else { return nil }
        let generation = UInt32(bytes[2]) | (UInt32(bytes[3]) << 8) |
            (UInt32(bytes[4]) << 16) | (UInt32(bytes[5]) << 24)
        return (Int(bytes[1]), generation)
    }
}

@MainActor
final class DeckContextController {
    private static let firefoxBundleID = "org.mozilla.firefox"

    private struct Target: Equatable {
        var profile: DeckContextProfile = .launcher
        var pid: pid_t = 0
        var firefox: FirefoxContextReport?
    }

    private struct Shortcut {
        let key: CGKeyCode
        let flags: CGEventFlags

        init(_ key: Int, _ flags: CGEventFlags = []) {
            self.key = CGKeyCode(key)
            self.flags = flags
        }

        func post(to pid: pid_t) {
            let source = CGEventSource(stateID: .privateState)
            guard let down = CGEvent(keyboardEventSource: source, virtualKey: key, keyDown: true),
                  let up = CGEvent(keyboardEventSource: source, virtualKey: key, keyDown: false) else { return }
            down.flags = flags
            up.flags = flags
            down.postToPid(pid)
            up.postToPid(pid)
        }
    }

    private static let codeShortcuts = [
        Shortcut(kVK_F5), Shortcut(kVK_F9), Shortcut(kVK_ANSI_Grave, .maskControl),
        Shortcut(kVK_ANSI_P, .maskCommand),
    ]
    private static let chatGPTShortcuts = [
        Shortcut(kVK_ANSI_N, .maskCommand), Shortcut(kVK_ANSI_N, [.maskCommand, .maskShift]),
        Shortcut(kVK_ANSI_K, [.maskCommand, .maskShift]), Shortcut(kVK_ANSI_B, .maskCommand),
    ]
    private static let webShortcuts = [
        Shortcut(kVK_ANSI_K, .maskCommand), Shortcut(kVK_ANSI_F, .maskCommand),
        Shortcut(kVK_ANSI_T, [.maskCommand, .maskShift]),
    ]

    private let clock = ContinuousClock()
    private var activationObserver: AnyCancellable?
    private var timer: Task<Void, Never>?
    private var send: ((Data) -> Void)?
    private var target = Target()
    private var generation = UInt32.random(in: UInt32.min...UInt32.max)
    private var lastSent: ContinuousClock.Instant?
    private var firefoxBridge: FirefoxContextBridge?
    private var firefoxReceiver: LocalStatusReceiver?

    func configureFirefox(enabled: Bool, pairingKey: String) throws {
        firefoxReceiver?.stop()
        firefoxReceiver = nil
        firefoxBridge = nil
        defer { refresh() }
        guard enabled else { return }
        let bridge = FirefoxContextBridge()
        let receiver = bridge.makeReceiver(pairingKey: pairingKey)
        try receiver.start()
        firefoxBridge = bridge
        firefoxReceiver = receiver
    }

    func start(send: @escaping (Data) -> Void) {
        guard timer == nil else { return }
        self.send = send
        activationObserver = NSWorkspace.shared.notificationCenter
            .publisher(for: NSWorkspace.didActivateApplicationNotification)
            .sink { [weak self] _ in
                Task { @MainActor [weak self] in self?.refresh() }
            }
        refresh()
        timer = Task { [weak self] in
            while !Task.isCancelled {
                try? await Task.sleep(for: .milliseconds(250))
                guard let self, !Task.isCancelled else { return }
                self.refresh()
            }
        }
    }

    func stop() {
        send = nil
        timer?.cancel()
        timer = nil
        activationObserver = nil
        lastSent = nil
        generation &+= 1
    }

    // Returns false only when a valid shortcut needs macOS Accessibility permission.
    func handleTap(_ payload: Data) -> Bool {
        refresh()
        guard let tap = DeckContextPayload.tap(payload), tap.generation == generation else { return true }
        let shortcut: Shortcut
        switch target.profile {
        case .launcher:
            return true
        case .firefoxPlaying, .firefoxPaused:
            if tap.slot == 0, let report = target.firefox {
                firefoxBridge?.enqueue(target.profile == .firefoxPlaying ? .pause : .play, for: report)
            }
            return true
        case .firefox:
            guard NSWorkspace.shared.frontmostApplication?.processIdentifier == target.pid else { return true }
            switch tap.slot {
            case 0:
                shortcut = Shortcut(kVK_ANSI_B, .maskCommand)
            case 2:
                shortcut = Shortcut(kVK_ANSI_T, [.maskCommand, .maskShift])
            default:
                if let report = target.firefox {
                    firefoxBridge?.enqueue(tap.slot == 1 ? .closeOtherTabs : .toggleBookmark, for: report)
                }
                return true
            }
        case .vsCode:
            shortcut = Self.codeShortcuts[tap.slot]
        case .chatGPT:
            shortcut = Self.chatGPTShortcuts[tap.slot]
        case .chatGPTWeb:
            if tap.slot == 0, let report = target.firefox {
                firefoxBridge?.enqueue(.newChat, for: report)
                return true
            }
            guard tap.slot > 0 else { return true }
            shortcut = Self.webShortcuts[tap.slot - 1]
        }
        guard CGPreflightPostEventAccess() else { return false }
        guard NSWorkspace.shared.frontmostApplication?.processIdentifier == target.pid else { return true }
        shortcut.post(to: target.pid)
        return true
    }

    private func refresh() {
        guard let send else { return }
        let current = frontmostTarget()
        let now = clock.now
        if current != target {
            target = current
            generation &+= 1
        } else if let lastSent, lastSent.duration(to: now) < .seconds(1) {
            return
        }
        lastSent = now
        send(DeckContextPayload.snapshot(target.profile, generation: generation))
    }

    private func frontmostTarget() -> Target {
        guard let app = NSWorkspace.shared.frontmostApplication else { return Target() }
        let pid = app.processIdentifier
        let firefoxReport = firefoxBridge?.current()
        if app.bundleIdentifier != Self.firefoxBundleID,
           let firefoxReport, firefoxReport.kind == .playing,
           let firefox = NSRunningApplication.runningApplications(
             withBundleIdentifier: Self.firefoxBundleID
           ).first {
            return Self.firefoxMediaTarget(firefoxReport, pid: firefox.processIdentifier)
        }
        switch app.bundleIdentifier {
        case Self.firefoxBundleID:
            guard let report = firefoxReport else {
                return Target(profile: .firefox, pid: pid)
            }
            switch report.kind {
            case .browsing: return Target(profile: .firefox, pid: pid, firefox: report)
            case .playing, .paused: return Self.firefoxMediaTarget(report, pid: pid)
            case .chatgpt: return Target(profile: .chatGPTWeb, pid: pid, firefox: report)
            }
        case "com.microsoft.VSCode", "com.microsoft.VSCodeInsiders":
            return Target(profile: .vsCode, pid: pid)
        case "com.openai.chat", "com.openai.codex":
            return Target(profile: .chatGPT, pid: pid)
        default:
            guard let report = firefoxReport, report.kind == .paused,
                  let firefox = NSRunningApplication.runningApplications(
                    withBundleIdentifier: Self.firefoxBundleID
                  ).first else { return Target() }
            return Self.firefoxMediaTarget(report, pid: firefox.processIdentifier)
        }
    }

    private static func firefoxMediaTarget(_ report: FirefoxContextReport, pid: pid_t) -> Target {
        Target(profile: report.kind == .playing ? .firefoxPlaying : .firefoxPaused,
               pid: pid, firefox: report)
    }
}
