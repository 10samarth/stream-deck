import Foundation

enum DeckConnectionState: Equatable, Sendable {
    case searching
    case connected(String)
    case stopped
}

@main
struct LiveDeckSmoke {
    static func main() throws {
        let path = CommandLine.arguments.dropFirst().first
            ?? "/dev/cu.usbmodem1101"
        let observed = Observed()
        let link = SerialDeckLink(
            requestedPath: path,
            stateHandler: { state in observed.state(state) },
            frameHandler: { frame in observed.frame(frame) }
        )
        link.startReceiving()
        defer {
            link.stopReceiving()
            link.disconnect()
        }

        guard observed.hello.wait(timeout: .now() + 10) == .success else {
            throw SmokeFailure("Timed out waiting for firmware HELLO response.")
        }
        guard observed.lastHelloPayload == Data([DeckProtocolV2.version]) else {
            throw SmokeFailure("Firmware HELLO payload did not negotiate protocol v2.")
        }

        let pingPayload = Data("live-deck-smoke".utf8)
        guard link.send(type: .ping, payload: pingPayload) else {
            throw SmokeFailure("Could not send PING to the deck.")
        }
        guard observed.ping.wait(timeout: .now() + 5) == .success,
              observed.lastPingPayload == pingPayload else {
            throw SmokeFailure("Firmware did not echo the v2 PING payload.")
        }
        print("Live deck protocol smoke passed")
    }
}

private final class Observed: @unchecked Sendable {
    let hello = DispatchSemaphore(value: 0)
    let ping = DispatchSemaphore(value: 0)
    private let lock = NSLock()
    private(set) var lastHelloPayload: Data?
    private(set) var lastPingPayload: Data?

    func state(_ state: DeckConnectionState) { _ = state }

    func frame(_ frame: DeckFrame) {
        lock.lock()
        defer { lock.unlock() }
        switch frame.type {
        case .hello:
            lastHelloPayload = frame.payload
            hello.signal()
        case .ping:
            lastPingPayload = frame.payload
            ping.signal()
        default:
            break
        }
    }
}

private struct SmokeFailure: LocalizedError {
    let message: String

    init(_ message: String) { self.message = message }
    var errorDescription: String? { message }
}
