import Combine
import Foundation

enum AgentTaskState: String, Codable, Sendable {
    case queued
    case running
    case waitingForApproval
    case waitingForAnswer
    case completed
    case failed
    case cancelled

    var deckState: DeckTaskState {
        switch self {
        case .queued: return .queued
        case .running: return .running
        case .waitingForApproval: return .waitingForApproval
        case .waitingForAnswer: return .waitingForAnswer
        case .completed: return .completed
        case .failed: return .failed
        case .cancelled: return .cancelled
        }
    }
}

struct AgentTask: Identifiable, Sendable {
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
    var pendingApproval: CodexApprovalRequest?
    var pendingQuestion: CodexQuestionRequest?
}

@MainActor
final class AgentHarnessController: ObservableObject {
    private enum VoiceCaptureTarget {
        case newTask
        case question(taskId: UUID, requestId: UInt32, questionId: String)
        case draft
    }

    private struct PendingVoiceResult {
        let sessionId: UInt32
        let target: VoiceCaptureTarget
        let kind: DeckVoiceResultKind
        let transcript: String
    }

    private enum Key {
        static let workspacePath = "agentHarnessWorkspacePath"
    }

    @Published var prompt = ""
    @Published var workspacePath: String
    @Published private(set) var connectionState = CodexConnectionState.stopped
    @Published private(set) var tasks: [AgentTask] = []
    @Published private(set) var loops: [AgentLoopDefinition] = []
    @Published private(set) var goals: [AgentGoalDefinition] = []
    @Published private(set) var desktopTasks: [CodexDesktopTask] = []
    @Published private(set) var rateLimits: CodexRateLimitSnapshot?
    @Published private(set) var errorMessage: String?
    @Published private(set) var persistenceReady = false
    let speechTranscriber: LocalSpeechTranscriber

    private var client: CodexAppServerClient!
    private var desktopMonitor: CodexDesktopStatusMonitor!
    private let defaults: UserDefaults
    private var deckSender: ((DeckMessageType, Data) -> Void)?
    private var deckSnapshotFingerprints: [UUID: String] = [:]
    private var desktopDeckFingerprints: [String: String] = [:]
    private var desktopTaskStates: [String: DeckTaskState] = [:]
    private var deckInteractionFingerprints: [UUID: String] = [:]
    private var deckRequestTokens: [String: UInt32] = [:]
    private var nextDeckRequestToken: UInt32 = 1
    private let automationStore: AutomationStore
    private var automationDocument = AutomationStateDocument.empty
    private var nextPersistenceRevision: UInt64 = 1
    private var persistenceTask: Task<Void, Never>?
    private var schedulerTask: Task<Void, Never>?
    private var loopIdByTaskId: [UUID: UUID] = [:]
    private var goalIdByTaskId: [UUID: UUID] = [:]
    private var taskIdsPendingDeletion: Set<UUID> = []
    private var goalIdsResumingCurrentIteration: Set<UUID> = []
    private var taskIdsResumingCurrentTurn: Set<UUID> = []
    private let goalVerifier = GoalVerifier()
    private var didResumePersistedGoals = false
    private var cancellables: Set<AnyCancellable> = []
    private var voiceCaptureTarget = VoiceCaptureTarget.newTask
    private var activeVoiceSessionId: UInt32?
    private var pendingVoiceResult: PendingVoiceResult?

    init(
        defaults: UserDefaults = .standard,
        automationStore: AutomationStore = AutomationStore()
    ) {
        self.defaults = defaults
        self.automationStore = automationStore
        speechTranscriber = LocalSpeechTranscriber()
        workspacePath = defaults.string(forKey: Key.workspacePath)
            ?? FileManager.default.currentDirectoryPath

        client = CodexAppServerClient { [weak self] event in
            Task { @MainActor [weak self] in
                self?.handle(event)
            }
        }
        desktopMonitor = CodexDesktopStatusMonitor { [weak self] snapshot in
            self?.handleDesktopTasks(snapshot)
        }
        speechTranscriber.$state
            .removeDuplicates()
            .sink { [weak self] state in
                self?.handleSpeechState(state)
            }
            .store(in: &cancellables)
        client.start()
        desktopMonitor.start()
        loadPersistedState()
    }

    deinit {
        persistenceTask?.cancel()
        schedulerTask?.cancel()
        client?.stop()
    }

    var canSubmit: Bool {
        guard case .ready = connectionState else { return false }
        return persistenceReady
            && !prompt.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
            && isValidWorkspace(workspacePath)
    }

    func submitTask() {
        let trimmedPrompt = prompt.trimmingCharacters(in: .whitespacesAndNewlines)
        let trimmedWorkspace = workspacePath.trimmingCharacters(
            in: .whitespacesAndNewlines
        )
        guard !trimmedPrompt.isEmpty else {
            errorMessage = "Enter a task for Codex."
            return
        }
        guard let canonicalWorkspace = canonicalWorkspacePath(trimmedWorkspace) else {
            errorMessage = "Choose an existing workspace directory."
            return
        }
        guard case .ready = connectionState else {
            errorMessage = "Codex is not ready yet."
            return
        }

        defaults.set(canonicalWorkspace, forKey: Key.workspacePath)
        workspacePath = canonicalWorkspace

        _ = startTask(prompt: trimmedPrompt, workspace: canonicalWorkspace)
        prompt = ""
        errorMessage = nil
    }

    func createLoop(
        name: String,
        prompt: String,
        workspace: String,
        schedule: LoopSchedule,
        allowOverlap: Bool = false,
        missedRunPolicy: MissedRunPolicy = .runOnce
    ) {
        let cleanName = name.trimmingCharacters(in: .whitespacesAndNewlines)
        let cleanPrompt = prompt.trimmingCharacters(in: .whitespacesAndNewlines)
        let requestedWorkspace = workspace.trimmingCharacters(
            in: .whitespacesAndNewlines
        )
        guard !cleanName.isEmpty, !cleanPrompt.isEmpty else {
            errorMessage = "A Loop needs a name and task prompt."
            return
        }
        guard let cleanWorkspace = canonicalWorkspacePath(requestedWorkspace) else {
            errorMessage = "Choose an existing Loop workspace directory."
            return
        }
        do {
            try LoopScheduleCalculator.validate(schedule)
        } catch {
            errorMessage = error.localizedDescription
            return
        }
        let now = Date()
        loops.append(AgentLoopDefinition(
            id: UUID(),
            name: cleanName,
            prompt: cleanPrompt,
            workspace: cleanWorkspace,
            schedule: schedule,
            enabled: true,
            allowOverlap: allowOverlap,
            missedRunPolicy: missedRunPolicy,
            lastRun: nil,
            nextRun: LoopScheduleCalculator.nextDate(after: now, schedule: schedule),
            lastExecutionID: nil,
            consecutiveFailures: 0
        ))
        schedulePersistence(immediate: true)
    }

    func setLoopEnabled(_ id: UUID, enabled: Bool) {
        guard let index = loops.firstIndex(where: { $0.id == id }) else { return }
        loops[index].enabled = enabled
        if enabled && (loops[index].nextRun == nil || loops[index].nextRun! <= Date()) {
            loops[index].nextRun = LoopScheduleCalculator.nextDate(
                after: Date(),
                schedule: loops[index].schedule
            )
            loops[index].consecutiveFailures = 0
        }
        schedulePersistence(immediate: true)
    }

    func runLoopNow(_ id: UUID) {
        guard let index = loops.firstIndex(where: { $0.id == id }) else { return }
        loops[index].nextRun = Date()
        schedulePersistence(immediate: true)
        Task { [weak self] in
            await self?.runDueLoops()
        }
    }

