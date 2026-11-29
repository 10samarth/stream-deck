import Darwin
import Foundation

enum LocalStatusReceiverError: LocalizedError {
    case bindFailed

    var errorDescription: String? {
        "Could not listen for USVSB status on 127.0.0.1. Check whether the port is already in use."
    }
}

final class LocalStatusReceiver: @unchecked Sendable {
    private let port: UInt16
    private let allowedOrigin: String
    private let key: [UInt8]
    private let onSnapshot: @Sendable (USVSBStatus) -> Void
    private let lock = NSLock()
    private var listener: Int32 = -1
    private var task: Task<Void, Never>?

    init(
        port: UInt16,
        extensionID: String,
        pairingKey: String,
        onSnapshot: @escaping @Sendable (USVSBStatus) -> Void
    ) {
        self.port = port
        allowedOrigin = "chrome-extension://\(extensionID)"
        key = Array(pairingKey.utf8)
        self.onSnapshot = onSnapshot
    }

    func start() throws {
        let descriptor = Darwin.socket(AF_INET, SOCK_STREAM, 0)
        guard descriptor >= 0 else { throw LocalStatusReceiverError.bindFailed }
        var reuse: Int32 = 1
        _ = withUnsafePointer(to: &reuse) {
            setsockopt(descriptor, SOL_SOCKET, SO_REUSEADDR, $0, socklen_t(MemoryLayout<Int32>.size))
        }
        var address = sockaddr_in()
        address.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
        address.sin_family = sa_family_t(AF_INET)
        address.sin_port = port.bigEndian
        address.sin_addr = in_addr(s_addr: inet_addr("127.0.0.1"))
        let bound = withUnsafePointer(to: &address) { pointer in
            pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                Darwin.bind(descriptor, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
            }
        }
        guard bound == 0, Darwin.listen(descriptor, 4) == 0 else {
            Darwin.close(descriptor)
            throw LocalStatusReceiverError.bindFailed
        }
        lock.lock()
        listener = descriptor
        task = Task.detached { [weak self] in self?.run() }
        lock.unlock()
    }

    func stop() {
        lock.lock()
        let descriptor = listener
        listener = -1
        let currentTask = task
        task = nil
        lock.unlock()
        currentTask?.cancel()
        if descriptor >= 0 { Darwin.close(descriptor) }
    }

