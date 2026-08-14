import Foundation

enum DeckMessageType: UInt8, Sendable {
    case hello = 0x01
    case ping = 0x02
    case error = 0x03

    case audioBegin = 0x10
    case audioChunk = 0x11
    case audioEnd = 0x12
    case voiceAction = 0x13

    case taskCancel = 0x20
    case questionAnswer = 0x21
    case approvalDecision = 0x22
    case notificationAcknowledgement = 0x23
    case loopAction = 0x24

    case taskSnapshot = 0x30
    case question = 0x31
    case approval = 0x32
    case notification = 0x33
    case voiceResult = 0x34
    case loopSnapshot = 0x35
    case goalSnapshot = 0x36
    case usageSnapshot = 0x37

    case telemetry = 0x40
    case buttonConfiguration = 0x41
}

struct DeckFrame: Equatable, Sendable {
    let type: DeckMessageType
    let sequence: UInt16
    let payload: Data
}

enum DeckProtocolV2 {
    static let magic0: UInt8 = 0xA5
    static let magic1: UInt8 = 0x5A
    static let version: UInt8 = 2
    static let headerSize = 8
    static let checksumSize = 2
    static let maximumPayloadSize = 1_024

    static func encode(_ frame: DeckFrame) throws -> Data {
        guard frame.payload.count <= maximumPayloadSize else {
            throw DeckProtocolError.payloadTooLarge(frame.payload.count)
        }

        let length = UInt16(frame.payload.count)
        var data = Data(capacity: headerSize + frame.payload.count + checksumSize)
        data.append(magic0)
        data.append(magic1)
        data.append(version)
        data.append(frame.type.rawValue)
        data.append(UInt8(truncatingIfNeeded: frame.sequence))
        data.append(UInt8(truncatingIfNeeded: frame.sequence >> 8))
        data.append(UInt8(truncatingIfNeeded: length))
        data.append(UInt8(truncatingIfNeeded: length >> 8))
        data.append(frame.payload)

        let checksum = crc16(data.dropFirst(2))
        data.append(UInt8(truncatingIfNeeded: checksum))
        data.append(UInt8(truncatingIfNeeded: checksum >> 8))
        return data
    }

    static func crc16<S: Sequence>(_ bytes: S) -> UInt16 where S.Element == UInt8 {
        var crc: UInt16 = 0xFFFF
        for byte in bytes {
            crc ^= UInt16(byte) << 8
            for _ in 0..<8 {
                if crc & 0x8000 != 0 {
                    crc = (crc << 1) ^ 0x1021
                } else {
                    crc <<= 1
                }
            }
        }
        return crc
    }
}

enum DeckProtocolError: LocalizedError, Equatable {
    case payloadTooLarge(Int)

    var errorDescription: String? {
        switch self {
        case .payloadTooLarge(let size):
            return "Deck protocol payload is \(size) bytes; the maximum is " +
                "\(DeckProtocolV2.maximumPayloadSize)."
        }
    }
}

struct DeckFrameDecoder: Sendable {
    private var buffer: [UInt8] = []

    mutating func append(_ data: Data) -> [DeckFrame] {
        buffer.append(contentsOf: data)
        var frames: [DeckFrame] = []

        while true {
            guard alignToMagic(), buffer.count >= DeckProtocolV2.headerSize else {
                return frames
            }

            guard buffer[2] == DeckProtocolV2.version else {
                buffer.removeFirst()
                continue
            }

            let payloadLength = Int(buffer[6]) | (Int(buffer[7]) << 8)
            guard payloadLength <= DeckProtocolV2.maximumPayloadSize else {
                buffer.removeFirst()
                continue
            }

            let checksumIndex = DeckProtocolV2.headerSize + payloadLength
            let frameSize = checksumIndex + DeckProtocolV2.checksumSize
            guard buffer.count >= frameSize else {
                return frames
            }

            let expectedChecksum = UInt16(buffer[checksumIndex]) |
                (UInt16(buffer[checksumIndex + 1]) << 8)
            let checksumBytes = buffer[2..<checksumIndex]
            guard DeckProtocolV2.crc16(checksumBytes) == expectedChecksum,
                  let type = DeckMessageType(rawValue: buffer[3]) else {
                buffer.removeFirst()
                continue
            }

            let sequence = UInt16(buffer[4]) | (UInt16(buffer[5]) << 8)
            let payload = Data(buffer[DeckProtocolV2.headerSize..<checksumIndex])
            frames.append(
                DeckFrame(type: type, sequence: sequence, payload: payload)
            )
            buffer.removeFirst(frameSize)
        }
    }