    func deleteLoop(_ id: UUID) {
        loops.removeAll { $0.id == id }
        schedulePersistence(immediate: true)
    }

    func createGoal(
        name: String,
        objective: String,
        workspace: String,
        verificationCommand: String?,
        maximumIterations: Int,
        deadline: Date
    ) {
        let cleanName = name.trimmingCharacters(in: .whitespacesAndNewlines)
        let cleanObjective = objective.trimmingCharacters(
            in: .whitespacesAndNewlines
        )
        let requestedWorkspace = workspace.trimmingCharacters(
            in: .whitespacesAndNewlines
        )
        let cleanVerification = verificationCommand?.trimmingCharacters(
            in: .whitespacesAndNewlines
        )
        guard !cleanName.isEmpty, !cleanObjective.isEmpty else {
            errorMessage = "A Goal needs a name and objective."
            return
        }
        guard let cleanWorkspace = canonicalWorkspacePath(requestedWorkspace) else {
            errorMessage = "Choose an existing Goal workspace directory."
            return
        }
        guard (1...50).contains(maximumIterations), deadline > Date() else {
            errorMessage = "Use 1–50 iterations and a future deadline."
            return
        }

        let goal = AgentGoalDefinition(
            id: UUID(),
            name: cleanName,
            objective: cleanObjective,
            workspace: cleanWorkspace,
            threadId: nil,
            verificationCommand: cleanVerification?.isEmpty == false
                ? cleanVerification
                : nil,
            maximumIterations: maximumIterations,
            deadline: deadline,
            iterationCount: 0,
            state: .ready,
            lastFailure: nil,
            repeatedFailureCount: 0,
            nextIterationAt: nil,
            updatedAt: Date()
        )
        goals.insert(goal, at: 0)
        schedulePersistence(immediate: true)
        startGoal(goal.id)
    }

    func startGoal(_ id: UUID) {
        guard persistenceReady, case .ready = connectionState else {
            errorMessage = "Codex must be ready before a Goal can run."
            return
        }
        guard let index = goals.firstIndex(where: { $0.id == id }) else { return }
        guard goals[index].state == .ready || goals[index].state == .failed else {
            return
        }
        if let nextIterationAt = goals[index].nextIterationAt,
           nextIterationAt > Date() {
            return
        }
        guard Date() < goals[index].deadline else {
            stopGoal(at: index, message: "Deadline reached")
            return
        }
        let resumesCurrentIteration = goalIdsResumingCurrentIteration.remove(id) != nil
        guard resumesCurrentIteration ||
                goals[index].iterationCount < goals[index].maximumIterations else {
            stopGoal(at: index, message: "Maximum iterations reached")
            return
        }

        let previousGoal = goals[index]
        if !resumesCurrentIteration {
            goals[index].iterationCount += 1
        }
        goals[index].state = .running
        goals[index].nextIterationAt = nil
        goals[index].updatedAt = Date()
        let goal = goals[index]
        Task { [weak self] in
            guard let self else { return }
            guard await self.persistImmediately() else {
                if let currentIndex = self.goals.firstIndex(where: { $0.id == id }),
                   self.goals[currentIndex] == goal {
                    self.goals[currentIndex] = previousGoal
                    if resumesCurrentIteration {
                        self.goalIdsResumingCurrentIteration.insert(id)
                    }
                }
                return
            }
            _ = self.startTask(
                prompt: Self.goalPrompt(goal),
                workspace: goal.workspace,
                existingThreadId: goal.threadId,
                goalId: goal.id,
                resumeCurrentTurn: resumesCurrentIteration,
                title: "\(goal.name) \(goal.iterationCount)/\(goal.maximumIterations)"
            )
        }
    }

    func cancelGoal(_ id: UUID) {
        guard let index = goals.firstIndex(where: { $0.id == id }) else { return }
        if let taskId = goalIdByTaskId.first(where: { $0.value == id })?.key {
            cancel(taskId: taskId)
        }
        goals[index].state = .cancelled
        goals[index].updatedAt = Date()
        sendGoalNotification(goals[index], outcome: .cancelled)
        schedulePersistence(immediate: true)
    }

    func confirmGoalComplete(_ id: UUID) {
        guard let index = goals.firstIndex(where: { $0.id == id }),
              goals[index].state == .waitingForConfirmation else { return }
        goals[index].state = .completed
        goals[index].lastFailure = nil
        goals[index].updatedAt = Date()
        sendGoalNotification(goals[index], outcome: .completed)
        schedulePersistence(immediate: true)
    }

    func deleteGoal(_ id: UUID) {
        guard let goal = goals.first(where: { $0.id == id }),
              goal.state.isTerminal else { return }
        goals.removeAll { $0.id == id }
        schedulePersistence(immediate: true)
    }

    func cancel(taskId: UUID) {
        guard let task = task(withId: taskId),
              let threadId = task.threadId,
              let turnId = task.turnId,
              task.state == .running
                || task.state == .waitingForApproval
                || task.state == .waitingForAnswer else { return }

        updateTask(taskId) {
            $0.activity = "Cancelling"
            $0.updatedAt = Date()
        }
        client.interrupt(threadId: threadId, turnId: turnId) {
            [weak self] result in
            guard case .failure(let error) = result else { return }
            Task { @MainActor [weak self] in
                guard let self,
                      let current = self.task(withId: taskId),
                      current.state == .running ||
                        current.state == .waitingForApproval ||
                        current.state == .waitingForAnswer else { return }
                self.failTask(taskId, message: error.localizedDescription)
            }
        }
    }

    func deleteTask(_ id: UUID) {
        guard let task = task(withId: id) else { return }
        guard !task.state.isTerminal else {
            removeTask(id)
            return
        }

        if task.state == .queued {
            removeTask(id)
            return
        }

        guard task.threadId != nil, task.turnId != nil else {
            errorMessage = "The task is still starting. Try deleting it again once it is running."
            return
        }
        taskIdsPendingDeletion.insert(id)
        cancel(taskId: id)
    }

    private func removeTask(_ id: UUID) {
        taskIdsPendingDeletion.remove(id)
        tasks.removeAll { $0.id == id }
        deckSnapshotFingerprints.removeValue(forKey: id)
        deckInteractionFingerprints.removeValue(forKey: id)
        loopIdByTaskId.removeValue(forKey: id)
        goalIdByTaskId.removeValue(forKey: id)
        automationDocument.notificationAcknowledgements.removeAll {
            $0.taskId == id
        }
        schedulePersistence(immediate: true)
    }

    func decideApproval(
        taskId: UUID,
        decision: CodexApprovalDecision
    ) {
        guard let task = task(withId: taskId),
              let approval = task.pendingApproval else { return }
        guard client.respond(to: approval, decision: decision) else {
            errorMessage = "Could not send the approval decision to Codex."
            return
        }
        deckRequestTokens.removeValue(forKey: approval.id)
        updateTask(taskId) {
            $0.pendingApproval = nil
            $0.state = decision == .cancel ? .cancelled : .running
            $0.activity = decision == .accept
                ? "Approval accepted"
                : "Approval declined"
            $0.updatedAt = Date()
        }
        updateGoalForTask(
            taskId,
            state: decision == .cancel ? .cancelled : .running
        )
    }

    func answerQuestions(
        taskId: UUID,
        answers: [String: String]
    ) {
        guard let task = task(withId: taskId),
              let request = task.pendingQuestion else { return }
        guard client.answer(
            request: request,
            answers: answers.mapValues { [$0] }
        ) else {
            errorMessage = "Could not send the answer to Codex."
            return
        }
        forgetRequestTokens(for: task)
        updateTask(taskId) {
            $0.pendingQuestion = nil
            $0.state = .running
            $0.activity = "Answer sent"
            $0.updatedAt = Date()
        }
        updateGoalForTask(taskId, state: .running)
    }

