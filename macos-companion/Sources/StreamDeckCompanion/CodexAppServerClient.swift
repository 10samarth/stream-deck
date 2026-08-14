import Foundation

final class CodexAppServerClient: @unchecked Sendable {
    typealias EventHandler = @Sendable (CodexAppServerEvent) -> Void
    typealias ObjectResult = Result<[String: JSONValue], CodexAppServerError>
    typealias ResponseHandler = @Sendable (ObjectResult) -> Void

    private let eventHandler: EventHandler
    private let stateLock = NSLock()
    private let outputLock = NSLock()
    private let writeLock = NSLock()

    private var process: Process?
    private var inputHandle: FileHandle?
    private var outputHandle: FileHandle?
    private var errorHandle: FileHandle?
    private var outputBuffer = Data()
    private var pending: [Int64: ResponseHandler] = [:]
    private var nextRequestId: Int64 = 1
    private var ready = false
    private var stopping = false
    private var lastStandardError = ""

    init(eventHandler: @escaping EventHandler) {
        self.eventHandler = eventHandler
    }

    deinit {
        stop()
    }

    func start() {
        stateLock.lock()
        guard process == nil else {
            stateLock.unlock()
            return
        }
        stopping = false
        lastStandardError = ""
        stateLock.unlock()

        eventHandler(.connectionChanged(.starting))

        guard let executable = findCodexExecutable() else {
            eventHandler(.connectionChanged(.failed(
                CodexAppServerError.executableNotFound.localizedDescription
            )))
            return
        }

        let newProcess = Process()
        let inputPipe = Pipe()
        let outputPipe = Pipe()
        let errorPipe = Pipe()
        newProcess.executableURL = URL(fileURLWithPath: executable)
        newProcess.arguments = ["app-server", "--listen", "stdio://"]
        newProcess.standardInput = inputPipe
        newProcess.standardOutput = outputPipe
        newProcess.standardError = errorPipe

        outputPipe.fileHandleForReading.readabilityHandler = { [weak self] handle in
            self?.consumeOutput(handle.availableData)
        }
        errorPipe.fileHandleForReading.readabilityHandler = { [weak self] handle in
            self?.consumeStandardError(handle.availableData)
        }
        newProcess.terminationHandler = { [weak self] process in
            self?.processTerminated(status: process.terminationStatus)
        }

        stateLock.lock()
        process = newProcess
        inputHandle = inputPipe.fileHandleForWriting
        outputHandle = outputPipe.fileHandleForReading
        errorHandle = errorPipe.fileHandleForReading
        stateLock.unlock()

        do {
            try newProcess.run()
        } catch {
            clearProcessState()
            eventHandler(.connectionChanged(.failed(
                CodexAppServerError.transport(error.localizedDescription)
                    .localizedDescription
            )))
            return
        }

        initializeConnection()
    }

    func stop() {
        stateLock.lock()
        stopping = true
        ready = false
        let runningProcess = process
        let output = outputHandle
        let error = errorHandle
        process = nil
        inputHandle = nil
        outputHandle = nil
        errorHandle = nil
        let callbacks = Array(pending.values)
        pending.removeAll()
        stateLock.unlock()

        output?.readabilityHandler = nil
        error?.readabilityHandler = nil
        if let runningProcess, runningProcess.isRunning {
            runningProcess.terminate()
        }
        callbacks.forEach { $0(.failure(.notRunning)) }
        eventHandler(.connectionChanged(.stopped))
    }

    func startThread(
        workspace: String,
        completion: @escaping ResponseHandler
    ) {
        guard isReady else {
            completion(.failure(.notReady))
            return
        }
        sendRequest(
            method: "thread/start",
            params: [
                "cwd": .string(workspace),
                "sandbox": .string("workspace-write"),
                "approvalPolicy": .string("on-request"),
                "approvalsReviewer": .string("user")
            ],
            completion: completion
        )
    }

