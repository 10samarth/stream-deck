import Foundation
import Testing
@testable import StreamDeckCompanion

@Test func automationStoreRoundTripsVersionedState() async throws {
    let directory = FileManager.default.temporaryDirectory
        .appendingPathComponent("automation-store-\(UUID())", isDirectory: true)
    defer { try? FileManager.default.removeItem(at: directory) }
    let store = AutomationStore(directoryURL: directory)
    let task = PersistedAgentTask(
        id: UUID(),
        title: "Test task",
        prompt: "Do the work",
        workspace: "/tmp/project",
        createdAt: Date(timeIntervalSince1970: 1_700_000_000),
        updatedAt: Date(timeIntervalSince1970: 1_700_000_001),
        threadId: "thread-1",
        turnId: "turn-1",
        state: .completed,
        activity: "Completed",
        responseText: "Done",
        recap: "Done"
    )
    var document = AutomationStateDocument.empty
    document.tasks = [task]

    try await store.save(document)
    let loaded = try await store.load()

    #expect(loaded == document)
    let attributes = try FileManager.default.attributesOfItem(
        atPath: directory.appendingPathComponent("automation-state.json").path
    )
    #expect((attributes[.posixPermissions] as? NSNumber)?.intValue == 0o600)
}

@Test func automationStoreRejectsUnknownVersion() async throws {
    let directory = FileManager.default.temporaryDirectory
        .appendingPathComponent("automation-store-\(UUID())", isDirectory: true)
    defer { try? FileManager.default.removeItem(at: directory) }
    let store = AutomationStore(directoryURL: directory)
    var document = AutomationStateDocument.empty
    document.version = AutomationStateDocument.currentVersion + 1

    do {
        try await store.save(document)
        Issue.record("Expected an unsupported-version error.")
    } catch {
        guard case AutomationStore.StoreError.unsupportedVersion(let version) = error else {
            Issue.record("Unexpected error: \(error)")
            return
        }
        #expect(version == AutomationStateDocument.currentVersion + 1)
    }
}

@Test func automationStoreIgnoresStaleSaveRevisions() async throws {
    let directory = FileManager.default.temporaryDirectory
        .appendingPathComponent("automation-store-\(UUID())", isDirectory: true)
    defer { try? FileManager.default.removeItem(at: directory) }
    let store = AutomationStore(directoryURL: directory)
    var newest = AutomationStateDocument.empty
    newest.notificationAcknowledgements = [NotificationAcknowledgement(
        taskId: UUID(),
        acknowledgedAt: Date(timeIntervalSince1970: 1_700_000_000)
    )]

    try await store.save(newest, revision: 2)
    try await store.save(.empty, revision: 1)

    let loaded = try await store.load()
    #expect(loaded == newest)
}