    func retryConnection() {
        client.stop()
        client.start()
    }

    func dismissError() {
        errorMessage = nil
    }

    func attachDeckSender(
        _ sender: @escaping (DeckMessageType, Data) -> Void
    ) {
        deckSender = sender
    }

    func syncDeck() {
        for task in tasks.prefix(9).reversed() {
            sendSnapshot(task, force: true)
            deckInteractionFingerprints.removeValue(forKey: task.id)
            sendInteraction(task)
        }
        desktopDeckFingerprints.removeAll()
        syncDesktopDeck(force: true)
        syncUsageSnapshot()
        syncAutomationSnapshots()
        if let pendingVoiceResult {
            deckSender?(
                .voiceResult,
                DeckVoicePayload.result(
                    sessionId: pendingVoiceResult.sessionId,
                    kind: pendingVoiceResult.kind,
                    transcript: pendingVoiceResult.transcript
                )
            )
        }
        resendLatestUnacknowledgedNotification()
    }

    private func syncAutomationSnapshots() {
        deckSender?(
            .loopSnapshot,
            DeckAutomationPayload.loopSnapshot(loops)
        )
        deckSender?(
            .goalSnapshot,
            DeckAutomationPayload.goalSnapshot(goals)
        )
    }

    private func syncUsageSnapshot() {
        deckSender?(
            .usageSnapshot,
            DeckUsagePayload.snapshot(rateLimits)
        )
    }

    private func handleDesktopTasks(_ snapshot: [CodexDesktopTask]) {
        // Tasks created through this companion are already represented by the
        // authoritative `tasks` collection. Exclude their thread ids here so
        // they do not appear twice when the local Codex catalog is scanned.
        let companionThreadIds = Set(tasks.compactMap(\.threadId))
        let desktopSnapshot = snapshot.filter {
            !companionThreadIds.contains($0.threadId)
        }
        let previousStates = desktopTaskStates
        desktopTasks = desktopSnapshot
        desktopTaskStates = Dictionary(
            uniqueKeysWithValues: desktopSnapshot.map { ($0.threadId, $0.state) }
        )
        for task in desktopSnapshot where task.state == .completed {
            guard previousStates[task.threadId] == .running else { continue }
            deckSender?(
                .notification,
                DeckAgentPayload.notification(
                    id: Self.deckId(for: task.threadId),
                    outcome: .completed,
                    title: task.title,
                    recap: task.recap ?? task.activity
                )
            )
        }
        syncDesktopDeck()
    }

    private func syncDesktopDeck(force: Bool = false) {
        for task in desktopTasks.reversed() {
            let fingerprint = [
                task.state.rawValue.description,
                task.title,
                task.activity,
                task.recap ?? ""
            ].joined(separator: "\u{1F}")
            guard force || desktopDeckFingerprints[task.threadId] != fingerprint else {
                continue
            }
            desktopDeckFingerprints[task.threadId] = fingerprint
            deckSender?(
                .taskSnapshot,
                DeckAgentPayload.taskSnapshot(
                    id: Self.deckId(for: task.threadId),
                    state: task.state,
                    elapsedSeconds: task.elapsedSeconds,
                    title: task.title,
                    activity: task.activity,
                    recap: task.recap
                )
            )
        }
    }

    func handleDeckFrame(_ frame: DeckFrame) {
        switch frame.type {
        case .taskCancel:
            guard let id = DeckAgentPayload.taskId(from: frame.payload) else {
                return
            }
            if let task = tasks.first(where: { Self.deckId(for: $0.id) == id }) {
                cancel(taskId: task.id)
            } else if desktopTasks.contains(where: { Self.deckId(for: $0.threadId) == id }) {
                errorMessage = "Desktop Codex task status is read-only on the deck."
            }
        case .audioBegin:
            guard let sessionId = DeckAudioPayload.sessionId(
                fromBegin: frame.payload
            ) else { return }
            activeVoiceSessionId = sessionId
            pendingVoiceResult = nil
            voiceCaptureTarget = voiceTargetForCurrentTasks()
            speechTranscriber.begin()
        case .audioChunk:
            speechTranscriber.appendPCM16Mono(frame.payload)
        case .audioEnd:
            speechTranscriber.finish()
        case .loopAction:
            guard let decoded = DeckAutomationPayload.loopAction(
                from: frame.payload
            ), let loop = loops.first(where: {
                Self.deckId(for: $0.id) == decoded.id
            }) else { return }
            switch decoded.action {
            case 0:
                setLoopEnabled(loop.id, enabled: !loop.enabled)
            case 1:
                runLoopNow(loop.id)
            default:
                break
            }
        case .voiceAction:
            guard let decoded = DeckVoicePayload.action(from: frame.payload),
                  let pending = pendingVoiceResult,
                  pending.sessionId == decoded.sessionId else { return }
            switch decoded.action {
            case .send:
                dispatchVoiceTranscript(pending)
            case .cancel:
                pendingVoiceResult = nil
                activeVoiceSessionId = nil
                voiceCaptureTarget = .newTask
                speechTranscriber.cancel()
            }
        case .approvalDecision:
            guard let decoded = DeckAgentPayload.approvalDecision(
                from: frame.payload
            ), let task = tasks.first(where: {
                Self.deckId(for: $0.id) == decoded.taskId
            }), let request = task.pendingApproval,
            requestToken(for: request.id) == decoded.requestId else { return }
            decideApproval(taskId: task.id, decision: decoded.decision)
        case .questionAnswer:
            guard let decoded = DeckAgentPayload.questionAnswer(
                from: frame.payload
            ), let task = tasks.first(where: {
                Self.deckId(for: $0.id) == decoded.taskId
            }), let request = task.pendingQuestion,
            requestToken(for: request.id) == decoded.requestId,
            request.questions.count == 1,
            let question = request.questions.first,
            requestToken(for: question.id) == decoded.questionId,
            question.options.indices.contains(decoded.optionIndex) else { return }
            answerQuestions(
                taskId: task.id,
                answers: [question.id: question.options[decoded.optionIndex].label]
            )
        case .notificationAcknowledgement:
            guard let deckId = DeckAgentPayload.acknowledgedTaskId(
                from: frame.payload
            ) else { return }
            acknowledgeNotification(deckId: deckId)
        case .error:
            guard let error = DeckAudioPayload.error(from: frame.payload),
                  error.sessionId == activeVoiceSessionId else { return }
            speechTranscriber.cancel()
            switch error.code {
            case .overrun:
                sendVoiceError(
                    sessionId: error.sessionId,
                    message: "Audio buffer overrun. Retry the recording."
                )
            }
        default:
            break
        }
    }

    private func voiceTargetForCurrentTasks() -> VoiceCaptureTarget {
        let candidates = tasks.compactMap { task -> VoiceCaptureTarget? in
            guard let request = task.pendingQuestion,
                  request.questions.count == 1,
                  let question = request.questions.first,
                  !question.isSecret,
                  question.options.isEmpty || question.isOther else { return nil }
            return .question(
                taskId: task.id,
                requestId: requestToken(for: request.id),
                questionId: question.id
            )
        }
        if candidates.count == 1 { return candidates[0] }
        return tasks.contains(where: { $0.pendingQuestion != nil })
            ? .draft
            : .newTask
    }

