import Foundation

/// A compact, read-only view of tasks currently recorded by the Codex desktop
/// app. The desktop app and the companion use separate app-server connections,
/// so this monitor reads the local Codex state database and rollout events
/// instead of trying to control the desktop app's process.
struct CodexDesktopTask: Identifiable, Sendable {
    let threadId: String
    let title: String
    let state: DeckTaskState
    let elapsedSeconds: UInt32
    let activity: String
    let recap: String?

    var id: String { threadId }
}

@MainActor
final class CodexDesktopStatusMonitor {
    typealias UpdateHandler = ([CodexDesktopTask]) -> Void

    private let updateHandler: UpdateHandler
    private var timer: Timer?
    private var refreshInFlight = false

    init(updateHandler: @escaping UpdateHandler) {
        self.updateHandler = updateHandler
    }

    func start() {
        guard timer == nil else { return }
        refresh()
        timer = Timer.scheduledTimer(withTimeInterval: 1.5, repeats: true) {
            [weak self] _ in
            Task { @MainActor [weak self] in
                self?.refresh()
            }
        }
    }

    func stop() {
        timer?.invalidate()
        timer = nil
    }

    private func refresh() {
        guard !refreshInFlight else { return }
        refreshInFlight = true
        Task { [weak self] in
            let snapshot = await Task.detached(priority: .utility) {
                CodexDesktopSnapshotReader.read()
            }.value
            guard let self else { return }
            self.refreshInFlight = false
            self.updateHandler(snapshot)
        }
    }
}

private enum CodexDesktopSnapshotReader {
    private struct ThreadRecord: Decodable {
        let id: String
        let title: String
        let source: String
        let rolloutPath: String
        let createdAtMs: Int64
        let updatedAtMs: Int64

        enum CodingKeys: String, CodingKey {
            case id
            case title
            case source
            case rolloutPath = "rollout_path"
            case createdAtMs = "created_at_ms"
            case updatedAtMs = "updated_at_ms"
        }
    }

    private struct RolloutEvent: Decodable {
        let timestamp: String?
        let type: String
        let payload: JSONValue?
    }

    private struct TurnObservation {
        let turnId: String
        var startedAt: Date?
        var completedAt: Date?
        var completedStatus: String?
        var activity: String?
        var recap: String?
        var lastEventAt: Date?
    }

    private struct ThreadObservation {
        let record: ThreadRecord
        let turn: TurnObservation
    }

    private static let completedRetention: TimeInterval = 10 * 60
    private static let maxRolloutBytes = 768 * 1024

    static func read(now: Date = Date()) -> [CodexDesktopTask] {
        let records = readThreadRecords()
        let observations = records.compactMap { observe($0) }
        let tasks = observations.compactMap { makeTask($0, now: now) }
        return tasks
            .sorted { lhs, rhs in
                if lhs.state == .running && rhs.state != .running { return true }
                if rhs.state == .running && lhs.state != .running { return false }
                return lhs.elapsedSeconds > rhs.elapsedSeconds
            }
    }

    private static func readThreadRecords() -> [ThreadRecord] {
        var recordsByID: [String: ThreadRecord] = [:]
        for stateDatabase in stateDatabasePaths() {
            for record in readThreadRecords(from: stateDatabase) {
                if recordsByID[record.id]?.updatedAtMs ?? 0 < record.updatedAtMs {
                    recordsByID[record.id] = record
                }
            }
        }
        return recordsByID.values
            .sorted { $0.updatedAtMs > $1.updatedAtMs }
            .prefix(32)
            .map { $0 }
    }

    private static func readThreadRecords(from stateDatabase: String) -> [ThreadRecord] {

        let query = """
        SELECT id, substr(title, 1, 160) AS title, source, rollout_path,
               created_at_ms, updated_at_ms
        FROM threads
        WHERE archived = 0
          AND updated_at_ms > (strftime('%s','now') - 86400) * 1000
        ORDER BY updated_at_ms DESC
        LIMIT 32;
        """
        let process = Process()
        let output = Pipe()
        process.executableURL = URL(fileURLWithPath: "/usr/bin/sqlite3")
        process.arguments = ["-readonly", "-json", stateDatabase, query]
        process.standardOutput = output
        process.standardError = Pipe()
        do {
            try process.run()
            process.waitUntilExit()
        } catch {
            return []
        }
        guard process.terminationStatus == 0 else { return [] }

        let data = output.fileHandleForReading.readDataToEndOfFile()
        return (try? JSONDecoder().decode([ThreadRecord].self, from: data)) ?? []
    }

    private static func stateDatabasePaths() -> [String] {
        let environment = ProcessInfo.processInfo.environment
        if let configured = environment["CODEX_STATE_DB"], !configured.isEmpty {
            return [configured]
        }
        let codexHome = environment["CODEX_HOME"]
            ?? FileManager.default.homeDirectoryForCurrentUser
                .appendingPathComponent(".codex", isDirectory: true)
                .path
        let root = URL(fileURLWithPath: codexHome)
        return [
            root.appendingPathComponent("state_5.sqlite").path,
            root.appendingPathComponent("sqlite/state_5.sqlite").path
        ].filter { FileManager.default.fileExists(atPath: $0) }
    }