    private mutating func alignToMagic() -> Bool {
        while buffer.count >= 2 {
            if buffer[0] == DeckProtocolV2.magic0,
               buffer[1] == DeckProtocolV2.magic1 {
                return true
            }
            buffer.removeFirst()
        }
        return false
    }
}

enum DeckTaskState: UInt8, Sendable {
    case queued = 0
    case running = 1
    case waitingForApproval = 2
    case waitingForAnswer = 3
    case completed = 4
    case failed = 5
    case cancelled = 6
}

enum DeckAgentPayload {
    static let schemaVersion: UInt8 = 1

    static func taskSnapshot(
        id: UInt32,
        state: DeckTaskState,
        elapsedSeconds: UInt32,
        title: String,
        activity: String,
        recap: String?
    ) -> Data {
        let titleBytes = boundedUTF8(title, maximumBytes: 31)
        let activityBytes = boundedUTF8(activity, maximumBytes: 63)
        let recapBytes = boundedUTF8(recap ?? "", maximumBytes: 95)

        var data = Data(capacity: 13 + titleBytes.count + activityBytes.count + recapBytes.count)
        data.append(schemaVersion)
        append(id, to: &data)
        data.append(state.rawValue)
        append(elapsedSeconds, to: &data)
        data.append(UInt8(titleBytes.count))
        data.append(UInt8(activityBytes.count))
        data.append(UInt8(recapBytes.count))
        data.append(contentsOf: titleBytes)
        data.append(contentsOf: activityBytes)
        data.append(contentsOf: recapBytes)
        return data
    }

    static func notification(
        id: UInt32,
        outcome: DeckTaskState,
        title: String,
        recap: String?
    ) -> Data {
        let titleBytes = boundedUTF8(title, maximumBytes: 31)
        let recapBytes = boundedUTF8(recap ?? "", maximumBytes: 95)
        var data = Data(capacity: 8 + titleBytes.count + recapBytes.count)
        data.append(schemaVersion)
        append(id, to: &data)
        data.append(outcome.rawValue)
        data.append(UInt8(titleBytes.count))
        data.append(UInt8(recapBytes.count))
        data.append(contentsOf: titleBytes)
        data.append(contentsOf: recapBytes)
        return data
    }

    static func taskId(from payload: Data) -> UInt32? {
        guard payload.count == 4 else { return nil }
        return UInt32(payload[0]) |
            (UInt32(payload[1]) << 8) |
            (UInt32(payload[2]) << 16) |
            (UInt32(payload[3]) << 24)
    }

    static func acknowledgedTaskId(from payload: Data) -> UInt32? {
        guard payload.count == 5, payload[0] == schemaVersion else { return nil }
        return readUInt32(payload, at: 1)
    }

    static func approval(
        taskId: UInt32,
        requestId: UInt32,
        kind: CodexApprovalKind,
        summary: String,
        detail: String
    ) -> Data {
        let summaryBytes = boundedUTF8(summary, maximumBytes: 63)
        let detailBytes = boundedUTF8(detail, maximumBytes: 95)
        var data = Data(capacity: 12 + summaryBytes.count + detailBytes.count)
        data.append(schemaVersion)
        append(taskId, to: &data)
        append(requestId, to: &data)
        data.append(kind == .command ? 0 : 1)
        data.append(UInt8(summaryBytes.count))
        data.append(UInt8(detailBytes.count))
        data.append(contentsOf: summaryBytes)
        data.append(contentsOf: detailBytes)
        return data
    }