    private func handleSpeechState(_ state: LocalSpeechState) {
        guard let sessionId = activeVoiceSessionId else { return }
        switch state {
        case .completed:
            let transcript = speechTranscriber.transcript.trimmingCharacters(
                in: .whitespacesAndNewlines
            )
            guard !transcript.isEmpty else {
                sendVoiceError(sessionId: sessionId, message: "No speech recognized")
                return
            }
            let pending = PendingVoiceResult(
                sessionId: sessionId,
                target: voiceCaptureTarget,
                kind: voiceResultKind(for: voiceCaptureTarget),
                transcript: transcript
            )
            pendingVoiceResult = pending
            deckSender?(
                .voiceResult,
                DeckVoicePayload.result(
                    sessionId: sessionId,
                    kind: pending.kind,
                    transcript: transcript
                )
            )
        case .unavailable(let message):
            sendVoiceError(sessionId: sessionId, message: message)
        case .checking, .ready, .transcribing, .finishing:
            break
        }
    }

    private func sendVoiceError(sessionId: UInt32, message: String) {
        pendingVoiceResult = PendingVoiceResult(
            sessionId: sessionId,
            target: .draft,
            kind: .error,
            transcript: message
        )
        deckSender?(
            .voiceResult,
            DeckVoicePayload.result(
                sessionId: sessionId,
                kind: .error,
                transcript: message
            )
        )
    }

    private func voiceResultKind(
        for target: VoiceCaptureTarget
    ) -> DeckVoiceResultKind {
        switch target {
        case .newTask: return .newTask
        case .question: return .questionAnswer
        case .draft: return .draft
        }
    }

    private func dispatchVoiceTranscript(_ pending: PendingVoiceResult) {
        let transcript = pending.transcript
        defer {
            pendingVoiceResult = nil
            activeVoiceSessionId = nil
            voiceCaptureTarget = .newTask
            speechTranscriber.cancel()
        }
        switch pending.target {
        case .newTask:
            guard case .ready = connectionState,
                  persistenceReady,
                  let workspace = canonicalWorkspacePath(workspacePath) else {
                prompt = transcript
                errorMessage = "Voice transcript is ready, but Codex or the workspace is unavailable."
                return
            }
            _ = startTask(prompt: transcript, workspace: workspace)
        case .question(let taskId, let requestId, let questionId):
            guard let task = task(withId: taskId),
                  let request = task.pendingQuestion,
                  requestToken(for: request.id) == requestId,
                  request.questions.count == 1,
                  request.questions.first?.id == questionId else {
                prompt = transcript
                errorMessage = "The original question changed; the voice answer was kept as a draft."
                return
            }
            answerQuestions(taskId: taskId, answers: [questionId: transcript])
        case .draft:
            prompt = transcript
            errorMessage = "Several or non-voice-safe questions are pending; the transcript was kept as a draft."
        }
    }

    private func handleThreadStart(
        _ result: CodexAppServerClient.ObjectResult,
        taskId: UUID
    ) {
        let resumeCurrentTurn = taskIdsResumingCurrentTurn.remove(taskId) != nil
        switch result {
        case .success(let response):
            guard let threadId = response.object("thread")?.string("id") else {
                failTask(taskId, message: "Codex did not return a thread id.")
                return
            }
            guard let task = task(withId: taskId) else { return }
            updateTask(taskId) {
                $0.threadId = threadId
                $0.activity = "Submitting task"
                $0.updatedAt = Date()
            }
            if let goalId = goalIdByTaskId[taskId],
               let goalIndex = goals.firstIndex(where: { $0.id == goalId }) {
                goals[goalIndex].threadId = threadId
                goals[goalIndex].updatedAt = Date()
                schedulePersistence(immediate: true)
            }
            if resumeCurrentTurn {
                let thread = response.object("thread")
                let isActive = thread?.object("status")?.string("type") == "active"
                let activeTurn = thread?.array("turns")?.last?.objectValue
                if isActive,
                   activeTurn?.string("status") == "inProgress",
                   let turnId = activeTurn?.string("id") {
                    updateTask(taskId) {
                        $0.turnId = turnId
                        $0.state = .running
                        $0.activity = "Rejoined running Goal turn"
                        $0.updatedAt = Date()
                    }
                    return
                }
                if let turn = activeTurn,
                   let turnId = turn.string("id") {
                    switch turn.string("status") {
                    case "completed":
                        updateTask(taskId) {
                            $0.turnId = turnId
                            $0.state = .completed
                            $0.activity = "Completed before companion resumed"
                            $0.recap = "The saved Goal turn completed; running its acceptance check."
                            $0.updatedAt = Date()
                        }
                        return
                    case "failed":
                        failTask(taskId, message: "Saved Goal turn failed before resume.")
                        return
                    case "interrupted":
                        updateTask(taskId) {
                            $0.turnId = turnId
                            $0.state = .cancelled
                            $0.activity = "Saved Goal turn was interrupted"
                            $0.updatedAt = Date()
                        }
                        return
                    default:
                        break
                    }
                }
            }
            client.startTurn(threadId: threadId, prompt: task.prompt) {
                [weak self] result in
                Task { @MainActor [weak self] in
                    self?.handleTurnStart(result, taskId: taskId)
                }
            }

        case .failure(let error):
            failTask(taskId, message: error.localizedDescription)
        }
    }

    private func handleTurnStart(
        _ result: CodexAppServerClient.ObjectResult,
        taskId: UUID
    ) {
        switch result {
        case .success(let response):
            guard let turnId = response.object("turn")?.string("id") else {
                failTask(taskId, message: "Codex did not return a turn id.")
                return
            }
            updateTask(taskId) {
                $0.turnId = turnId
                $0.state = .running
                $0.activity = "Working"
                $0.updatedAt = Date()
            }
        case .failure(let error):
            failTask(taskId, message: error.localizedDescription)
        }
    }

    private func handle(_ event: CodexAppServerEvent) {
        switch event {
        case .connectionChanged(let state):
            connectionState = state
            if case .ready = state {
                Task { [weak self] in
                    await self?.runDueLoops()
                    self?.resumePersistedGoalsIfNeeded()
                }
            } else if case .failed(let message) = state {
                let activeIds = tasks.filter {
                    !$0.state.isTerminal
                }.map(\.id)
                for taskId in activeIds {
                    failTask(taskId, message: "Codex disconnected: \(message)")
                }
            }

        case .rateLimitsUpdated(let snapshot, let authoritative):
            if authoritative || rateLimits == nil {
                rateLimits = snapshot
            } else {
                rateLimits = rateLimits?.merged(with: snapshot)
            }
            syncUsageSnapshot()

        case .turnStarted(let threadId, let turnId):
            updateTask(threadId: threadId) {
                $0.turnId = turnId
                $0.state = .running
                $0.activity = "Working"
                $0.updatedAt = Date()
            }

        case .turnCompleted(let threadId, _, let status, let error):
            if let task = tasks.first(where: { $0.threadId == threadId }) {
                forgetRequestTokens(for: task)
            }
            updateTask(threadId: threadId) {
                switch status {
                case "completed":
                    $0.state = .completed
                    $0.activity = "Completed"
                    $0.recap = Self.recap(from: $0.responseText)
                case "interrupted":
                    $0.state = .cancelled
                    $0.activity = "Cancelled"
                default:
                    $0.state = .failed
                    $0.activity = error ?? "Codex task failed"
                }
                $0.pendingApproval = nil
                $0.pendingQuestion = nil
                $0.updatedAt = Date()
            }

        case .itemStarted(let update):
            updateTask(threadId: update.threadId) {
                $0.activity = update.activity
                $0.updatedAt = Date()
            }

        case .itemCompleted(let update):
            updateTask(threadId: update.threadId) {
                if update.type == "agentMessage", let text = update.text {
                    $0.responseText = text
                }
                $0.updatedAt = Date()
            }

        case .agentMessageDelta(let threadId, _, _, let delta):
            updateTask(threadId: threadId) {
                $0.responseText.append(delta)
                if $0.responseText.count > 20_000 {
                    $0.responseText = String($0.responseText.suffix(20_000))
                }
                $0.activity = "Writing response"
                $0.updatedAt = Date()
            }

        case .approvalRequested(let request):
            updateTask(threadId: request.threadId) {
                $0.pendingApproval = request
                $0.state = .waitingForApproval
                $0.activity = request.summary
                $0.updatedAt = Date()
            }

        case .questionRequested(let request):
            updateTask(threadId: request.threadId) {
                $0.pendingQuestion = request
                $0.state = .waitingForAnswer
                $0.activity = request.questions.first?.prompt ?? "Answer needed"
                $0.updatedAt = Date()
            }
        }
    }

