import Darwin
import Foundation

private final class SnapshotCount: @unchecked Sendable {
    private let lock = NSLock()
    private var value = 0

    func increment() { lock.lock(); value += 1; lock.unlock() }
    func read() -> Int { lock.lock(); defer { lock.unlock() }; return value }
}

@main
struct USVSBSourceTests {
    static func main() throws {
        let port = UInt16(40_000 + getpid() % 20_000)
        let extensionID = String(repeating: "a", count: 32)
        let key = String(repeating: "b", count: 64)
        let count = SnapshotCount()
        let receiver = LocalStatusReceiver(
            port: port,
            extensionID: extensionID,
            pairingKey: key
        ) { _ in count.increment() }
        try receiver.start()
        defer { receiver.stop() }

        let capturedAt = Int64(Date().timeIntervalSince1970 * 1_000)
        let body = """
        {"schemaVersion":1,"capturedAt":\(capturedAt),"autoCheckEnabled":true,
         "checks":{"ofc":{"state":"running","inFlight":true,"rapidMode":true,
                            "nextCheckAt":null,"location":"Mumbai OFC","locationKind":"current"},
                   "consular":{"state":"unknown","inFlight":false,"rapidMode":false,
                               "nextCheckAt":null,"location":null,"locationKind":null}},
         "booking":{"ofc":"confirmed_hold","consular":"searching"},"attention":null}
        """
        let origin = "chrome-extension://\(extensionID)"
        let common = "Host: 127.0.0.1:\(port)\r\nOrigin: \(origin)\r\n"
        let preflight = "OPTIONS /api/bookmyslot/status HTTP/1.1\r\n" + common +
            "Access-Control-Request-Method: POST\r\n" +
            "Access-Control-Request-Headers: authorization, content-type\r\n\r\n"
        let preflightResponse = try send(preflight, port: port)
        try require(preflightResponse.contains("204 No Content"))
        try require(preflightResponse.contains("Access-Control-Allow-Origin: \(origin)"))
        try require(!preflightResponse.contains("Access-Control-Allow-Origin: *"))

        func post(key sentKey: String, origin sentOrigin: String = origin, payload: String = body) throws -> String {
            let request = "POST /api/bookmyslot/status HTTP/1.1\r\n" +
                "Host: 127.0.0.1:\(port)\r\nOrigin: \(sentOrigin)\r\n" +
                "Content-Type: application/json\r\n" +
                "Authorization: Bearer \(sentKey)\r\n" +
                "Content-Length: \(payload.utf8.count)\r\n\r\n" + payload
            return try send(request, port: port)
        }

        try require(try post(key: String(repeating: "c", count: 64)).contains("401 Unauthorized"))
        try require(try post(key: key, origin: "https://example.com").contains("403 Forbidden"))
        try require(try post(key: key, payload: "{}").contains("400 Bad Request"))
        try require(try post(key: key, payload: String(repeating: "x", count: 2_049))
            .contains("400 Bad Request"))
        try require(try post(key: key).contains("204 No Content"))
        try require(count.read() == 1)

        let status = try JSONDecoder().decode(USVSBStatus.self, from: Data(body.utf8))
        try require(status.isValid(now: Date()))
        let payload = USVSBStatusPayload.encode(status, now: Date(), inFlightSince: Date())
        try require(payload[0] == 1 && payload[3] == 3 && payload[13] == 10)
        let staleBody = body.replacingOccurrences(
            of: "\"capturedAt\":\(capturedAt)",
            with: "\"capturedAt\":\(capturedAt - 121_000)"
        )
        let oldStatus = try JSONDecoder().decode(USVSBStatus.self, from: Data(staleBody.utf8))
        let oldPayload = USVSBStatusPayload.encode(oldStatus, now: Date(), inFlightSince: nil)
        let age = UInt16(oldPayload[7]) | (UInt16(oldPayload[8]) << 8)
        try require(age >= 120)
        print("USVSB source tests passed")
    }

    private static func send(_ request: String, port: UInt16) throws -> String {
        let socket = Darwin.socket(AF_INET, SOCK_STREAM, 0)
        try require(socket >= 0)
        defer { Darwin.close(socket) }
        var address = sockaddr_in()
        address.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
        address.sin_family = sa_family_t(AF_INET)
        address.sin_port = port.bigEndian
        address.sin_addr = in_addr(s_addr: inet_addr("127.0.0.1"))
        let connected = withUnsafePointer(to: &address) { pointer in
            pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                Darwin.connect(socket, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
            }
        }
        try require(connected == 0)
        let bytes = Array(request.utf8)
        let written = bytes.withUnsafeBytes { Darwin.write(socket, $0.baseAddress, $0.count) }
        try require(written == bytes.count)
        var response = [UInt8](repeating: 0, count: 2_048)
        let received = Darwin.read(socket, &response, response.count)
        try require(received > 0)
        return String(decoding: response.prefix(received), as: UTF8.self)
    }

    private static func require(_ condition: @autoclosure () throws -> Bool) throws {
        if try !condition() {
            throw NSError(domain: "USVSBSourceTests", code: 1)
        }
    }
}
