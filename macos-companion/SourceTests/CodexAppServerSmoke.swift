import Foundation

@main
struct CodexAppServerSmoke {
    static func main() throws {
        let workspace = FileManager.default.currentDirectoryPath
        let first = try SmokeSession(workspace: workspace)
        let threadId = try first.startAndComplete(
            prompt: "Reply with exactly AGENT_HARNESS_SMOKE_OK. Do not use tools or modify files."
        )
        first.stop()

        let resumed = try SmokeSession(workspace: workspace)
        defer { resumed.stop() }
        try resumed.resume(threadId: threadId)
        _ = try resumed.startAndComplete(
            prompt: "Reply with exactly AGENT_HARNESS_RESUME_OK. Do not use tools or modify files."
        )
        print("Codex app-server start/stream/resume smoke passed")
    }
}

private final class SmokeSession: @unchecked Sendable {
    private let client: CodexAppServerClient
    private let state = SmokeState()
    private let workspace: String

    init(workspace: String) throws {
        self.workspace = workspace
        client = CodexAppServerClient { [state] event in
            state.record(event)
        }
        client.start()
        guard state.ready.wait(timeout: .now() + 20) == .success else {
            throw SmokeFailure("Timed out waiting for app-server initialization.")
        }
        if let failure = state.failure {
            throw SmokeFailure(failure)
        }
    }

    func startAndComplete(prompt: String) throws -> String {
        let threadResponse = try request { completion in
            client.startThread(workspace: workspace, completion: completion)
        }
        guard let threadId = threadResponse.object("thread")?.string("id") else {
            throw SmokeFailure("thread/start did not return a thread id.")
        }

        _ = try request { completion in
            client.startTurn(threadId: threadId, prompt: prompt, completion: completion)
        }
        guard state.turnCompleted.wait(timeout: .now() + 90) == .success else {
            throw SmokeFailure("Timed out waiting for turn completion.")
        }
        guard state.completedStatus == "completed" else {
            throw SmokeFailure(
                "Smoke turn completed with status \(state.completedStatus ?? "missing")."
            )
        }
        guard state.deltas.contains("AGENT_HARNESS_") else {
            throw SmokeFailure("Smoke turn did not stream an agent message delta.")
        }
        return threadId
    }

    func resume(threadId: String) throws {
        let response = try request { completion in
            client.resumeThread(
                threadId: threadId,
                workspace: workspace,
                completion: completion
            )
        }
        guard response.object("thread")?.string("id") == threadId else {
            throw SmokeFailure("thread/resume returned the wrong thread id.")
        }
    }

    func stop() {
        client.stop()
    }

    private func request(
        _ send: (@escaping CodexAppServerClient.ResponseHandler) -> Void
    ) throws -> [String: JSONValue] {
        let response = ResponseBox()
        send { result in response.set(result) }
        guard let result = response.wait(timeout: .now() + 20) else {
            throw SmokeFailure("Timed out waiting for an app-server response.")
        }
        switch result {
        case .success(let value): return value
        case .failure(let error): throw SmokeFailure(error.localizedDescription)
        }
    }
}

private final class SmokeState: @unchecked Sendable {
    let ready = DispatchSemaphore(value: 0)
    let turnCompleted = DispatchSemaphore(value: 0)
    private let lock = NSLock()
    private(set) var failure: String?
    private(set) var completedStatus: String?
    private(set) var deltas = ""

    func record(_ event: CodexAppServerEvent) {
        switch event {
        case .connectionChanged(.ready):
            ready.signal()
        case .connectionChanged(.failed(let message)):
            lock.lock()
            failure = message
            lock.unlock()
            ready.signal()
        case .turnCompleted(_, _, let status, _):
            lock.lock()
            completedStatus = status
            lock.unlock()
            turnCompleted.signal()
        case .agentMessageDelta(_, _, _, let delta):
            lock.lock()
            deltas.append(delta)
            lock.unlock()
        default:
            break
        }
    }
}

private final class ResponseBox: @unchecked Sendable {
    private let lock = NSLock()
    private var result: CodexAppServerClient.ObjectResult?
    private let ready = DispatchSemaphore(value: 0)

    func set(_ result: CodexAppServerClient.ObjectResult) {
        lock.lock()
        self.result = result
        lock.unlock()
        ready.signal()
    }

    func wait(timeout: DispatchTime) -> CodexAppServerClient.ObjectResult? {
        guard ready.wait(timeout: timeout) == .success else { return nil }
        lock.lock()
        defer { lock.unlock() }
        return result
    }
}

private struct SmokeFailure: LocalizedError {
    let message: String

    init(_ message: String) { self.message = message }
    var errorDescription: String? { message }
}