    static func approvalDecision(
        from payload: Data
    ) -> (taskId: UInt32, requestId: UInt32, decision: CodexApprovalDecision)? {
        guard payload.count == 10, payload[0] == schemaVersion,
              let decision = CodexApprovalDecision(deckRawValue: payload[9]) else {
            return nil
        }
        return (readUInt32(payload, at: 1), readUInt32(payload, at: 5), decision)
    }

    static func question(
        taskId: UInt32,
        requestId: UInt32,
        questionId: UInt32,
        prompt: String,
        options: [CodexQuestionOption]
    ) -> Data? {
        let optionText = options.map { option in
            guard let description = option.description,
                  !description.isEmpty else { return option.label }
            return option.label + ": " + description
        }
        guard (1...3).contains(options.count),
              prompt.utf8.count <= 47,
              optionText.allSatisfy({ $0.utf8.count <= 63 }) else { return nil }
        let promptBytes = boundedUTF8(prompt, maximumBytes: 47)
        let optionBytes = optionText.map { boundedUTF8($0, maximumBytes: 63) }
        var data = Data(capacity: 16 + promptBytes.count + optionBytes.reduce(0) { $0 + $1.count })
        data.append(schemaVersion)
        append(taskId, to: &data)
        append(requestId, to: &data)
        append(questionId, to: &data)
        data.append(UInt8(options.count))
        data.append(UInt8(promptBytes.count))
        data.append(contentsOf: promptBytes)
        for option in optionBytes {
            data.append(UInt8(option.count))
            data.append(contentsOf: option)
        }
        return data
    }

    static func questionAnswer(
        from payload: Data
    ) -> (taskId: UInt32, requestId: UInt32, questionId: UInt32, optionIndex: Int)? {
        guard payload.count == 14, payload[0] == schemaVersion,
              payload[13] < 3 else { return nil }
        return (
            readUInt32(payload, at: 1),
            readUInt32(payload, at: 5),
            readUInt32(payload, at: 9),
            Int(payload[13])
        )
    }

    private static func append(_ value: UInt32, to data: inout Data) {
        data.append(UInt8(truncatingIfNeeded: value))
        data.append(UInt8(truncatingIfNeeded: value >> 8))
        data.append(UInt8(truncatingIfNeeded: value >> 16))
        data.append(UInt8(truncatingIfNeeded: value >> 24))
    }

    private static func readUInt32(_ data: Data, at offset: Int) -> UInt32 {
        UInt32(data[offset]) |
            (UInt32(data[offset + 1]) << 8) |
            (UInt32(data[offset + 2]) << 16) |
            (UInt32(data[offset + 3]) << 24)
    }

    private static func boundedUTF8(
        _ text: String,
        maximumBytes: Int
    ) -> [UInt8] {
        var result: [UInt8] = []
        result.reserveCapacity(min(maximumBytes, text.utf8.count))
        for scalar in text.unicodeScalars {
            let bytes = Array(String(scalar).utf8)
            guard result.count + bytes.count <= maximumBytes else { break }
            result.append(contentsOf: bytes)
        }
        return result
    }
}

private extension CodexApprovalDecision {
    init?(deckRawValue: UInt8) {
        switch deckRawValue {
        case 0: self = .accept
        case 1: self = .decline
        case 2: self = .cancel
        default: return nil
        }
    }
}

enum DeckAutomationPayload {
    static let schemaVersion: UInt8 = 1

