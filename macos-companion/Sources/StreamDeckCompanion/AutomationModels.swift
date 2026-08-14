import Foundation

struct PersistedAgentTask: Codable, Equatable, Sendable {
    let id: UUID
    let title: String
    let prompt: String
    let workspace: String
    let createdAt: Date
    var updatedAt: Date
    var threadId: String?
    var turnId: String?
    var state: AgentTaskState
    var activity: String
    var responseText: String
    var recap: String?
}

enum LoopSchedule: Codable, Equatable, Sendable {
    case hourly(everyHours: Int, minute: Int)
    case daily(hour: Int, minute: Int)
    case weekdays(days: [Int], hour: Int, minute: Int)
    case once(Date)
}

enum MissedRunPolicy: String, Codable, Hashable, Sendable {
    case runOnce
    case skip
}

struct AgentLoopDefinition: Codable, Equatable, Identifiable, Sendable {
    let id: UUID
    var name: String
    var prompt: String
    var workspace: String
    var schedule: LoopSchedule
    var enabled: Bool
    var allowOverlap: Bool
    var missedRunPolicy: MissedRunPolicy
    var lastRun: Date?
    var nextRun: Date?
    var lastExecutionID: String?
    var consecutiveFailures: Int
}

enum GoalRunState: String, Codable, Hashable, Sendable {
    case ready
    case running
    case waitingForApproval
    case waitingForAnswer
    case waitingForConfirmation
    case completed
    case cancelled
    case stoppedByLimit
    case failed
}

struct AgentGoalDefinition: Codable, Equatable, Identifiable, Sendable {
    let id: UUID
    var name: String
    var objective: String
    var workspace: String
    var threadId: String?
    var verificationCommand: String?
    var maximumIterations: Int
    var deadline: Date
    var iterationCount: Int
    var state: GoalRunState
    var lastFailure: String?
    var repeatedFailureCount: Int?
    var nextIterationAt: Date?
    var updatedAt: Date
}

struct NotificationAcknowledgement: Codable, Equatable, Sendable {
    let taskId: UUID
    var acknowledgedAt: Date
}

struct AutomationStateDocument: Codable, Equatable, Sendable {
    static let currentVersion = 1

    var version: Int
    var tasks: [PersistedAgentTask]
    var loops: [AgentLoopDefinition]
    var goals: [AgentGoalDefinition]
    var notificationAcknowledgements: [NotificationAcknowledgement]

    static let empty = AutomationStateDocument(
        version: currentVersion,
        tasks: [],
        loops: [],
        goals: [],
        notificationAcknowledgements: []
    )
}
