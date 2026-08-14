import Foundation

enum JSONValue: Codable, Sendable, Equatable {
    case null
    case bool(Bool)
    case integer(Int64)
    case number(Double)
    case string(String)
    case array([JSONValue])
    case object([String: JSONValue])

    init(from decoder: Decoder) throws {
        let container = try decoder.singleValueContainer()
        if container.decodeNil() {
            self = .null
        } else if let value = try? container.decode(Bool.self) {
            self = .bool(value)
        } else if let value = try? container.decode(Int64.self) {
            self = .integer(value)
        } else if let value = try? container.decode(Double.self) {
            self = .number(value)
        } else if let value = try? container.decode(String.self) {
            self = .string(value)
        } else if let value = try? container.decode([JSONValue].self) {
            self = .array(value)
        } else if let value = try? container.decode([String: JSONValue].self) {
            self = .object(value)
        } else {
            throw DecodingError.dataCorruptedError(
                in: container,
                debugDescription: "Unsupported JSON value"
            )
        }
    }

    func encode(to encoder: Encoder) throws {
        var container = encoder.singleValueContainer()
        switch self {
        case .null:
            try container.encodeNil()
        case .bool(let value):
            try container.encode(value)
        case .integer(let value):
            try container.encode(value)
        case .number(let value):
            try container.encode(value)
        case .string(let value):
            try container.encode(value)
        case .array(let value):
            try container.encode(value)
        case .object(let value):
            try container.encode(value)
        }
    }

    var objectValue: [String: JSONValue]? {
        guard case .object(let value) = self else { return nil }
        return value
    }

    var arrayValue: [JSONValue]? {
        guard case .array(let value) = self else { return nil }
        return value
    }

    var stringValue: String? {
        guard case .string(let value) = self else { return nil }
        return value
    }

    var integerValue: Int64? {
        switch self {
        case .integer(let value): return value
        case .number(let value): return Int64(value)
        default: return nil
        }
    }

    var boolValue: Bool? {
        guard case .bool(let value) = self else { return nil }
        return value
    }
}

extension Dictionary where Key == String, Value == JSONValue {
    func object(_ key: String) -> [String: JSONValue]? {
        self[key]?.objectValue
    }

    func array(_ key: String) -> [JSONValue]? {
        self[key]?.arrayValue
    }

    func string(_ key: String) -> String? {
        self[key]?.stringValue
    }

    func integer(_ key: String) -> Int64? {
        self[key]?.integerValue
    }

    func bool(_ key: String) -> Bool? {
        self[key]?.boolValue
    }
}

enum CodexConnectionState: Equatable, Sendable {
    case stopped
    case starting
    case ready(String)
    case failed(String)
}

struct CodexItemUpdate: Sendable {
    let threadId: String
    let turnId: String
    let itemId: String
    let type: String
    let activity: String
    let text: String?
}

struct CodexRateLimitWindow: Equatable, Sendable {
    let usedPercent: Int
    let resetsAt: Int64?
    let windowDurationMinutes: Int64?
}

struct CodexSpendControlLimit: Equatable, Sendable {
    let remainingPercent: Int
    let resetsAt: Int64
}

struct CodexRateLimitSnapshot: Equatable, Sendable {
    let primary: CodexRateLimitWindow?
    let secondary: CodexRateLimitWindow?
    let individual: CodexSpendControlLimit?
    let planType: String?
    let limitName: String?
    let reached: Bool?

    func merged(with update: CodexRateLimitSnapshot) -> CodexRateLimitSnapshot {
        CodexRateLimitSnapshot(
            primary: update.primary ?? primary,
            secondary: update.secondary ?? secondary,
            individual: update.individual ?? individual,
            planType: update.planType ?? planType,
            limitName: update.limitName ?? limitName,
            reached: update.reached ?? reached
        )
    }
}

enum CodexApprovalKind: String, Sendable {
    case command
    case fileChange
}

struct CodexApprovalRequest: Identifiable, Sendable {
    let id: String
    let requestId: JSONValue
    let kind: CodexApprovalKind
    let threadId: String
    let turnId: String
    let itemId: String
    let summary: String
    let detail: String
    let workingDirectory: String?
    let requestsNetworkAccess: Bool
    let requestsAdditionalPermissions: Bool
    let allowsAccept: Bool
}

struct CodexQuestionOption: Identifiable, Sendable {
    let id: String
    let label: String
    let description: String?
}

struct CodexQuestion: Identifiable, Sendable {
    let id: String
    let header: String
    let prompt: String
    let options: [CodexQuestionOption]
    let isSecret: Bool
    let isOther: Bool
}

struct CodexQuestionRequest: Identifiable, Sendable {
    let id: String
    let requestId: JSONValue
    let threadId: String
    let turnId: String
    let itemId: String
    let questions: [CodexQuestion]
}

enum CodexAppServerEvent: Sendable {
    case connectionChanged(CodexConnectionState)
    case rateLimitsUpdated(
        CodexRateLimitSnapshot,
        authoritative: Bool
    )
    case turnStarted(threadId: String, turnId: String)
    case turnCompleted(
        threadId: String,
        turnId: String,
        status: String,
        error: String?
    )
    case itemStarted(CodexItemUpdate)
    case itemCompleted(CodexItemUpdate)
    case agentMessageDelta(
        threadId: String,
        turnId: String,
        itemId: String,
        delta: String
    )
    case approvalRequested(CodexApprovalRequest)
    case questionRequested(CodexQuestionRequest)
}

enum CodexApprovalDecision: String, Sendable {
    case accept
    case decline
    case cancel
}

enum CodexAppServerError: LocalizedError, Sendable {
    case executableNotFound
    case notRunning
    case notReady
    case invalidResponse(String)
    case requestFailed(String)
    case transport(String)

    var errorDescription: String? {
        switch self {
        case .executableNotFound:
            return "Could not find the Codex executable. Install or open Codex first."
        case .notRunning:
            return "Codex app-server is not running."
        case .notReady:
            return "Codex app-server is still starting."
        case .invalidResponse(let detail):
            return "Codex returned an invalid response: \(detail)"
        case .requestFailed(let detail):
            return detail
        case .transport(let detail):
            return "Codex connection failed: \(detail)"
        }
    }
}