    private func run() {
        while !Task.isCancelled {
            lock.lock()
            let descriptor = listener
            lock.unlock()
            guard descriptor >= 0 else { return }
            var pollEntry = pollfd(fd: descriptor, events: Int16(POLLIN), revents: 0)
            guard Darwin.poll(&pollEntry, 1, 200) > 0 else { continue }
            lock.lock()
            let stillListening = listener == descriptor
            lock.unlock()
            guard stillListening, !Task.isCancelled else { return }
            let client = Darwin.accept(descriptor, nil, nil)
            guard client >= 0 else { continue }
            var timeout = timeval(tv_sec: 1, tv_usec: 0)
            _ = withUnsafePointer(to: &timeout) {
                setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, $0, socklen_t(MemoryLayout<timeval>.size))
            }
            var noSignal: Int32 = 1
            _ = withUnsafePointer(to: &noSignal) {
                setsockopt(client, SOL_SOCKET, SO_NOSIGPIPE, $0, socklen_t(MemoryLayout<Int32>.size))
            }
            handle(client)
            Darwin.close(client)
        }
    }

    private func handle(_ client: Int32) {
        guard let request = readRequest(client) else {
            respond(client, status: 400)
            return
        }
        guard request.path == "/api/bookmyslot/status" else {
            respond(client, status: 404)
            return
        }
        guard request.headers["host"] == "127.0.0.1:\(port)" else {
            respond(client, status: 403)
            return
        }
        let origin = request.headers["origin"]
        guard origin == nil || origin == allowedOrigin else {
            respond(client, status: 403)
            return
        }
        if request.method == "OPTIONS" {
            guard origin == allowedOrigin,
                  request.headers["access-control-request-method"] == "POST",
                  let requested = request.headers["access-control-request-headers"] else {
                respond(client, status: 403)
                return
            }
            let headers = Set(requested.lowercased().split(separator: ",").map {
                $0.trimmingCharacters(in: .whitespaces)
            })
            guard headers.isSubset(of: ["authorization", "content-type"]) else {
                respond(client, status: 403)
                return
            }
            respond(client, status: 204, cors: true)
            return
        }
        guard request.method == "POST" else {
            respond(client, status: 405)
            return
        }
        guard request.headers["content-type"]?.lowercased().hasPrefix("application/json") == true,
              let authorization = request.headers["authorization"],
              authorization.hasPrefix("Bearer "),
              matchesKey(Array(authorization.dropFirst(7).utf8)) else {
            respond(client, status: 401)
            return
        }
        guard let snapshot = try? JSONDecoder().decode(USVSBStatus.self, from: request.body),
              snapshot.isValid(now: Date()) else {
            respond(client, status: 400)
            return
        }
        lock.lock()
        let active = listener >= 0
        lock.unlock()
        guard active else {
            respond(client, status: 503)
            return
        }
        onSnapshot(snapshot)
        respond(client, status: 204, cors: origin == allowedOrigin)
    }

    private func matchesKey(_ candidate: [UInt8]) -> Bool {
        guard candidate.count == key.count else { return false }
        var difference: UInt8 = 0
        for index in key.indices { difference |= candidate[index] ^ key[index] }
        return difference == 0
    }

    private struct Request {
        let method: String
        let path: String
        let headers: [String: String]
        let body: Data
    }

    private func readRequest(_ client: Int32) -> Request? {
        let separator = Data([13, 10, 13, 10])
        var received = Data()
        var headerEnd: Int?
        var bodyLength: Int?
        while received.count <= 6_144 {
            if let headerEnd, let bodyLength,
               received.count >= headerEnd + separator.count + bodyLength { break }
            var chunk = [UInt8](repeating: 0, count: 1_024)
            let count = Darwin.read(client, &chunk, chunk.count)
            guard count > 0 else { return nil }
            received.append(contentsOf: chunk.prefix(count))
            if headerEnd == nil, let range = received.range(of: separator) {
                guard range.lowerBound <= 4_096 else { return nil }
                headerEnd = range.lowerBound
                guard let header = String(data: received.prefix(range.lowerBound), encoding: .utf8),
                      let length = Self.contentLength(from: header), length <= 2_048 else {
                    return nil
                }
                bodyLength = length
            }
        }
        guard let headerEnd, let bodyLength,
              received.count == headerEnd + separator.count + bodyLength,
              let header = String(data: received.prefix(headerEnd), encoding: .utf8) else {
            return nil
        }
        let lines = header.components(separatedBy: "\r\n")
        guard let requestLine = lines.first?.split(separator: " "),
              requestLine.count == 3, requestLine[2] == "HTTP/1.1" else { return nil }
        var headers: [String: String] = [:]
        for line in lines.dropFirst() {
            guard let colon = line.firstIndex(of: ":") else { return nil }
            let name = line[..<colon].lowercased()
            guard headers[name] == nil else { return nil }
            headers[name] = line[line.index(after: colon)...]
                .trimmingCharacters(in: .whitespaces)
        }
        guard headers["transfer-encoding"] == nil,
              Int(headers["content-length"] ?? "0") == bodyLength,
              (String(requestLine[0]) == "OPTIONS" || headers["content-length"] != nil) else {
            return nil
        }
        return Request(
            method: String(requestLine[0]),
            path: String(requestLine[1]),
            headers: headers,
            body: received.suffix(bodyLength)
        )
    }

    private static func contentLength(from header: String) -> Int? {
        for line in header.components(separatedBy: "\r\n").dropFirst() {
            guard let colon = line.firstIndex(of: ":") else { return nil }
            if line[..<colon].lowercased() == "content-length" {
                return Int(line[line.index(after: colon)...].trimmingCharacters(in: .whitespaces))
            }
        }
        return 0
    }

    private func respond(_ client: Int32, status: Int, cors: Bool = false) {
        let reason = status == 204 ? "No Content" : status == 400 ? "Bad Request" :
            status == 401 ? "Unauthorized" : status == 403 ? "Forbidden" :
            status == 404 ? "Not Found" : status == 503 ? "Service Unavailable" :
            "Method Not Allowed"
        let corsHeaders = cors
            ? "Access-Control-Allow-Origin: \(allowedOrigin)\r\n" +
              "Access-Control-Allow-Methods: POST, OPTIONS\r\n" +
              "Access-Control-Allow-Headers: Authorization, Content-Type\r\n" +
              "Vary: Origin\r\n"
            : ""
        let response = "HTTP/1.1 \(status) \(reason)\r\nContent-Length: 0\r\n" +
            "Connection: close\r\n\(corsHeaders)\r\n"
        let bytes = Array(response.utf8)
        var offset = 0
        while offset < bytes.count {
            let sent = bytes.withUnsafeBytes { pointer in
                Darwin.write(client, pointer.baseAddress!.advanced(by: offset), bytes.count - offset)
            }
            guard sent > 0 else { return }
            offset += sent
        }
    }
}
