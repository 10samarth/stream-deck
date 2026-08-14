import Foundation

enum DeckConnectionState: Equatable, Sendable {
    case searching
    case connected(String)
    case stopped
}

@main
struct LiveDeckStateSmoke {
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

        let snapshots: [(UInt32, DeckTaskState, String, String, String?)] = [
            (100, .queued, "Queued state", "Waiting for Codex", nil),
            (101, .running, "Running state", "Editing workspace", nil),
            (102, .waitingForApproval, "Approval state", "Needs one-time approval", nil),
            (103, .waitingForAnswer, "Question state", "Waiting for your answer", nil),
            (104, .completed, "Completed state", "Finished", "State smoke completed"),
            (105, .failed, "Failed state", "Stopped with an error", "Synthetic failure"),
            (106, .cancelled, "Cancelled state", "Cancelled by user", "Synthetic cancellation"),
        ]
        for (id, state, title, activity, recap) in snapshots {
            guard link.send(
                type: .taskSnapshot,
                payload: DeckAgentPayload.taskSnapshot(
                    id: id,
                    state: state,
                    elapsedSeconds: 12,
                    title: title,
                    activity: activity,
                    recap: recap
                )
            ) else {
                throw SmokeFailure("Could not send task snapshot (id).")
            }
        }

        guard link.send(
            type: .approval,
            payload: approvalPayload(
                taskId: 102,
                requestId: 2002,
                summary: "Run a safe diagnostic",
                detail: "One-time workspace command"
            )
        ), link.send(
            type: .question,
            payload: questionPayload(
                taskId: 103,
                requestId: 3003,
                questionId: 4004,
                prompt: "Choose a test option",
                options: ["First option", "Second option", "Third option"]
            )
        ), link.send(
            type: .notification,
            payload: DeckAgentPayload.notification(
                id: 104,
                outcome: .completed,
                title: "State smoke complete",
                recap: "The deck received all state surfaces."
            )
        ), link.send(
            type: .voiceResult,
            payload: DeckVoicePayload.result(
                sessionId: 5005,
                kind: .newTask,
                transcript: "Synthetic local English transcript"
            )
        ) else {
            throw SmokeFailure("Could not send one of the state payloads.")
        }

        let pingPayload = Data("live-deck-state-smoke".utf8)
        guard link.send(type: .ping, payload: pingPayload) else {
            throw SmokeFailure("Could not send the state-smoke PING.")
        }
        guard observed.ping.wait(timeout: .now() + 5) == .success,
              observed.lastPingPayload == pingPayload else {
            throw SmokeFailure("Deck did not echo PING after state payloads.")
        }
        print("Live deck state smoke passed")
    }
}

private func appendUInt32(_ value: UInt32, to data: inout Data) {
    data.append(UInt8(truncatingIfNeeded: value))
    data.append(UInt8(truncatingIfNeeded: value >> 8))
    data.append(UInt8(truncatingIfNeeded: value >> 16))
    data.append(UInt8(truncatingIfNeeded: value >> 24))
}

private func boundedBytes(_ text: String, maximum: Int) -> [UInt8] {
    Array(text.utf8.prefix(maximum))
}

private func approvalPayload(
    taskId: UInt32,
    requestId: UInt32,
    summary: String,
    detail: String
) -> Data {
    let summaryBytes = boundedBytes(summary, maximum: 63)
    let detailBytes = boundedBytes(detail, maximum: 95)
    var data = Data([1])
    appendUInt32(taskId, to: &data)
    appendUInt32(requestId, to: &data)
    data.append(0)
    data.append(UInt8(summaryBytes.count))
    data.append(UInt8(detailBytes.count))
    data.append(contentsOf: summaryBytes)
    data.append(contentsOf: detailBytes)
    return data
}

private func questionPayload(
    taskId: UInt32,
    requestId: UInt32,
    questionId: UInt32,
    prompt: String,
    options: [String]
) -> Data {
    let promptBytes = boundedBytes(prompt, maximum: 47)
    let optionBytes = options.map { boundedBytes($0, maximum: 63) }
    var data = Data([1])
    appendUInt32(taskId, to: &data)
    appendUInt32(requestId, to: &data)
    appendUInt32(questionId, to: &data)
    data.append(UInt8(optionBytes.count))
    data.append(UInt8(promptBytes.count))
    data.append(contentsOf: promptBytes)
    for option in optionBytes {
        data.append(UInt8(option.count))
        data.append(contentsOf: option)
    }
    return data
}

private final class Observed: @unchecked Sendable {
    let hello = DispatchSemaphore(value: 0)
    let ping = DispatchSemaphore(value: 0)
    private let lock = NSLock()
    private(set) var lastPingPayload: Data?

    func state(_ state: DeckConnectionState) { _ = state }

    func frame(_ frame: DeckFrame) {
        lock.lock()
        defer { lock.unlock() }
        switch frame.type {
        case .hello:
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