    func resumeThread(
        threadId: String,
        workspace: String,
        completion: @escaping ResponseHandler
    ) {
        guard isReady else {
            completion(.failure(.notReady))
            return
        }
        sendRequest(
            method: "thread/resume",
            params: [
                "threadId": .string(threadId),
                "cwd": .string(workspace),
                "sandbox": .string("workspace-write"),
                "approvalPolicy": .string("on-request"),
                "approvalsReviewer": .string("user")
            ],
            completion: completion
        )
    }

    func startTurn(
        threadId: String,
        prompt: String,
        completion: @escaping ResponseHandler
    ) {
        guard isReady else {
            completion(.failure(.notReady))
            return
        }
        sendRequest(
            method: "turn/start",
            params: [
                "threadId": .string(threadId),
                "input": .array([
                    .object([
                        "type": .string("text"),
                        "text": .string(prompt)
                    ])
                ])
            ],
            completion: completion
        )
    }

    func interrupt(
        threadId: String,
        turnId: String,
        completion: @escaping ResponseHandler
    ) {
        sendRequest(
            method: "turn/interrupt",
            params: [
                "threadId": .string(threadId),
                "turnId": .string(turnId)
            ],
            completion: completion
        )
    }

    func respond(
        to request: CodexApprovalRequest,
        decision: CodexApprovalDecision
    ) -> Bool {
        sendResponse(
            id: request.requestId,
            result: ["decision": .string(decision.rawValue)]
        )
    }

    func answer(
        request: CodexQuestionRequest,
        answers: [String: [String]]
    ) -> Bool {
        let encodedAnswers = answers.mapValues { values in
            JSONValue.object([
                "answers": .array(values.map(JSONValue.string))
            ])
        }
        return sendResponse(
            id: request.requestId,
            result: ["answers": .object(encodedAnswers)]
        )
    }

    private var isReady: Bool {
        stateLock.lock()
        defer { stateLock.unlock() }
        return ready && process?.isRunning == true
    }

    private func findCodexExecutable() -> String? {
        let environment = ProcessInfo.processInfo.environment
        let candidates = [
            environment["CODEX_EXECUTABLE"],
            "/Applications/ChatGPT.app/Contents/Resources/codex",
            "/opt/homebrew/bin/codex",
            "/usr/local/bin/codex"
        ].compactMap { $0 }

        return candidates.first {
            FileManager.default.isExecutableFile(atPath: $0)
        }
    }

    private func initializeConnection() {
        sendRequest(
            method: "initialize",
            params: [
                "clientInfo": .object([
                    "name": .string("stream_deck_companion"),
                    "title": .string("Stream Deck Companion"),
                    "version": .string("0.1.0")
                ])
            ],
            requiresReady: false
        ) { [weak self] result in
            guard let self else { return }
            switch result {
            case .success(let response):
                let version = response.string("userAgent") ?? "Codex"
                self.sendNotification(method: "initialized", params: [:])
                self.stateLock.lock()
                self.ready = true
                self.stateLock.unlock()
                self.eventHandler(.connectionChanged(.ready(version)))
                self.readRateLimits()
            case .failure(let error):
                self.eventHandler(.connectionChanged(.failed(
                    error.localizedDescription
                )))
            }
        }
    }

    private func readRateLimits() {
        sendRequest(
            method: "account/rateLimits/read",
            params: nil
        ) { [weak self] result in
            guard let self else { return }
            guard case .success(let response) = result,
                  let limits = response.object("rateLimits") else {
                return
            }
            self.eventHandler(.rateLimitsUpdated(
                Self.rateLimitSnapshot(from: limits),
                authoritative: true
            ))
        }
    }

    private func sendRequest(
        method: String,
        params: [String: JSONValue]?,
        requiresReady: Bool = true,
        completion: @escaping ResponseHandler
    ) {
        stateLock.lock()
        let running = process?.isRunning == true
        let connectionReady = ready
        guard running, !requiresReady || connectionReady else {
            stateLock.unlock()
            completion(.failure(running ? .notReady : .notRunning))
            return
        }
        let requestId = nextRequestId
        nextRequestId += 1
        pending[requestId] = completion
        stateLock.unlock()

        let sent = sendObject([
            "id": .integer(requestId),
            "method": .string(method),
            "params": params.map(JSONValue.object) ?? .null
        ])
        if !sent {
            stateLock.lock()
            let callback = pending.removeValue(forKey: requestId)
            stateLock.unlock()
            callback?(.failure(.notRunning))
        }
    }

