import Darwin
import Foundation

final class SerialDeckLink: @unchecked Sendable {
    private let requestedPath: String?
    private let lock = NSLock()
    private var fileDescriptor: Int32 = -1
    private var connectedPath: String?
    private var lastSearch = Date.distantPast

    init(requestedPath: String?) {
        self.requestedPath = requestedPath
    }

    deinit {
        lock.lock()
        disconnectLocked()
        lock.unlock()
    }

    func send(_ line: String) {
        lock.lock()
        defer { lock.unlock() }

        guard connectIfNeededLocked() else {
            return
        }

        let payload = Data((line + "\n").utf8)
        let written = payload.withUnsafeBytes { buffer -> Int in
            guard let baseAddress = buffer.baseAddress else { return 0 }
            return Darwin.write(fileDescriptor, baseAddress, buffer.count)
        }

        if written != payload.count {
            let path = connectedPath ?? "USB device"
            disconnectLocked()
            fputs("Disconnected from \(path).\n", stderr)
        }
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
        print("Connected to \(path)")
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
