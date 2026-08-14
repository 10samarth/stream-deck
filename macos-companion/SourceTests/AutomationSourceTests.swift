import Foundation

enum AgentTaskState: String, Codable, Sendable {
    case queued, running, waitingForApproval, waitingForAnswer
    case completed, failed, cancelled
}

@main
struct AutomationSourceTests {
    static func main() async throws {
        var calendar = Calendar(identifier: .gregorian)
        calendar.timeZone = TimeZone(secondsFromGMT: 0)!
        let start = calendar.date(from: DateComponents(
            year: 2026, month: 8, day: 13, hour: 9, minute: 30
        ))!
        let expected = calendar.date(from: DateComponents(
            year: 2026, month: 8, day: 13, hour: 10, minute: 15
        ))!
        try require(LoopScheduleCalculator.nextDate(
            after: start,
            schedule: .daily(hour: 10, minute: 15),
            calendar: calendar
        ) == expected)

        let root = URL(fileURLWithPath: NSTemporaryDirectory())
            .appendingPathComponent("agent-harness-store-\(UUID())")
        defer { try? FileManager.default.removeItem(at: root) }
        let store = AutomationStore(directoryURL: root)
        var document = AutomationStateDocument.empty
        document.goals = [AgentGoalDefinition(
            id: UUID(),
            name: "Bounded",
            objective: "Finish safely",
            workspace: "/tmp",
            threadId: "thread-1",
            verificationCommand: "true",
            maximumIterations: 3,
            deadline: Date(timeIntervalSince1970: 1_800_000_000),
            iterationCount: 1,
            state: .running,
            lastFailure: "Previous verifier output",
            repeatedFailureCount: 1,
            nextIterationAt: Date(timeIntervalSince1970: 1_700_000_005),
            updatedAt: Date(timeIntervalSince1970: 1_700_000_000)
        )]
        document.notificationAcknowledgements = [
            NotificationAcknowledgement(
                taskId: UUID(),
                acknowledgedAt: Date(timeIntervalSince1970: 1_700_000_001)
            )
        ]
        try await store.save(document)
        let loaded = try await store.load()
        try require(loaded == document)
        let attributes = try FileManager.default.attributesOfItem(
            atPath: root.appendingPathComponent("automation-state.json").path
        )
        try require(
            (attributes[.posixPermissions] as? NSNumber)?.intValue == 0o600
        )

        var stale = AutomationStateDocument.empty
        stale.goals = []
        try await store.save(document, revision: 20)
        try await store.save(stale, revision: 19)
        let afterStaleSave = try await store.load()
        try require(afterStaleSave == document)
        print("Automation source tests passed")
    }

    private static func require(
        _ condition: @autoclosure () -> Bool
    ) throws {
        if !condition() { throw TestFailure.failed }
    }

    enum TestFailure: Error { case failed }
}
