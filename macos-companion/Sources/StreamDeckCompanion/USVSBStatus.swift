import Foundation

enum USVSBCheckState: String, Decodable, Sendable {
    case running, paused, idle, off, unknown
}

enum USVSBBooking: String, Decodable, Sendable {
    case unknown, searching, pending_verification, confirmed_hold, booked, expired, needs_review
}

enum USVSBAttention: String, Decodable, Sendable {
    case signed_out, rate_limited, portal_blocked, recovery, check_failed
    case schedule_status_unavailable
}

enum USVSBLocationKind: String, Decodable, Sendable {
    case current, next
}

struct USVSBCheck: Decodable, Sendable {
    let state: USVSBCheckState
    let inFlight: Bool
    let rapidMode: Bool
    let nextCheckAt: Int64?
    let location: String?
    let locationKind: USVSBLocationKind?

    func isValid() -> Bool {
        if let nextCheckAt, nextCheckAt <= 0 { return false }
        guard let location else { return locationKind == nil }
        return location.count <= 48 &&
            location.unicodeScalars.allSatisfy { !CharacterSet.controlCharacters.contains($0) } &&
            locationKind != nil
    }
}

struct USVSBStatus: Decodable, Sendable {
    struct Checks: Decodable, Sendable {
        let ofc: USVSBCheck
        let consular: USVSBCheck
    }

    struct Booking: Decodable, Sendable {
        let ofc: USVSBBooking
        let consular: USVSBBooking
    }

    let schemaVersion: Int
    let capturedAt: Int64
    let autoCheckEnabled: Bool
    let checks: Checks
    let booking: Booking
    let attention: USVSBAttention?

    func isValid(now: Date) -> Bool {
        let nowMilliseconds = Int64(now.timeIntervalSince1970 * 1_000)
        let maximumNextCheck = nowMilliseconds + 7 * 24 * 60 * 60 * 1_000
        return schemaVersion == 1 && capturedAt > 0 &&
            capturedAt <= nowMilliseconds + 60_000 &&
            checks.ofc.isValid() && checks.consular.isValid() &&
            (checks.ofc.nextCheckAt ?? 0) <= maximumNextCheck &&
            (checks.consular.nextCheckAt ?? 0) <= maximumNextCheck
    }

    var activeIsConsular: Bool {
        let ofcActive = checks.ofc.inFlight || checks.ofc.state == .running || checks.ofc.rapidMode
        let consularActive = checks.consular.inFlight ||
            checks.consular.state == .running || checks.consular.rapidMode
        if consularActive && !ofcActive { return true }
        if ofcActive { return false }
        return booking.ofc == .booked || booking.ofc == .confirmed_hold ||
            booking.consular == .booked
    }

    var activeCheck: USVSBCheck { activeIsConsular ? checks.consular : checks.ofc }
    var activeBooking: USVSBBooking { activeIsConsular ? booking.consular : booking.ofc }
}

enum USVSBStatusPayload {
    static func encode(_ status: USVSBStatus, now: Date, inFlightSince: Date?) -> Data {
        let check = status.activeCheck
        let milliseconds = Int64(now.timeIntervalSince1970 * 1_000)
        let age = UInt16(clamping: max(0, (milliseconds - status.capturedAt) / 1_000))
        let nextSeconds = Int32(clamping: ((check.nextCheckAt ?? milliseconds) - milliseconds) / 1_000)
        let slow = check.inFlight && inFlightSince.map { now.timeIntervalSince($0) >= 90 } == true
        var flags: UInt8 = 0
        if status.autoCheckEnabled { flags |= 1 }
        if status.activeIsConsular { flags |= 2 }
        if check.nextCheckAt != nil { flags |= 4 }
        if check.inFlight { flags |= 8 }
        if check.rapidMode { flags |= 16 }
        if slow { flags |= 32 }

        let location = Array((check.location ?? "").unicodeScalars.prefix(48)).map { scalar -> UInt8 in
            scalar.isASCII && scalar.value >= 32 && scalar.value <= 126
                ? UInt8(scalar.value) : 63
        }
        var data = Data(capacity: 14 + location.count)
        data.append(1)
        data.append(flags)
        data.append(checkStateCode(check.state))
        data.append(bookingCode(status.activeBooking))
        data.append(bookingCode(status.booking.ofc))
        data.append(attentionCode(status.attention))
        data.append(check.locationKind == .current ? 1 : check.locationKind == .next ? 2 : 0)
        data.append(UInt8(truncatingIfNeeded: age))
        data.append(UInt8(truncatingIfNeeded: age >> 8))
        let nextBits = UInt32(bitPattern: nextSeconds)
        for shift in stride(from: 0, through: 24, by: 8) {
            data.append(UInt8(truncatingIfNeeded: nextBits >> shift))
        }
        data.append(UInt8(location.count))
        data.append(contentsOf: location)
        return data
    }

    private static func checkStateCode(_ state: USVSBCheckState) -> UInt8 {
        switch state {
        case .running: 0
        case .paused: 1
        case .idle: 2
        case .off: 3
        case .unknown: 4
        }
    }

    private static func bookingCode(_ booking: USVSBBooking) -> UInt8 {
        switch booking {
        case .unknown: 0
        case .searching: 1
        case .pending_verification: 2
        case .confirmed_hold: 3
        case .booked: 4
        case .expired: 5
        case .needs_review: 6
        }
    }

    private static func attentionCode(_ attention: USVSBAttention?) -> UInt8 {
        switch attention {
        case nil: 0
        case .signed_out: 1
        case .rate_limited: 2
        case .portal_blocked: 3
        case .recovery: 4
        case .check_failed: 5
        case .schedule_status_unavailable: 6
        }
    }
}
