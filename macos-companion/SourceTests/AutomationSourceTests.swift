import Foundation

enum AgentTaskState: String, Codable, Sendable {
    case queued, running, waitingForApproval, waitingForAnswer
    case completed, failed, cancelled
}

@main
struct AutomationSourceTests {
    static func main() async throws {
        let root = URL(fileURLWithPath: NSTemporaryDirectory())
            .appendingPathComponent("agent-harness-store-\(UUID())")
        defer { try? FileManager.default.removeItem(at: root) }
        let store = AutomationStore(directoryURL: root)
        var document = AutomationStateDocument.empty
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

        let stale = AutomationStateDocument.empty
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