    private func task(withId id: UUID) -> AgentTask? {
        tasks.first { $0.id == id }
    }

    private func updateTask(
        _ id: UUID,
        update: (inout AgentTask) -> Void
    ) {
        guard let index = tasks.firstIndex(where: { $0.id == id }) else { return }
        let previousState = tasks[index].state
        update(&tasks[index])
        taskDidChange(at: index, previousState: previousState)
    }

    private func updateTask(
        threadId: String,
        update: (inout AgentTask) -> Void
    ) {
        guard let index = tasks.firstIndex(where: { $0.threadId == threadId }) else {
            return
        }
        let previousState = tasks[index].state
        update(&tasks[index])
        taskDidChange(at: index, previousState: previousState)
    }

    private func taskDidChange(at index: Int, previousState: AgentTaskState) {
        let task = tasks[index]
        let isGoalTask = goalIdByTaskId[task.id] != nil
        sendSnapshot(task)
        // The changed companion task was already sent above. Keep desktop
        // snapshots fingerprint-gated to avoid redundant deck redraws.
        syncDesktopDeck()
        sendInteraction(task)
        mirrorGoalState(for: task)
        if previousState != task.state && task.state.isTerminal {
            recordLoopCompletion(task)
            recordGoalCompletion(task)
        }
        let shouldDelete = task.state.isTerminal &&
            taskIdsPendingDeletion.remove(task.id) != nil
        if shouldDelete {
            removeTask(task.id)
            return
        }
        if previousState != task.state && task.state.isTerminal && !isGoalTask {
            prepareNotification(for: task.id)
        }
        schedulePersistence(immediate: task.state.isTerminal)
        if previousState != task.state && task.state.isTerminal && !isGoalTask {
            deckSender?(
                .notification,
                DeckAgentPayload.notification(
                    id: Self.deckId(for: task.id),
                    outcome: task.state.deckState,
                    title: task.title,
                    recap: task.recap ?? task.activity
                )
            )
        }
    }

    private func sendSnapshot(_ task: AgentTask, force: Bool = false) {
        let fingerprint = [
            task.state.rawValue,
            task.activity,
            task.recap ?? ""
        ].joined(separator: "\u{1F}")
        guard force || deckSnapshotFingerprints[task.id] != fingerprint else {
            return
        }
        deckSnapshotFingerprints[task.id] = fingerprint
        let elapsedEnd = task.state.isTerminal ? task.updatedAt : Date()
        let elapsed = UInt32(min(
            max(elapsedEnd.timeIntervalSince(task.createdAt), 0),
            Double(UInt32.max)
        ))
        deckSender?(
            .taskSnapshot,
            DeckAgentPayload.taskSnapshot(
                id: Self.deckId(for: task.id),
                state: task.state.deckState,
                elapsedSeconds: elapsed,
                title: task.title,
                activity: task.activity,
                recap: task.recap
            )
        )
    }

    private func sendInteraction(_ task: AgentTask) {
        if task.state == .waitingForApproval,
           let approval = task.pendingApproval,
           Self.isDeckSafeApproval(approval, workspace: task.workspace) {
            let fingerprint = "approval:\(approval.id)"
            guard deckInteractionFingerprints[task.id] != fingerprint else { return }
            deckInteractionFingerprints[task.id] = fingerprint
            deckSender?(
                .approval,
                DeckAgentPayload.approval(
                    taskId: Self.deckId(for: task.id),
                    requestId: requestToken(for: approval.id),
                    kind: approval.kind,
                    summary: approval.summary,
                    detail: approval.detail
                )
            )
            return
        }
        if task.state == .waitingForAnswer,
           let request = task.pendingQuestion,
           request.questions.count == 1,
           let question = request.questions.first,
           !question.isSecret,
           !question.isOther,
           let payload = DeckAgentPayload.question(
               taskId: Self.deckId(for: task.id),
               requestId: requestToken(for: request.id),
               questionId: requestToken(for: question.id),
               prompt: question.prompt,
               options: question.options
           ) {
            let fingerprint = "question:\(request.id):\(question.id)"
            guard deckInteractionFingerprints[task.id] != fingerprint else { return }
            deckInteractionFingerprints[task.id] = fingerprint
            deckSender?(.question, payload)
            return
        }
        deckInteractionFingerprints.removeValue(forKey: task.id)
    }

    private static func deckId(for id: UUID) -> UInt32 {
        var hash: UInt32 = 2_166_136_261
        for byte in id.uuidString.utf8 {
            hash ^= UInt32(byte)
            hash &*= 16_777_619
        }
        return hash
    }

    private static func deckId(for threadId: String) -> UInt32 {
        var hash: UInt32 = 0xC0DE5001
        for byte in threadId.utf8 {
            hash ^= UInt32(byte)
            hash &*= 16_777_619
        }
        return hash
    }

    private func requestToken(for requestId: String) -> UInt32 {
        if let existing = deckRequestTokens[requestId] {
            return existing
        }
        var token = nextDeckRequestToken
        nextDeckRequestToken &+= 1
        if token == 0 {
            token = nextDeckRequestToken
            nextDeckRequestToken &+= 1
        }
        deckRequestTokens[requestId] = token
        return token
    }

    private func forgetRequestTokens(for task: AgentTask) {
        if let approval = task.pendingApproval {
            deckRequestTokens.removeValue(forKey: approval.id)
        }
        if let request = task.pendingQuestion {
            deckRequestTokens.removeValue(forKey: request.id)
            for question in request.questions {
                deckRequestTokens.removeValue(forKey: question.id)
            }
        }
    }

    private static func isDeckSafeApproval(
        _ approval: CodexApprovalRequest,
        workspace: String
    ) -> Bool {
        guard approval.kind == .command,
              approval.allowsAccept,
              !approval.requestsNetworkAccess,
              !approval.requestsAdditionalPermissions,
              approval.summary.utf8.count <= 63,
              approval.detail.utf8.count <= 95,
              let workingDirectory = approval.workingDirectory else {
            return false
        }
        let canonicalWorkspace = URL(fileURLWithPath: workspace)
            .standardizedFileURL.resolvingSymlinksInPath().path
        let canonicalWorkingDirectory = URL(fileURLWithPath: workingDirectory)
            .standardizedFileURL.resolvingSymlinksInPath().path
        guard canonicalWorkingDirectory == canonicalWorkspace ||
                canonicalWorkingDirectory.hasPrefix(canonicalWorkspace + "/") else {
            return false
        }
        let command = approval.detail.trimmingCharacters(
            in: .whitespacesAndNewlines
        ).lowercased()
        let separators = [";", "&&", "||", "|", "`", "$(", ">", "<"]
        guard !separators.contains(where: command.contains) else { return false }
        let safePrefixes = [
            "git status", "git diff", "git log", "git show",
            "ls", "pwd", "rg ",
            "swift test", "swift build",
            "npm test", "npm run build",
            "pnpm test", "pnpm run build",
            "cargo test", "cargo check",
            "arduino-cli compile"
        ]
        return safePrefixes.contains(where: command.hasPrefix)
    }