    static func loopSnapshot(_ loops: [AgentLoopDefinition]) -> Data {
        let selected = Array(loops.prefix(4))
        var data = Data([schemaVersion, UInt8(selected.count)])
        for loop in selected {
            append(deckID(loop.id), to: &data)
            data.append(loop.enabled ? 1 : 0)
            let name = boundedUTF8(loop.name, maximumBytes: 31)
            let nextRun = boundedUTF8(nextRunLabel(loop.nextRun), maximumBytes: 31)
            data.append(UInt8(name.count))
            data.append(UInt8(nextRun.count))
            data.append(contentsOf: name)
            data.append(contentsOf: nextRun)
        }
        return data
    }

    static func goalSnapshot(_ goals: [AgentGoalDefinition]) -> Data {
        let selected = Array(goals.prefix(4))
        var data = Data([schemaVersion, UInt8(selected.count)])
        for goal in selected {
            append(deckID(goal.id), to: &data)
            data.append(goalStateRaw(goal.state))
            append(UInt16(clamping: goal.iterationCount), to: &data)
            append(UInt16(clamping: goal.maximumIterations), to: &data)
            let name = boundedUTF8(goal.name, maximumBytes: 31)
            let detail = boundedUTF8(
                goalDetail(goal),
                maximumBytes: 63
            )
            data.append(UInt8(name.count))
            data.append(UInt8(detail.count))
            data.append(contentsOf: name)
            data.append(contentsOf: detail)
        }
        return data
    }

    static func loopAction(id: UInt32, action: UInt8) -> Data {
        var data = Data([schemaVersion])
        append(id, to: &data)
        data.append(action)
        return data
    }

    static func loopAction(from payload: Data) -> (id: UInt32, action: UInt8)? {
        guard payload.count == 6, payload[0] == schemaVersion else { return nil }
        return (readUInt32(payload, at: 1), payload[5])
    }

    private static func goalStateRaw(_ state: GoalRunState) -> UInt8 {
        switch state {
        case .ready: return 0
        case .running: return 1
        case .waitingForApproval: return 2
        case .waitingForAnswer: return 3
        case .waitingForConfirmation: return 4
        case .completed: return 5
        case .cancelled: return 6
        case .stoppedByLimit: return 7
        case .failed: return 8
        }
    }

    private static func goalDetail(_ goal: AgentGoalDefinition) -> String {
        switch goal.state {
        case .completed:
            return "Goal met"
        case .cancelled:
            return "Cancelled"
        case .failed:
            return goal.lastFailure ?? "Failed"
        case .stoppedByLimit:
            return "Stopped by limit"
        case .waitingForApproval:
            return "Approval required"
        case .waitingForAnswer:
            return "Answer required"
        case .waitingForConfirmation:
            return "Confirm completion"
        case .ready:
            return "Ready"
        case .running:
            return "Working"
        }
    }

    private static func nextRunLabel(_ date: Date?) -> String {
        guard let date else { return "Not scheduled" }
        let calendar = Calendar.current
        if calendar.isDateInTomorrow(date) {
            return "Tomorrow · " + date.formatted(date: .omitted, time: .shortened)
        }
        return date.formatted(date: .abbreviated, time: .shortened)
    }

    private static func deckID(_ id: UUID) -> UInt32 {
        var hash: UInt32 = 2_166_136_261
        for byte in id.uuidString.utf8 {
            hash ^= UInt32(byte)
            hash &*= 16_777_619
        }
        return hash
    }

    private static func append(_ value: UInt16, to data: inout Data) {
        data.append(UInt8(truncatingIfNeeded: value))
        data.append(UInt8(truncatingIfNeeded: value >> 8))
    }

    private static func append(_ value: UInt32, to data: inout Data) {
        data.append(UInt8(truncatingIfNeeded: value))
        data.append(UInt8(truncatingIfNeeded: value >> 8))
        data.append(UInt8(truncatingIfNeeded: value >> 16))
        data.append(UInt8(truncatingIfNeeded: value >> 24))
    }

