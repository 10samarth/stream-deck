import Darwin
import Foundation

final class SerialDeckLink: @unchecked Sendable {
    private let requestedPath: String?
    private let stateHandler: @Sendable (DeckConnectionState) -> Void
    private let lock = NSLock()
    private var fileDescriptor: Int32 = -1
    private var connectedPath: String?
    private var lastSearch = Date.distantPast

    init(
        requestedPath: String?,
        stateHandler: @escaping @Sendable (DeckConnectionState) -> Void
    ) {
        self.requestedPath = requestedPath
        self.stateHandler = stateHandler
        stateHandler(.searching)
    }

    deinit {
        lock.lock()
        disconnectLocked()
        lock.unlock()
    }

    @discardableResult
    func send(_ line: String) -> Bool {
        lock.lock()
        defer { lock.unlock() }

        guard connectIfNeededLocked() else {
            return false
        }

        return writeLineLocked(line)
    }

    @discardableResult
    func send(lines: [String]) -> Bool {
        lock.lock()
        defer { lock.unlock() }

        guard connectIfNeededLocked() else {
            return false
        }

        for line in lines where !writeLineLocked(line) {
            return false
        }
        return true
    }

    private func writeLineLocked(_ line: String) -> Bool {
        let payload = Data((line + "\n").utf8)
        var offset = 0
        while offset < payload.count {
            let written = payload.withUnsafeBytes { buffer -> Int in
                guard let baseAddress = buffer.baseAddress else { return -1 }
                return Darwin.write(
                    fileDescriptor,
                    baseAddress.advanced(by: offset),
                    buffer.count - offset
                )
            }

            if written <= 0 {
                disconnectLocked()
                stateHandler(.searching)
                return false
            }
            offset += written
        }
        return true
    }

    func disconnect() {
        lock.lock()
        disconnectLocked()
        lock.unlock()
    }

    private func connectIfNeededLocked() -> Bool {
        if fileDescriptor >= 0 {
            return true
        }

        let now = Date()
        guard now.timeIntervalSince(lastSearch) >= 2 else {
            return false
        }
        lastSearch = now

        guard let path = requestedPath ?? discoverPort() else {
            return false
        }

        let descriptor = Darwin.open(path, O_RDWR | O_NOCTTY | O_NONBLOCK)
        guard descriptor >= 0 else {
            return false
        }

        _ = fcntl(descriptor, F_SETFL, 0)
        fileDescriptor = descriptor
        connectedPath = path
        stateHandler(.connected(path))
        return true
    }

    private func discoverPort() -> String? {
        guard let entries = try? FileManager.default.contentsOfDirectory(
            atPath: "/dev"
        ) else {
            return nil
        }

        return entries
            .filter { $0.hasPrefix("cu.usbmodem") }
            .sorted()
            .first
            .map { "/dev/\($0)" }
    }

    private func disconnectLocked() {
        if fileDescriptor >= 0 {
            Darwin.close(fileDescriptor)
        }
        fileDescriptor = -1
        connectedPath = nil
    }
}