    private func loadPersistedState() {
        Task { [weak self, automationStore] in
            guard let self else { return }
            do {
                automationDocument = try await automationStore.load()
                tasks = automationDocument.tasks
                    .sorted { $0.updatedAt > $1.updatedAt }
                    .map(Self.restoreTask)
                loops = automationDocument.loops
                goals = automationDocument.goals
                for index in goals.indices where goals[index].state.requiresResume {
                    goalIdsResumingCurrentIteration.insert(goals[index].id)
                    goals[index].state = .ready
                    goals[index].lastFailure = goals[index].lastFailure ??
                        "Companion restarted; resuming the saved Codex thread."
                    goals[index].updatedAt = Date()
                }
                persistenceReady = true
                syncDeck()
                if automationDocument.tasks.contains(where: {
                    !$0.state.isTerminal
                }) {
                    schedulePersistence(immediate: true)
                }
                startScheduler()
                resumePersistedGoalsIfNeeded()
            } catch {
                persistenceReady = true
                errorMessage = "Could not load Agent Harness data: " +
                    error.localizedDescription
            }
        }
    }

    private func schedulePersistence(immediate: Bool = false) {
        guard persistenceReady else { return }
        syncAutomationSnapshots()
        automationDocument.tasks = tasks.prefix(100).map(Self.persistedTask)
        automationDocument.loops = loops
        automationDocument.goals = goals
        let document = automationDocument
        let revision = allocatePersistenceRevision()
        persistenceTask?.cancel()
        persistenceTask = Task { [weak self, automationStore] in
            if !immediate {
                try? await Task.sleep(for: .milliseconds(300))
            }
            guard !Task.isCancelled else { return }
            do {
                try await automationStore.save(document, revision: revision)
            } catch {
                guard !Task.isCancelled else { return }
                self?.errorMessage = "Could not save Agent Harness data: " +
                    error.localizedDescription
            }
        }
    }

    private static func persistedTask(_ task: AgentTask) -> PersistedAgentTask {
        PersistedAgentTask(
            id: task.id,
            title: task.title,
            prompt: task.prompt,
            workspace: task.workspace,
            createdAt: task.createdAt,
            updatedAt: task.updatedAt,
            threadId: task.threadId,
            turnId: task.turnId,
            state: task.state,
            activity: task.activity,
            responseText: task.responseText,
            recap: task.recap
        )
    }

    private static func restoreTask(_ task: PersistedAgentTask) -> AgentTask {
        let wasActive = !task.state.isTerminal
        return AgentTask(
            id: task.id,
            title: task.title,
            prompt: task.prompt,
            workspace: task.workspace,
            createdAt: task.createdAt,
            updatedAt: wasActive ? Date() : task.updatedAt,
            threadId: task.threadId,
            turnId: task.turnId,
            state: wasActive ? .failed : task.state,
            activity: wasActive
                ? "Stopped when the companion restarted"
                : task.activity,
            responseText: task.responseText,
            recap: wasActive
                ? task.recap ?? "The task can be restarted from its saved workspace."
                : task.recap,
            pendingApproval: nil,
            pendingQuestion: nil
        )
    }

    private func startTask(
        prompt: String,
        workspace: String,
        existingThreadId: String? = nil,
        goalId: UUID? = nil,
        resumeCurrentTurn: Bool = false,
        title: String? = nil
    ) -> UUID {
        let taskId = UUID()
        let now = Date()
        tasks.insert(
            AgentTask(
                id: taskId,
                title: title.map { Self.title(for: $0) } ?? Self.title(for: prompt),
                prompt: prompt,
                workspace: workspace,
                createdAt: now,
                updatedAt: now,
                state: .queued,
                activity: "Starting Codex",
                responseText: ""
            ),
            at: 0
        )
        if let task = tasks.first {
            sendSnapshot(task)
        }
        schedulePersistence()
        if let goalId {
            goalIdByTaskId[taskId] = goalId
        }
        if resumeCurrentTurn {
            taskIdsResumingCurrentTurn.insert(taskId)
        }
        let completion: CodexAppServerClient.ResponseHandler = { [weak self] result in
            Task { @MainActor [weak self] in
                self?.handleThreadStart(result, taskId: taskId)
            }
        }
        if let existingThreadId {
            client.resumeThread(
                threadId: existingThreadId,
                workspace: workspace,
                completion: completion
            )
        } else {
            client.startThread(workspace: workspace, completion: completion)
        }
        return taskId
    }

    private func startScheduler() {
        guard schedulerTask == nil else { return }
        schedulerTask = Task { [weak self] in
            while !Task.isCancelled {
                await self?.runDueLoops()
                self?.runReadyGoals()
                self?.enforceGoalDeadlines()
                try? await Task.sleep(for: .seconds(15))
            }
        }
    }

    private func runDueLoops(now: Date = Date()) async {
        guard persistenceReady, case .ready = connectionState else { return }
        let dueIds = loops.compactMap { loop -> UUID? in
            guard loop.enabled, let nextRun = loop.nextRun, nextRun <= now else {
                return nil
            }
            return loop.id
        }

        for loopId in dueIds {
            guard let index = loops.firstIndex(where: { $0.id == loopId }),
                  let scheduledDate = loops[index].nextRun else { continue }
            if loops[index].missedRunPolicy == .skip,
               now.timeIntervalSince(scheduledDate) > 60 {
                loops[index].nextRun = LoopScheduleCalculator.nextDateAfterMissedRun(
                    scheduledDate: scheduledDate,
                    now: now,
                    schedule: loops[index].schedule
                )
                if case .once = loops[index].schedule {
                    loops[index].enabled = false
                }
                schedulePersistence(immediate: true)
                continue
            }
            if !loops[index].allowOverlap,
               loopIdByTaskId.contains(where: { $0.value == loopId }) {
                loops[index].nextRun = LoopScheduleCalculator.nextDateAfterMissedRun(
                    scheduledDate: scheduledDate,
                    now: now,
                    schedule: loops[index].schedule
                )
                schedulePersistence(immediate: true)
                continue
            }

            let executionId = Self.loopExecutionId(
                loopId: loopId,
                scheduledDate: scheduledDate
            )
            if loops[index].lastExecutionID == executionId {
                loops[index].nextRun = LoopScheduleCalculator.nextDateAfterMissedRun(
                    scheduledDate: scheduledDate,
                    now: now,
                    schedule: loops[index].schedule
                )
                schedulePersistence(immediate: true)
                continue
            }

            let loop = loops[index]
            loops[index].lastExecutionID = executionId
            loops[index].lastRun = now
            loops[index].nextRun = LoopScheduleCalculator.nextDateAfterMissedRun(
                scheduledDate: scheduledDate,
                now: now,
                schedule: loop.schedule
            )
            if case .once = loop.schedule {
                loops[index].enabled = false
            }

            guard await persistImmediately() else {
                if let currentIndex = loops.firstIndex(where: { $0.id == loopId }),
                   loops[currentIndex].lastExecutionID == executionId {
                    loops[currentIndex] = loop
                }
                return
            }
            let taskId = startTask(prompt: loop.prompt, workspace: loop.workspace)
            loopIdByTaskId[taskId] = loopId
        }
    }

    private func persistImmediately() async -> Bool {
        syncAutomationSnapshots()
        automationDocument.tasks = tasks.prefix(100).map(Self.persistedTask)
        automationDocument.loops = loops
        automationDocument.goals = goals
        let revision = allocatePersistenceRevision()
        do {
            try await automationStore.save(
                automationDocument,
                revision: revision
            )
            return true
        } catch {
            errorMessage = "Could not save Agent Harness data: " +
                error.localizedDescription
            return false
        }
    }