    private static func readUInt32(_ data: Data, at offset: Int) -> UInt32 {
        UInt32(data[offset]) |
            (UInt32(data[offset + 1]) << 8) |
            (UInt32(data[offset + 2]) << 16) |
            (UInt32(data[offset + 3]) << 24)
    }

    private static func boundedUTF8(_ text: String, maximumBytes: Int) -> [UInt8] {
        var result: [UInt8] = []
        for scalar in text.unicodeScalars {
            let bytes = Array(String(scalar).utf8)
            guard result.count + bytes.count <= maximumBytes else { break }
            result.append(contentsOf: bytes)
        }
        return result
    }
}

enum DeckUsagePayload {
    static let schemaVersion: UInt8 = 1

    static func snapshot(_ limits: CodexRateLimitSnapshot?) -> Data {
        let primary = limits?.primary
        let secondary = limits?.secondary
        let individual = limits?.individual
        let hasPrimary = primary != nil || individual != nil
        let hasSecondary = secondary != nil
        let reached = limits?.reached == true
        let plan = boundedUTF8(
            limits?.limitName ?? limits?.planType ?? "",
            maximumBytes: 23
        )
        let primaryWindow = primary ?? CodexRateLimitWindow(
            usedPercent: individual.map { 100 - $0.remainingPercent } ?? 0,
            resetsAt: individual?.resetsAt,
            windowDurationMinutes: nil
        )
        let primaryReset = resetLabel(primaryWindow.resetsAt)
        let secondaryReset = resetLabel(secondary?.resetsAt)
        var flags: UInt8 = 0
        if limits != nil { flags |= 1 }
        if reached { flags |= 2 }
        if hasPrimary { flags |= 4 }
        if hasSecondary { flags |= 8 }
        var data = Data(capacity: 15 + plan.count + primaryReset.count + secondaryReset.count)
        data.append(schemaVersion)
        data.append(flags)
        data.append(remainingPercent(primaryWindow.usedPercent))
        append(durationMinutes(primaryWindow.windowDurationMinutes), to: &data)
        data.append(UInt8(primaryReset.count))
        data.append(remainingPercent(secondary?.usedPercent ?? 0))
        append(durationMinutes(secondary?.windowDurationMinutes), to: &data)
        data.append(UInt8(secondaryReset.count))
        data.append(UInt8(plan.count))
        data.append(contentsOf: plan)
        data.append(contentsOf: primaryReset)
        data.append(contentsOf: secondaryReset)
        return data
    }

    private static func remainingPercent(_ usedPercent: Int) -> UInt8 {
        UInt8(clamping: max(0, min(100, 100 - usedPercent)))
    }

    private static func durationMinutes(_ value: Int64?) -> UInt32 {
        guard let value else { return 0 }
        return UInt32(clamping: value)
    }

    private static func resetLabel(_ timestamp: Int64?) -> [UInt8] {
        guard let timestamp else { return [] }
        let formatter = DateFormatter()
        formatter.locale = Locale(identifier: "en_US_POSIX")
        formatter.timeZone = .current
        formatter.dateFormat = "MMM d"
        return boundedUTF8(
            formatter.string(from: Date(timeIntervalSince1970: TimeInterval(timestamp))),
            maximumBytes: 23
        )
    }

    private static func append(_ value: UInt32, to data: inout Data) {
        data.append(UInt8(truncatingIfNeeded: value))
        data.append(UInt8(truncatingIfNeeded: value >> 8))
        data.append(UInt8(truncatingIfNeeded: value >> 16))
        data.append(UInt8(truncatingIfNeeded: value >> 24))
    }

    private static func boundedUTF8(
        _ text: String,
        maximumBytes: Int
    ) -> [UInt8] {
        var result: [UInt8] = []
        for scalar in text.unicodeScalars {
            let bytes = Array(String(scalar).utf8)
            guard result.count + bytes.count <= maximumBytes else { break }
            result.append(contentsOf: bytes)
        }
        return result
    }
}

