import Darwin
import Foundation

enum DeckConnectionState: Equatable, Sendable {
    case searching
    case connected(String)
    case stopped
}

@main
struct SerialDeckLinkSourceTests {
    static func main() throws {
        var master: Int32 = -1
        var slave: Int32 = -1
        guard openpty(&master, &slave, nil, nil, nil) == 0,
              let slaveName = ttyname(slave) else {
            throw TestFailure("Could not create a pseudo-terminal.")
        }
        var settings = termios()
        guard tcgetattr(slave, &settings) == 0 else {
            close(master)
            close(slave)
            throw TestFailure("Could not read pseudo-terminal settings.")
        }
        cfmakeraw(&settings)
        guard tcsetattr(slave, TCSANOW, &settings) == 0 else {
            close(master)
            close(slave)
            throw TestFailure("Could not configure pseudo-terminal settings.")
        }
        let slavePath = String(cString: slaveName)

        let observed = ObservedState()
        let link = SerialDeckLink(
            requestedPath: slavePath,
            stateHandler: { state in observed.record(state) },
            frameHandler: { frame in observed.record(frame) }
        )
        link.startReceiving()
        defer {
            link.stopReceiving()
            link.disconnect()
            if slave >= 0 { close(slave) }
            close(master)
        }

        guard observed.connected.wait(timeout: .now() + 5) == .success else {
            throw TestFailure("Serial link did not connect to the pseudo-terminal.")
        }
        close(slave)
        slave = -1

        let expected = DeckFrame(
            type: .ping,
            sequence: 22,
            payload: Data("reconnect-test".utf8)
        )
        let encoded = try DeckProtocolV2.encode(expected)
        let written = encoded.withUnsafeBytes { bytes in
            Darwin.write(master, bytes.baseAddress!, bytes.count)
        }
        guard written == encoded.count else {
            throw TestFailure("Could not write the test frame to the pseudo-terminal.")
        }
        guard observed.frame.wait(timeout: .now() + 5) == .success,
              observed.lastFrame == expected else {
            throw TestFailure(
                "Serial link did not decode the test frame; states: \(observed.states)"
            )
        }

        close(master)
        master = -1
        guard observed.searchingAfterConnect.wait(timeout: .now() + 5) == .success else {
            throw TestFailure("Serial hangup did not return the link to searching.")
        }
        print("Serial deck link reconnect source test passed")
    }
}

private final class ObservedState: @unchecked Sendable {
    let connected = DispatchSemaphore(value: 0)
    let frame = DispatchSemaphore(value: 0)
    let searchingAfterConnect = DispatchSemaphore(value: 0)
    private let lock = NSLock()
    private var hasConnected = false
    private(set) var states: [String] = []
    private(set) var lastFrame: DeckFrame?

    func record(_ state: DeckConnectionState) {
        switch state {
        case .connected:
            states.append("connected")
            lock.lock()
            hasConnected = true
            lock.unlock()
            connected.signal()
        case .searching:
            states.append("searching")
            lock.lock()
            let shouldSignal = hasConnected
            lock.unlock()
            if shouldSignal { searchingAfterConnect.signal() }
        case .stopped:
            states.append("stopped")
            break
        }
    }

    func record(_ frame: DeckFrame) {
        lock.lock()
        lastFrame = frame
        lock.unlock()
        self.frame.signal()
    }
}

private struct TestFailure: LocalizedError {
    let message: String

    init(_ message: String) { self.message = message }
    var errorDescription: String? { message }
}