    private func sendNotification(
        method: String,
        params: [String: JSONValue]
    ) {
        _ = sendObject([
            "method": .string(method),
            "params": .object(params)
        ])
    }

    private func sendResponse(
        id: JSONValue,
        result: [String: JSONValue]
    ) -> Bool {
        sendObject([
            "id": id,
            "result": .object(result)
        ])
    }

    private func sendErrorResponse(
        id: JSONValue,
        code: Int64,
        message: String
    ) {
        _ = sendObject([
            "id": id,
            "error": .object([
                "code": .integer(code),
                "message": .string(message)
            ])
        ])
    }

    private func sendObject(_ object: [String: JSONValue]) -> Bool {
        guard var data = try? JSONEncoder().encode(JSONValue.object(object)) else {
            return false
        }
        data.append(0x0A)

        stateLock.lock()
        let handle = inputHandle
        let running = process?.isRunning == true
        stateLock.unlock()
        guard running, let handle else { return false }

        writeLock.lock()
        defer { writeLock.unlock() }
        do {
            try handle.write(contentsOf: data)
            return true
        } catch {
            return false
        }
    }

    private func consumeOutput(_ data: Data) {
        guard !data.isEmpty else { return }
        outputLock.lock()
        outputBuffer.append(data)
        var lines: [Data] = []
        while let newline = outputBuffer.firstIndex(of: 0x0A) {
            lines.append(Data(outputBuffer[..<newline]))
            outputBuffer.removeSubrange(...newline)
        }
        outputLock.unlock()

        for line in lines where !line.isEmpty {
            handleLine(Data(line))
        }
    }

    private func consumeStandardError(_ data: Data) {
        guard !data.isEmpty, let text = String(data: data, encoding: .utf8) else {
            return
        }
        stateLock.lock()
        lastStandardError.append(text)
        if lastStandardError.count > 2_000 {
            lastStandardError = String(lastStandardError.suffix(2_000))
        }
        stateLock.unlock()
    }

    private func handleLine(_ data: Data) {
        guard let value = try? JSONDecoder().decode(JSONValue.self, from: data),
              let message = value.objectValue else {
            return
        }

        if let method = message.string("method") {
            if let requestId = message["id"] {
                handleServerRequest(
                    id: requestId,
                    method: method,
                    params: message.object("params") ?? [:]
                )
            } else {
                handleNotification(
                    method: method,
                    params: message.object("params") ?? [:]
                )
            }
            return
        }

        guard let requestId = message.integer("id") else { return }
        stateLock.lock()
        let callback = pending.removeValue(forKey: requestId)
        stateLock.unlock()
        guard let callback else { return }

        if let error = message.object("error") {
            callback(.failure(.requestFailed(
                error.string("message") ?? "Codex request failed."
            )))
        } else if let result = message.object("result") {
            callback(.success(result))
        } else {
            callback(.failure(.invalidResponse("missing result")))
        }
    }