enum DeckAudioPayload {
    static let schemaVersion: UInt8 = 1
    static let sampleRate: UInt16 = 16_000
    static let bitsPerSample: UInt8 = 16
    static let channelCount: UInt8 = 1

    static func begin(sessionId: UInt32) -> Data {
        let data = Data([
            schemaVersion,
            UInt8(truncatingIfNeeded: sessionId),
            UInt8(truncatingIfNeeded: sessionId >> 8),
            UInt8(truncatingIfNeeded: sessionId >> 16),
            UInt8(truncatingIfNeeded: sessionId >> 24),
            UInt8(truncatingIfNeeded: sampleRate),
            UInt8(truncatingIfNeeded: sampleRate >> 8),
            bitsPerSample,
            channelCount
        ])
        return data
    }

    static func sessionId(fromBegin payload: Data) -> UInt32? {
        guard payload.count == 9,
              payload[0] == schemaVersion,
              payload[5] == UInt8(truncatingIfNeeded: sampleRate),
              payload[6] == UInt8(truncatingIfNeeded: sampleRate >> 8),
              payload[7] == bitsPerSample,
              payload[8] == channelCount else { return nil }
        return UInt32(payload[1]) |
            (UInt32(payload[2]) << 8) |
            (UInt32(payload[3]) << 16) |
            (UInt32(payload[4]) << 24)
    }

    static func error(
        from payload: Data
    ) -> (sessionId: UInt32, code: DeckAudioErrorCode)? {
        guard payload.count == 6, payload[0] == schemaVersion,
              let code = DeckAudioErrorCode(rawValue: payload[5]) else {
            return nil
        }
        let sessionId = UInt32(payload[1]) |
            (UInt32(payload[2]) << 8) |
            (UInt32(payload[3]) << 16) |
            (UInt32(payload[4]) << 24)
        return (sessionId, code)
    }
}

enum DeckAudioErrorCode: UInt8, Sendable {
    case overrun = 1
}

enum DeckVoiceResultKind: UInt8, Sendable {
    case newTask = 0
    case questionAnswer = 1
    case draft = 2
    case error = 3
}

enum DeckVoiceAction: UInt8, Sendable {
    case send = 0
    case cancel = 1
}

enum DeckVoicePayload {
    static let schemaVersion: UInt8 = 1

    static func result(
        sessionId: UInt32,
        kind: DeckVoiceResultKind,
        transcript: String
    ) -> Data {
        let text = boundedUTF8(transcript, maximumBytes: 95)
        var data = Data(capacity: 7 + text.count)
        data.append(schemaVersion)
        append(sessionId, to: &data)
        data.append(kind.rawValue)
        data.append(UInt8(text.count))
        data.append(contentsOf: text)
        return data
    }

    static func action(
        from payload: Data
    ) -> (sessionId: UInt32, action: DeckVoiceAction)? {
        guard payload.count == 6, payload[0] == schemaVersion,
              let action = DeckVoiceAction(rawValue: payload[5]) else { return nil }
        let id = UInt32(payload[1]) |
            (UInt32(payload[2]) << 8) |
            (UInt32(payload[3]) << 16) |
            (UInt32(payload[4]) << 24)
        return (id, action)
    }

    private static func append(_ value: UInt32, to data: inout Data) {
        data.append(UInt8(truncatingIfNeeded: value))
        data.append(UInt8(truncatingIfNeeded: value >> 8))
        data.append(UInt8(truncatingIfNeeded: value >> 16))
        data.append(UInt8(truncatingIfNeeded: value >> 24))
    }

    private static func boundedUTF8(
        _ text: String,
        maximumBytes: Int
    ) -> [UInt8] {
        var result: [UInt8] = []
        for scalar in text.unicodeScalars {
            let bytes = Array(String(scalar).utf8)
            guard result.count + bytes.count <= maximumBytes else { break }
            result.append(contentsOf: bytes)
        }
        return result
    }
}