    private func allocatePersistenceRevision() -> UInt64 {
        let revision = nextPersistenceRevision
        nextPersistenceRevision &+= 1
        if nextPersistenceRevision == 0 {
            nextPersistenceRevision = 1
        }
        return revision
    }

    private func recordLoopCompletion(_ task: AgentTask) {
        guard let loopId = loopIdByTaskId.removeValue(forKey: task.id),
              let index = loops.firstIndex(where: { $0.id == loopId }) else {
            return
        }
        if task.state == .completed {
            loops[index].consecutiveFailures = 0
        } else {
            loops[index].consecutiveFailures += 1
            if loops[index].consecutiveFailures >= 3 {
                loops[index].enabled = false
            }
        }
    }

    private func mirrorGoalState(for task: AgentTask) {
        guard let goalId = goalIdByTaskId[task.id],
              let index = goals.firstIndex(where: { $0.id == goalId }),
              !goals[index].state.isTerminal else { return }
        switch task.state {
        case .waitingForApproval:
            goals[index].state = .waitingForApproval
        case .waitingForAnswer:
            goals[index].state = .waitingForAnswer
        case .queued, .running:
            goals[index].state = .running
        case .completed, .failed, .cancelled:
            return
        }
        goals[index].updatedAt = Date()
    }

    private func updateGoalForTask(_ taskId: UUID, state: GoalRunState) {
        guard let goalId = goalIdByTaskId[taskId],
              let index = goals.firstIndex(where: { $0.id == goalId }),
              !goals[index].state.isTerminal else { return }
        goals[index].state = state
        goals[index].updatedAt = Date()
        if state == .cancelled {
            sendGoalNotification(goals[index], outcome: .cancelled)
        }
        schedulePersistence(immediate: true)
    }

    private func recordGoalCompletion(_ task: AgentTask) {
        guard let goalId = goalIdByTaskId.removeValue(forKey: task.id),
              let index = goals.firstIndex(where: { $0.id == goalId }),
              !goals[index].state.isTerminal else { return }
        goals[index].threadId = task.threadId ?? goals[index].threadId
        goals[index].updatedAt = Date()
        if task.state == .completed && Date() >= goals[index].deadline {
            stopGoal(at: index, message: "Deadline reached")
            return
        }

        switch task.state {
        case .cancelled:
            goals[index].state = .cancelled
            sendGoalNotification(goals[index], outcome: .cancelled)
            schedulePersistence(immediate: true)
        case .failed:
            goals[index].state = .failed
            goals[index].lastFailure = task.activity
            sendGoalNotification(goals[index], outcome: .failed)
            schedulePersistence(immediate: true)
        case .completed:
            guard let command = goals[index].verificationCommand else {
                goals[index].state = .waitingForConfirmation
                goals[index].lastFailure = nil
                sendGoalNotification(
                    goals[index],
                    outcome: .waitingForAnswer,
                    recap: "Confirm Goal completion on the Mac."
                )
                schedulePersistence(immediate: true)
                return
            }
            goals[index].state = .running
            schedulePersistence(immediate: true)
            let workspace = goals[index].workspace
            Task { [weak self, goalVerifier] in
                do {
                    let result = try await goalVerifier.run(
                        command: command,
                        workspace: workspace
                    )
                    self?.handleGoalVerification(result, goalId: goalId)
                } catch {
                    self?.handleGoalVerificationFailure(
                        error.localizedDescription,
                        goalId: goalId,
                        mayRetry: false
                    )
                }
            }
        case .queued, .running, .waitingForApproval, .waitingForAnswer:
            break
        }
    }

    private func handleGoalVerification(
        _ result: GoalVerificationResult,
        goalId: UUID
    ) {
        guard let index = goals.firstIndex(where: { $0.id == goalId }),
              !goals[index].state.isTerminal else { return }
        if Date() >= goals[index].deadline {
            stopGoal(at: index, message: "Deadline reached")
            return
        }
        if result.passed {
            goals[index].state = .completed
            goals[index].lastFailure = nil
            goals[index].repeatedFailureCount = 0
            goals[index].nextIterationAt = nil
            goals[index].updatedAt = Date()
            sendGoalNotification(goals[index], outcome: .completed)
            schedulePersistence(immediate: true)
            return
        }

        let message: String
        if result.timedOut {
            message = "Verification timed out after 120 seconds."
        } else {
            let detail = result.output.isEmpty ? "No output" : result.output
            message = "Verification exited \(result.exitCode): \(detail)"
        }
        handleGoalVerificationFailure(message, goalId: goalId, mayRetry: true)
    }

    private func handleGoalVerificationFailure(
        _ message: String,
        goalId: UUID,
        mayRetry: Bool
    ) {
        guard let index = goals.firstIndex(where: { $0.id == goalId }),
              !goals[index].state.isTerminal else { return }
        let boundedMessage = message.count <= 2_000
            ? message
            : String(message.prefix(1_997)) + "…"
        let repeated = goals[index].lastFailure == boundedMessage
            ? (goals[index].repeatedFailureCount ?? 0) + 1
            : 1
        goals[index].lastFailure = boundedMessage
        goals[index].repeatedFailureCount = repeated
        goals[index].updatedAt = Date()

        guard mayRetry else {
            goals[index].state = .failed
            sendGoalNotification(goals[index], outcome: .failed)
            schedulePersistence(immediate: true)
            return
        }
        if repeated >= 3 {
            stopGoal(at: index, message: "Same verification failure repeated 3 times")
        } else if Date() >= goals[index].deadline {
            stopGoal(at: index, message: "Deadline reached")
        } else if goals[index].iterationCount >= goals[index].maximumIterations {
            stopGoal(at: index, message: "Maximum iterations reached")
        } else {
            goals[index].state = .ready
            let exponent = min(max(goals[index].iterationCount - 1, 0), 5)
            goals[index].nextIterationAt = Date().addingTimeInterval(
                TimeInterval(1 << exponent)
            )
            schedulePersistence(immediate: true)
        }
    }

    private func stopGoal(at index: Int, message: String) {
        let wasStopped = goals[index].state == .stoppedByLimit
        goals[index].state = .stoppedByLimit
        let existing = goals[index].lastFailure
        goals[index].lastFailure = existing.map { message + ". " + $0 } ?? message
        goals[index].updatedAt = Date()
        if !wasStopped {
            sendGoalNotification(goals[index], outcome: .failed)
        }
        schedulePersistence(immediate: true)
    }

    private func sendGoalNotification(
        _ goal: AgentGoalDefinition,
        outcome: DeckTaskState,
        recap: String? = nil
    ) {
        let task = notificationTask(for: goal)
        if let task {
            prepareNotification(for: task.id)
        } else {
            // A Goal can be cancelled or stopped before its first Codex
            // thread exists. Keep its acknowledgement keyed by the Goal so
            // the overlay survives a companion restart as well.
            automationDocument.notificationAcknowledgements.removeAll {
                $0.taskId == goal.id
            }
        }
        deckSender?(
            .notification,
            DeckAgentPayload.notification(
                id: notificationDeckId(for: goal),
                outcome: outcome,
                title: goal.name,
                recap: recap ?? goal.lastFailure ?? "Goal \(goal.state.rawValue)"
            )
        )
    }

    private func notificationDeckId(for goal: AgentGoalDefinition) -> UInt32 {
        if let task = notificationTask(for: goal) {
            return Self.deckId(for: task.id)
        }
        return Self.deckId(for: goal.id)
    }