    private static func observe(_ record: ThreadRecord) -> ThreadObservation? {
        guard record.source != "codex_exec" else { return nil }
        guard FileManager.default.fileExists(atPath: record.rolloutPath) else {
            return nil
        }
        guard let data = readTail(atPath: record.rolloutPath), !data.isEmpty else {
            return nil
        }

        var turns: [String: TurnObservation] = [:]
        var currentTurnId: String?
        let decoder = JSONDecoder()
        for line in data.split(separator: 0x0A) {
            guard let event = try? decoder.decode(
                RolloutEvent.self,
                from: Data(line)
            ), let payload = event.payload?.objectValue else {
                continue
            }
            let eventDate = event.timestamp.flatMap(parseDate)
            if event.type == "turn_context", let turnId = payload.string("turn_id") {
                currentTurnId = turnId
                continue
            }

            let payloadType = payload.string("type")
                ?? (event.type == "turn_aborted" ? "turn_aborted" : nil)
            let turnId = payload.string("turn_id")
                ?? payload.object("internal_chat_message_metadata_passthrough")?
                    .string("turn_id")
                ?? currentTurnId
            guard let turnId else { continue }

            var observation = turns[turnId] ?? TurnObservation(
                turnId: turnId,
                startedAt: nil,
                completedAt: nil,
                completedStatus: nil,
                activity: nil,
                recap: nil,
                lastEventAt: nil
            )
            observation.lastEventAt = eventDate ?? observation.lastEventAt

            switch payloadType {
            case "task_started":
                observation.startedAt = parseUnixDate(payload.integer("started_at"))
                    ?? eventDate
                observation.completedAt = nil
                observation.completedStatus = nil
                observation.activity = "Working in Codex app"
            case "task_complete":
                observation.completedAt = parseUnixDate(payload.integer("completed_at"))
                    ?? eventDate
                observation.completedStatus = "completed"
                observation.recap = payload.string("last_agent_message")
            case "turn_aborted":
                observation.completedAt = parseUnixDate(payload.integer("completed_at"))
                    ?? eventDate
                observation.completedStatus = "interrupted"
                observation.activity = "Cancelled in Codex app"
            case "agent_message":
                if let message = payload.string("message") {
                    observation.activity = compactActivity(message)
                }
            case "mcp_tool_call", "dynamic_tool_call", "collab_agent_tool_call":
                observation.activity = "Using a Codex tool"
            case "patch_apply_end":
                observation.activity = "Applying file changes"
            default:
                if event.type == "response_item",
                   payloadType == "custom_tool_call",
                   let name = payload.string("name") {
                    observation.activity = activityForTool(name)
                }
            }
            turns[turnId] = observation
        }

        guard let turn = turns.values
            .filter({ $0.startedAt != nil })
            .max(by: { lhs, rhs in
                (lhs.startedAt ?? .distantPast) < (rhs.startedAt ?? .distantPast)
            }) else {
            return nil
        }
        return ThreadObservation(record: record, turn: turn)
    }

    private static func makeTask(
        _ observation: ThreadObservation,
        now: Date
    ) -> CodexDesktopTask? {
        let turn = observation.turn
        guard let startedAt = turn.startedAt else { return nil }
        let completedAt = turn.completedAt
        if let completedAt, now.timeIntervalSince(completedAt) > completedRetention {
            return nil
        }

        let state: DeckTaskState
        if completedAt == nil {
            state = .running
        } else if turn.completedStatus == "interrupted" {
            state = .cancelled
        } else {
            state = .completed
        }
        let elapsed = completedAt.map {
            max(0, $0.timeIntervalSince(startedAt))
        } ?? max(0, now.timeIntervalSince(startedAt))
        let boundedElapsed = UInt32(
            min(elapsed.rounded(.down), Double(UInt32.max))
        )
        let title = compactTitle(observation.record.title)
        let activity = compactActivity(
            turn.activity ?? {
                switch state {
                case .running: return "Working in Codex app"
                case .cancelled: return "Cancelled in Codex app"
                default: return "Completed in Codex app"
                }
            }()
        )
        let recap = turn.recap.map { compactActivity($0) }
        return CodexDesktopTask(
            threadId: observation.record.id,
            title: title,
            state: state,
            elapsedSeconds: boundedElapsed,
            activity: activity,
            recap: recap
        )
    }

    private static func readTail(atPath path: String) -> Data? {
        guard let handle = try? FileHandle(forReadingFrom: URL(fileURLWithPath: path)) else {
            return nil
        }
        defer { try? handle.close() }
        guard let end = try? handle.seekToEnd() else { return nil }
        let length = min(end, UInt64(maxRolloutBytes))
        guard (try? handle.seek(toOffset: end - length)) != nil else { return nil }
        return try? handle.read(upToCount: Int(length))
    }

    private static func parseDate(_ value: String) -> Date? {
        let formatter = ISO8601DateFormatter()
        formatter.formatOptions = [.withInternetDateTime, .withFractionalSeconds]
        return formatter.date(from: value)
    }

    private static func parseUnixDate(_ value: Int64?) -> Date? {
        guard let value else { return nil }
        return Date(timeIntervalSince1970: TimeInterval(value))
    }

    private static func compactTitle(_ value: String) -> String {
        let firstLine = value.split(whereSeparator: { $0.isNewline }).first
            .map(String.init) ?? value
        return compactActivity(firstLine, maximumLength: 120)
    }

    private static func compactActivity(
        _ value: String,
        maximumLength: Int = 180
    ) -> String {
        let compact = value
            .split(whereSeparator: { $0.isWhitespace })
            .joined(separator: " ")
        guard compact.count > maximumLength else { return compact }
        return String(compact.prefix(maximumLength - 1)) + "…"
    }

    private static func activityForTool(_ name: String) -> String {
        switch name.lowercased() {
        case "exec", "shell": return "Running a command"
        case "apply_patch": return "Applying file changes"
        case "web", "browser": return "Searching the web"
        default: return "Using a Codex tool"
        }
    }
}