    private func handleNotification(
        method: String,
        params: [String: JSONValue]
    ) {
        switch method {
        case "account/rateLimits/updated":
            guard let limits = params.object("rateLimits") else { return }
            eventHandler(.rateLimitsUpdated(
                Self.rateLimitSnapshot(from: limits),
                authoritative: false
            ))

        case "turn/started":
            guard let threadId = params.string("threadId"),
                  let turnId = params.object("turn")?.string("id") else { return }
            eventHandler(.turnStarted(threadId: threadId, turnId: turnId))

        case "turn/completed":
            guard let threadId = params.string("threadId"),
                  let turn = params.object("turn"),
                  let turnId = turn.string("id"),
                  let status = turn.string("status") else { return }
            let error = turn.object("error")?.string("message")
            eventHandler(.turnCompleted(
                threadId: threadId,
                turnId: turnId,
                status: status,
                error: error
            ))

        case "item/started":
            if let update = itemUpdate(from: params) {
                eventHandler(.itemStarted(update))
            }

        case "item/completed":
            if let update = itemUpdate(from: params) {
                eventHandler(.itemCompleted(update))
            }

        case "item/agentMessage/delta":
            guard let threadId = params.string("threadId"),
                  let turnId = params.string("turnId"),
                  let itemId = params.string("itemId"),
                  let delta = params.string("delta") else { return }
            eventHandler(.agentMessageDelta(
                threadId: threadId,
                turnId: turnId,
                itemId: itemId,
                delta: delta
            ))

        default:
            break
        }
    }

    private static func rateLimitSnapshot(
        from limits: [String: JSONValue]
    ) -> CodexRateLimitSnapshot {
        func window(
            _ value: [String: JSONValue]?
        ) -> CodexRateLimitWindow? {
            guard let value,
                  let usedPercent = value.integer("usedPercent") else {
                return nil
            }
            return CodexRateLimitWindow(
                usedPercent: Int(usedPercent),
                resetsAt: value.integer("resetsAt"),
                windowDurationMinutes: value.integer("windowDurationMins")
            )
        }

        var individual: CodexSpendControlLimit?
        if let value = limits.object("individualLimit"),
           let remainingPercent = value.integer("remainingPercent"),
           let resetsAt = value.integer("resetsAt") {
            individual = CodexSpendControlLimit(
                remainingPercent: Int(remainingPercent),
                resetsAt: resetsAt
            )
        }

        let reached: Bool?
        if let spendControlReached = limits.bool("spendControlReached") {
            reached = spendControlReached
        } else if limits.string("rateLimitReachedType") != nil {
            reached = true
        } else {
            reached = nil
        }

        return CodexRateLimitSnapshot(
            primary: window(limits.object("primary")),
            secondary: window(limits.object("secondary")),
            individual: individual,
            planType: limits.string("planType"),
            limitName: limits.string("limitName"),
            reached: reached
        )
    }

    private func handleServerRequest(
        id: JSONValue,
        method: String,
        params: [String: JSONValue]
    ) {
        let requestIdentifier = identifier(for: id)
        guard let threadId = params.string("threadId"),
              let turnId = params.string("turnId"),
              let itemId = params.string("itemId") else {
            sendErrorResponse(
                id: id,
                code: -32602,
                message: "Missing thread, turn, or item correlation fields."
            )
            return
        }

        switch method {
        case "item/commandExecution/requestApproval":
            let network = params.object("networkApprovalContext")
            let proposedNetworkRules = params.array(
                "proposedNetworkPolicyAmendments"
            ) ?? []
            let availableDecisions = params.array("availableDecisions")?
                .compactMap(\.stringValue)
            let command = params.string("command") ?? "Command execution"
            let summary = network.map {
                "Network access to \($0.string("host") ?? "unknown host")"
            } ?? params.string("reason") ?? "Run command"
            eventHandler(.approvalRequested(CodexApprovalRequest(
                id: requestIdentifier,
                requestId: id,
                kind: .command,
                threadId: threadId,
                turnId: turnId,
                itemId: itemId,
                summary: summary,
                detail: command,
                workingDirectory: params.string("cwd"),
                requestsNetworkAccess: network != nil || !proposedNetworkRules.isEmpty,
                requestsAdditionalPermissions:
                    params.object("additionalPermissions") != nil,
                allowsAccept: availableDecisions == nil ||
                    availableDecisions?.contains("accept") == true
            )))

        case "item/fileChange/requestApproval":
            eventHandler(.approvalRequested(CodexApprovalRequest(
                id: requestIdentifier,
                requestId: id,
                kind: .fileChange,
                threadId: threadId,
                turnId: turnId,
                itemId: itemId,
                summary: params.string("reason") ?? "Apply file changes",
                detail: params.string("grantRoot") ?? "Workspace files",
                workingDirectory: nil,
                requestsNetworkAccess: false,
                requestsAdditionalPermissions: true,
                allowsAccept: true
            )))

        case "item/tool/requestUserInput":
            let questions = (params.array("questions") ?? []).compactMap {
                parseQuestion($0)
            }
            guard !questions.isEmpty else {
                sendErrorResponse(
                    id: id,
                    code: -32602,
                    message: "Unsupported or malformed user-input request."
                )
                return
            }
            eventHandler(.questionRequested(CodexQuestionRequest(
                id: requestIdentifier,
                requestId: id,
                threadId: threadId,
                turnId: turnId,
                itemId: itemId,
                questions: questions
            )))

        default:
            sendErrorResponse(
                id: id,
                code: -32601,
                message: "Unsupported Codex app-server request: \(method)"
            )
        }
    }