    private func notificationTask(for goal: AgentGoalDefinition) -> AgentTask? {
        guard let threadId = goal.threadId else { return nil }
        return tasks.first(where: { $0.threadId == threadId })
    }

    private func prepareNotification(for taskId: UUID) {
        let now = Date()
        let terminalIds = Set(tasks.filter(\.state.isTerminal).map(\.id))
        automationDocument.notificationAcknowledgements.removeAll {
            $0.taskId == taskId || !terminalIds.contains($0.taskId)
        }
        let acknowledged = Set(
            automationDocument.notificationAcknowledgements.map(\.taskId)
        )
        for id in terminalIds where id != taskId && !acknowledged.contains(id) {
            automationDocument.notificationAcknowledgements.append(
                NotificationAcknowledgement(taskId: id, acknowledgedAt: now)
            )
        }
    }

    private func acknowledgeNotification(deckId: UInt32) {
        let identifier: UUID
        if let task = tasks.first(where: { Self.deckId(for: $0.id) == deckId }) {
            identifier = task.id
        } else if let goal = goals.first(where: {
            Self.deckId(for: $0.id) == deckId
        }) {
            identifier = goal.id
        } else {
            return
        }
        automationDocument.notificationAcknowledgements.removeAll {
            $0.taskId == identifier
        }
        automationDocument.notificationAcknowledgements.append(
            NotificationAcknowledgement(taskId: identifier, acknowledgedAt: Date())
        )
        schedulePersistence(immediate: true)
    }

    private func resendLatestUnacknowledgedNotification() {
        let acknowledged = Set(
            automationDocument.notificationAcknowledgements.map(\.taskId)
        )
        if let task = tasks.first(where: {
            $0.state.isTerminal && !acknowledged.contains($0.id)
        }) {
            if let goal = goals.first(where: { $0.threadId == task.threadId }) {
                let outcome: DeckTaskState
                switch goal.state {
                case .completed: outcome = .completed
                case .cancelled: outcome = .cancelled
                case .waitingForApproval: outcome = .waitingForApproval
                case .waitingForAnswer, .waitingForConfirmation:
                    outcome = .waitingForAnswer
                case .ready, .running, .failed, .stoppedByLimit:
                    outcome = .failed
                }
                deckSender?(
                    .notification,
                    DeckAgentPayload.notification(
                        id: Self.deckId(for: task.id),
                        outcome: outcome,
                        title: goal.name,
                        recap: goal.lastFailure ?? "Goal \(goal.state.rawValue)"
                    )
                )
            } else {
                deckSender?(
                    .notification,
                    DeckAgentPayload.notification(
                        id: Self.deckId(for: task.id),
                        outcome: task.state.deckState,
                        title: task.title,
                        recap: task.recap ?? task.activity
                    )
                )
            }
            return
        }

        let goalStates: Set<GoalRunState> = [
            .waitingForConfirmation, .completed, .cancelled, .stoppedByLimit
        ]
        guard let goal = goals.first(where: {
            guard goalStates.contains($0.state) else { return false }
            let notificationID = notificationTask(for: $0)?.id ?? $0.id
            return !acknowledged.contains(notificationID)
        }) else { return }
        let outcome: DeckTaskState
        switch goal.state {
        case .completed: outcome = .completed
        case .cancelled: outcome = .cancelled
        case .waitingForConfirmation: outcome = .waitingForAnswer
        case .stoppedByLimit: outcome = .failed
        case .ready, .running, .waitingForApproval, .waitingForAnswer,
             .failed:
            return
        }
        deckSender?(
            .notification,
            DeckAgentPayload.notification(
                id: notificationDeckId(for: goal),
                outcome: outcome,
                title: goal.name,
                recap: goal.lastFailure ?? "Goal \(goal.state.rawValue)"
            )
        )
    }

    private func enforceGoalDeadlines(now: Date = Date()) {
        let expired = goals.filter {
            !$0.state.isTerminal &&
                $0.state != .waitingForConfirmation &&
                $0.deadline <= now
        }.map(\.id)
        for goalId in expired {
            if let taskId = goalIdByTaskId.first(where: { $0.value == goalId })?.key {
                cancel(taskId: taskId)
            }
            if let index = goals.firstIndex(where: { $0.id == goalId }) {
                stopGoal(at: index, message: "Deadline reached")
            }
        }
    }

    private func runReadyGoals(now: Date = Date()) {
        guard persistenceReady, case .ready = connectionState else { return }
        let readyIds = goals.filter {
            $0.state == .ready && ($0.nextIterationAt ?? .distantPast) <= now
        }.map(\.id)
        for goalId in readyIds {
            startGoal(goalId)
        }
    }

    private func resumePersistedGoalsIfNeeded() {
        guard persistenceReady, case .ready = connectionState,
              !didResumePersistedGoals else { return }
        didResumePersistedGoals = true
        let resumable = goals.filter { $0.state == .ready }.map(\.id)
        for goalId in resumable {
            startGoal(goalId)
        }
    }

    private static func goalPrompt(_ goal: AgentGoalDefinition) -> String {
        var sections = [
            "Persistent Goal: \(goal.name)",
            goal.objective,
            "This is bounded iteration \(goal.iterationCount) of " +
                "\(goal.maximumIterations). Work toward the objective, preserve " +
                "existing user changes, and report what you changed."
        ]
        if let failure = goal.lastFailure {
            sections.append(
                "The previous verification failed. Diagnose and address this exact " +
                    "failure:\n\(failure)"
            )
        }
        return sections.joined(separator: "\n\n")
    }

    private static func loopExecutionId(
        loopId: UUID,
        scheduledDate: Date
    ) -> String {
        loopId.uuidString + "@" + ISO8601DateFormatter().string(from: scheduledDate)
    }

    private func failTask(_ id: UUID, message: String) {
        if let task = task(withId: id) {
            forgetRequestTokens(for: task)
        }
        updateTask(id) {
            $0.state = .failed
            $0.activity = message
            $0.pendingApproval = nil
            $0.pendingQuestion = nil
            $0.updatedAt = Date()
        }
        errorMessage = message
    }

    private func canonicalWorkspacePath(_ path: String) -> String? {
        let canonical = URL(fileURLWithPath: path)
            .standardizedFileURL
            .resolvingSymlinksInPath()
        var isDirectory: ObjCBool = false
        guard canonical.path.hasPrefix("/"),
              FileManager.default.fileExists(
                  atPath: canonical.path,
                  isDirectory: &isDirectory
              ),
              isDirectory.boolValue else { return nil }
        return canonical.path
    }

    private func isValidWorkspace(_ path: String) -> Bool {
        canonicalWorkspacePath(path) != nil
    }

    private static func title(for prompt: String) -> String {
        let firstLine = prompt.split(whereSeparator: { $0.isNewline }).first
            .map(String.init) ?? prompt
        if firstLine.count <= 54 { return firstLine }
        return String(firstLine.prefix(51)) + "…"
    }

    private static func recap(from response: String) -> String? {
        let compact = response
            .split(whereSeparator: { $0.isWhitespace })
            .joined(separator: " ")
        guard !compact.isEmpty else { return nil }
        if compact.count <= 180 { return compact }
        return String(compact.prefix(177)) + "…"
    }
}

private extension AgentTaskState {
    var isTerminal: Bool {
        self == .completed || self == .failed || self == .cancelled
    }
}

private extension GoalRunState {
    var isTerminal: Bool {
        self == .completed || self == .cancelled || self == .stoppedByLimit
    }

    var requiresResume: Bool {
        self == .running || self == .waitingForApproval || self == .waitingForAnswer
    }
}
