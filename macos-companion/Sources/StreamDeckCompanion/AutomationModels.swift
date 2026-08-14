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

struct NotificationAcknowledgement: Codable, Equatable, Sendable {
    let taskId: UUID
    var acknowledgedAt: Date
}

struct AutomationStateDocument: Codable, Equatable, Sendable {
    static let currentVersion = 1

    var version: Int
    var tasks: [PersistedAgentTask]
    var notificationAcknowledgements: [NotificationAcknowledgement]

    static let empty = AutomationStateDocument(
        version: currentVersion,
        tasks: [],
        notificationAcknowledgements: []
    )
}
