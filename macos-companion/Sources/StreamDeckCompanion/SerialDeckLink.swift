import Darwin
import Foundation

final class SerialDeckLink: @unchecked Sendable {
    private let requestedPath: String?
    private let stateHandler: @Sendable (DeckConnectionState) -> Void
    private let frameHandler: @Sendable (DeckFrame) -> Void
    private let lock = NSLock()
    private var fileDescriptor: Int32 = -1
    private var connectedPath: String?
    private var lastSearch = Date.distantPast
    private var nextSequence: UInt16 = 0
    private var receiveTask: Task<Void, Never>?
    private var decoder = DeckFrameDecoder()

    init(
        requestedPath: String?,
        stateHandler: @escaping @Sendable (DeckConnectionState) -> Void,
        frameHandler: @escaping @Sendable (DeckFrame) -> Void = { _ in }
    ) {
        self.requestedPath = requestedPath
        self.stateHandler = stateHandler
        self.frameHandler = frameHandler
        stateHandler(.searching)
    }

    deinit {
        receiveTask?.cancel()
        lock.lock()
        disconnectLocked()
        lock.unlock()
    }

    func startReceiving() {
        lock.lock()
        guard receiveTask == nil else {
            lock.unlock()
            return
        }
        receiveTask = Task.detached { [weak self] in
            await self?.receiveLoop()
        }
        lock.unlock()
    }

    func stopReceiving() {
        lock.lock()
        let task = receiveTask
        receiveTask = nil
        lock.unlock()
        task?.cancel()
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

    @discardableResult
    func send(type: DeckMessageType, payload: Data = Data()) -> Bool {
        lock.lock()
        defer { lock.unlock() }

        guard connectIfNeededLocked() else {
            return false
        }

        return sendFrameLocked(type: type, payload: payload)
    }

    private func writeLineLocked(_ line: String) -> Bool {
        let payload = Data((line + "\n").utf8)
        return writeBytesLocked(payload)
    }

    private func sendFrameLocked(type: DeckMessageType, payload: Data) -> Bool {
        let frame = DeckFrame(
            type: type,
            sequence: nextSequence,
            payload: payload
        )
        nextSequence &+= 1
        guard let encoded = try? DeckProtocolV2.encode(frame) else {
            return false
        }
        return writeBytesLocked(encoded)
    }

    private func writeBytesLocked(_ payload: Data) -> Bool {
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

            if written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) {
                var descriptor = pollfd(
                    fd: fileDescriptor,
                    events: Int16(POLLOUT),
                    revents: 0
                )
                if Darwin.poll(&descriptor, 1, 100) > 0 {
                    continue
                }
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

        guard configurePortLocked(descriptor) else {
            Darwin.close(descriptor)
            return false
        }

        fileDescriptor = descriptor
        connectedPath = path
        decoder = DeckFrameDecoder()
        stateHandler(.connected(path))
        _ = sendFrameLocked(
            type: .hello,
            payload: Data([DeckProtocolV2.version])
        )
        return true
    }

    private func configurePortLocked(_ descriptor: Int32) -> Bool {
        var settings = termios()
        guard tcgetattr(descriptor, &settings) == 0 else {
            return false
        }

        cfmakeraw(&settings)
        settings.c_cflag |= tcflag_t(CLOCAL | CREAD)
        _ = cfsetispeed(&settings, speed_t(B115200))
        _ = cfsetospeed(&settings, speed_t(B115200))
        guard tcsetattr(descriptor, TCSANOW, &settings) == 0 else {
            return false
        }

        // Native TinyUSB CDC reports itself connected only after both modem
        // control lines are asserted. Some macOS CDC drivers do not assert
        // RTS when a nonblocking /dev/cu.usbmodem descriptor is opened.
        var modemLines: Int32 = TIOCM_DTR | TIOCM_RTS
        _ = ioctl(descriptor, TIOCMBIS, &modemLines)
        return true
    }

    private func receiveLoop() async {
        while !Task.isCancelled {
            let frames = readFrames()
            frames.forEach(frameHandler)
            try? await Task.sleep(for: .milliseconds(10))
        }
    }

    private func readFrames() -> [DeckFrame] {
        lock.lock()
        defer { lock.unlock() }

        guard connectIfNeededLocked() else {
            return []
        }

        var received = Data()
        var bytes = [UInt8](repeating: 0, count: 2_048)
        while true {
            let count = Darwin.read(fileDescriptor, &bytes, bytes.count)
            if count > 0 {
                received.append(contentsOf: bytes.prefix(count))
                if count < bytes.count {
                    break
                }
                continue
            }
            if count == 0 {
                disconnectLocked()
                stateHandler(.searching)
                return []
            }
            if errno == EAGAIN || errno == EWOULDBLOCK {
                break
            }

            disconnectLocked()
            stateHandler(.searching)
            return []
        }

        return received.isEmpty ? [] : decoder.append(received)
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
        decoder = DeckFrameDecoder()
    }
}