    private func parseQuestion(_ value: JSONValue) -> CodexQuestion? {
        guard let question = value.objectValue,
              let id = question.string("id"),
              let header = question.string("header"),
              let prompt = question.string("question") else { return nil }
        let options = (question.array("options") ?? []).enumerated().compactMap {
            index, value -> CodexQuestionOption? in
            guard let option = value.objectValue,
                  let label = option.string("label") else { return nil }
            return CodexQuestionOption(
                id: "\(id)-\(index)",
                label: label,
                description: option.string("description")
            )
        }
        return CodexQuestion(
            id: id,
            header: header,
            prompt: prompt,
            options: options,
            isSecret: question.bool("isSecret") ?? false,
            isOther: question.bool("isOther") ?? false
        )
    }

    private func itemUpdate(
        from params: [String: JSONValue]
    ) -> CodexItemUpdate? {
        guard let threadId = params.string("threadId"),
              let turnId = params.string("turnId"),
              let item = params.object("item"),
              let itemId = item.string("id"),
              let type = item.string("type") else { return nil }

        let activity: String
        switch type {
        case "agentMessage": activity = "Writing response"
        case "reasoning": activity = "Thinking"
        case "plan": activity = "Planning"
        case "commandExecution": activity = "Running command"
        case "fileChange": activity = "Applying file changes"
        case "webSearch": activity = "Searching the web"
        case "mcpToolCall": activity = "Using \(item.string("tool") ?? "tool")"
        case "dynamicToolCall": activity = "Using \(item.string("tool") ?? "tool")"
        case "collabAgentToolCall": activity = "Coordinating agents"
        default: activity = "Working"
        }

        return CodexItemUpdate(
            threadId: threadId,
            turnId: turnId,
            itemId: itemId,
            type: type,
            activity: activity,
            text: item.string("text")
        )
    }

    private func identifier(for value: JSONValue) -> String {
        switch value {
        case .string(let id): return "string:\(id)"
        case .integer(let id): return "number:\(id)"
        case .number(let id): return "number:\(id)"
        default: return UUID().uuidString
        }
    }

    private func processTerminated(status: Int32) {
        stateLock.lock()
        let wasStopping = stopping
        let detail = lastStandardError.trimmingCharacters(
            in: .whitespacesAndNewlines
        )
        let callbacks = Array(pending.values)
        pending.removeAll()
        ready = false
        process = nil
        inputHandle = nil
        let output = outputHandle
        let error = errorHandle
        outputHandle = nil
        errorHandle = nil
        stateLock.unlock()

        output?.readabilityHandler = nil
        error?.readabilityHandler = nil
        callbacks.forEach { $0(.failure(.notRunning)) }

        if !wasStopping {
            let message = detail.isEmpty
                ? "Codex app-server exited with status \(status)."
                : detail
            eventHandler(.connectionChanged(.failed(message)))
        }
    }

    private func clearProcessState() {
        stateLock.lock()
        outputHandle?.readabilityHandler = nil
        errorHandle?.readabilityHandler = nil
        process = nil
        inputHandle = nil
        outputHandle = nil
        errorHandle = nil
        ready = false
        stateLock.unlock()
    }
}
