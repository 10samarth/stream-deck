import AppKit
import SwiftUI

@MainActor
struct AgentHarnessView: View {
    @EnvironmentObject private var controller: AgentHarnessController

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            connectionCard
            LocalVoiceCaptureView(
                transcriber: controller.speechTranscriber,
                useTranscript: { controller.prompt = $0 }
            )
            taskComposer
            AgentLoopsView()
            AgentGoalsView()
            taskList
        }
        .alert(
            "Agent Harness",
            isPresented: Binding(
                get: { controller.errorMessage != nil },
                set: { if !$0 { controller.dismissError() } }
            )
        ) {
            Button("OK") { controller.dismissError() }
        } message: {
            Text(controller.errorMessage ?? "Unknown error")
        }
    }

    private var connectionCard: some View {
        AgentCard {
            HStack(spacing: 12) {
                Circle()
                    .fill(connectionColor)
                    .frame(width: 11, height: 11)
                VStack(alignment: .leading, spacing: 2) {
                    Text(connectionTitle)
                        .font(.headline)
                    Text(connectionDetail)
                        .font(.caption)
                        .foregroundStyle(.secondary)
                        .lineLimit(2)
                }
                Spacer()
                if case .starting = controller.connectionState {
                    ProgressView().controlSize(.small)
                } else if case .failed = controller.connectionState {
                    Button("Retry") { controller.retryConnection() }
                }
            }
        }
    }

    private var taskComposer: some View {
        AgentCard(title: "New Codex task", systemImage: "terminal") {
            HStack {
                TextField("Workspace directory", text: $controller.workspacePath)
                    .textFieldStyle(.roundedBorder)
                Button("Choose…") { chooseWorkspace() }
            }

            TextEditor(text: $controller.prompt)
                .font(.body)
                .frame(minHeight: 86, maxHeight: 130)
                .padding(6)
                .background(
                    RoundedRectangle(cornerRadius: 7)
                        .fill(Color(nsColor: .textBackgroundColor))
                )
                .overlay(
                    RoundedRectangle(cornerRadius: 7)
                        .stroke(Color.primary.opacity(0.12))
                )

            HStack {
                Text("Runs locally through Codex with workspace-write sandboxing.")
                    .font(.caption)
                    .foregroundStyle(.secondary)
                Spacer()
                Button("Run Task") { controller.submitTask() }
                    .buttonStyle(.borderedProminent)
                    .disabled(!controller.canSubmit)
            }
        }
    }

    private var taskList: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                Label("Tasks", systemImage: "list.bullet.rectangle")
                    .font(.headline)
                Spacer()
                if !controller.tasks.isEmpty {
                    Text("\(controller.tasks.count)")
                        .font(.caption.monospacedDigit())
                        .foregroundStyle(.secondary)
                }
            }

            if controller.tasks.isEmpty {
                AgentCard {
                    Text("Run a typed task to verify the Codex control path. Voice capture will reuse this same pipeline.")
                        .foregroundStyle(.secondary)
                        .frame(maxWidth: .infinity, alignment: .center)
                        .padding(.vertical, 18)
                }
            } else {
                ForEach(controller.tasks) { task in
                    AgentTaskCard(task: task)
                }
            }
        }
    }

    private var connectionTitle: String {
        switch controller.connectionState {
        case .stopped: return "Codex stopped"
        case .starting: return "Starting Codex"
        case .ready: return "Codex ready"
        case .failed: return "Codex unavailable"
        }
    }

    private var connectionDetail: String {
        switch controller.connectionState {
        case .stopped:
            return "The local app-server is stopped."
        case .starting:
            return "Connecting to the local Codex app-server…"
        case .ready(let version):
            return version
        case .failed(let message):
            return message
        }
    }

    private var connectionColor: Color {
        switch controller.connectionState {
        case .stopped: return .secondary
        case .starting: return .orange
        case .ready: return .green
        case .failed: return .red
        }
    }

    private func chooseWorkspace() {
        let panel = NSOpenPanel()
        panel.title = "Choose a Codex Workspace"
        panel.prompt = "Choose"
        panel.canChooseFiles = false
        panel.canChooseDirectories = true
        panel.allowsMultipleSelection = false
        if FileManager.default.fileExists(atPath: controller.workspacePath) {
            panel.directoryURL = URL(fileURLWithPath: controller.workspacePath)
        }
        if panel.runModal() == .OK, let path = panel.url?.path {
            controller.workspacePath = path
        }
    }
}

@MainActor
private struct AgentGoalsView: View {
    @EnvironmentObject private var controller: AgentHarnessController
    @State private var expanded = false
    @State private var name = ""
    @State private var objective = ""
    @State private var verification = ""
    @State private var maximumIterations = 5
    @State private var deadline = Date().addingTimeInterval(24 * 60 * 60)

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                Label("Persistent Goals", systemImage: "target")
                    .font(.headline)
                Spacer()
                Button(expanded ? "Cancel" : "New Goal") { expanded.toggle() }
            }

            if expanded {
                AgentCard {
                    TextField("Goal name", text: $name)
                        .textFieldStyle(.roundedBorder)
                    TextField("Objective", text: $objective, axis: .vertical)
                        .textFieldStyle(.roundedBorder)
                        .lineLimit(3...7)
                    TextField(
                        "Verification command (optional)",
                        text: $verification
                    )
                    .font(.body.monospaced())
                    .textFieldStyle(.roundedBorder)
                    Text("Without a verification command, completion waits for your confirmation.")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                    HStack {
                        Stepper(
                            "Maximum iterations: \(maximumIterations)",
                            value: $maximumIterations,
                            in: 1...50
                        )
                        DatePicker(
                            "Deadline",
                            selection: $deadline,
                            in: Date()...,
                            displayedComponents: [.date, .hourAndMinute]
                        )
                    }
                    HStack {
                        Text("Workspace: \(controller.workspacePath)")
                            .font(.caption)
                            .foregroundStyle(.secondary)
                            .lineLimit(1)
                        Spacer()
                        Button("Create and Start") { saveGoal() }
                            .buttonStyle(.borderedProminent)
                            .disabled(
                                name.trimmingCharacters(in: .whitespaces).isEmpty ||
                                    objective.trimmingCharacters(in: .whitespaces).isEmpty
                            )
                    }
                }
            }

            if controller.goals.isEmpty && !expanded {
                Text("No Goals yet. Every Goal requires a deadline and iteration cap.")
                    .font(.callout)
                    .foregroundStyle(.secondary)
            } else {
                ForEach(controller.goals) { goal in
                    goalRow(goal)
                }
            }
        }
    }

    private func goalRow(_ goal: AgentGoalDefinition) -> some View {
        AgentCard {
            HStack(alignment: .top) {
                VStack(alignment: .leading, spacing: 4) {
                    Text(goal.name).font(.headline)
                    Text(goal.state.displayName)
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(goal.state.color)
                    Text("Iteration \(goal.iterationCount)/\(goal.maximumIterations) • deadline " +
                         goal.deadline.formatted(date: .abbreviated, time: .shortened))
                        .font(.caption)
                        .foregroundStyle(.secondary)
                    if let failure = goal.lastFailure {
                        Text(failure)
                            .font(.caption.monospaced())
                            .foregroundStyle(.secondary)
                            .lineLimit(4)
                            .textSelection(.enabled)
                    }
                    if let next = goal.nextIterationAt, next > Date() {
                        Text("Next attempt: " + next.formatted(
                            date: .omitted,
                            time: .standard
                        ))
                        .font(.caption)
                        .foregroundStyle(.secondary)
                    }
                }
                Spacer()
                goalActions(goal)
            }
        }
    }

    @ViewBuilder
    private func goalActions(_ goal: AgentGoalDefinition) -> some View {
        if goal.state == .waitingForConfirmation {
            Button("Confirm Complete") {
                controller.confirmGoalComplete(goal.id)
            }
            .buttonStyle(.borderedProminent)
        } else if goal.state == .ready || goal.state == .failed {
            HStack {
                Button("Cancel", role: .destructive) {
                    controller.cancelGoal(goal.id)
                }
                Button("Run") { controller.startGoal(goal.id) }
                    .buttonStyle(.borderedProminent)
            }
        } else if goal.state.isActive {
            Button("Cancel", role: .destructive) {
                controller.cancelGoal(goal.id)
            }
        } else {
            Button(role: .destructive) {
                controller.deleteGoal(goal.id)
            } label: {
                Image(systemName: "trash")
            }
            .buttonStyle(.borderless)
        }
    }

    private func saveGoal() {
        controller.createGoal(
            name: name,
            objective: objective,
            workspace: controller.workspacePath,
            verificationCommand: verification,
            maximumIterations: maximumIterations,
            deadline: deadline
        )
        name = ""
        objective = ""
        verification = ""
        expanded = false
    }
}

@MainActor
private struct LocalVoiceCaptureView: View {
    @ObservedObject var transcriber: LocalSpeechTranscriber
    let useTranscript: (String) -> Void

    var body: some View {
        AgentCard(title: "Local voice capture", systemImage: "waveform") {
            HStack(alignment: .top, spacing: 10) {
                Image(systemName: stateImage)
                    .foregroundStyle(stateColor)
                VStack(alignment: .leading, spacing: 3) {
                    Text(stateTitle).font(.callout.weight(.semibold))
                    Text(stateDetail)
                        .font(.caption)
                        .foregroundStyle(.secondary)
                }
                Spacer()
                if case .checking = transcriber.state {
                    ProgressView().controlSize(.small)
                }
            }

            if !transcriber.transcript.isEmpty {
                Text(transcriber.transcript)
                    .textSelection(.enabled)
                    .padding(9)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .background(
                        RoundedRectangle(cornerRadius: 7)
                            .fill(Color(nsColor: .textBackgroundColor))
                    )
            }

            HStack {
                Text("Fixed locale: en-US • 16 kHz mono PCM • no cloud fallback")
                    .font(.caption)
                    .foregroundStyle(.secondary)
                Spacer()
                if transcriber.hasRecording {
                    Button {
                        transcriber.togglePlayback()
                    } label: {
                        Label(
                            transcriber.isPlaying ? "Stop" : "Hear recording",
                            systemImage: transcriber.isPlaying
                                ? "stop.fill"
                                : "play.fill"
                        )
                    }
                }
                if case .unavailable = transcriber.state {
                    Button("Check Again") { transcriber.refreshAuthorization() }
                }
                if transcriber.state == .transcribing || transcriber.state == .finishing {
                    Button("Cancel") { transcriber.cancel() }
                }
                if !transcriber.transcript.isEmpty {
                    Button("Copy to Composer") {
                        useTranscript(transcriber.transcript)
                    }
                    .buttonStyle(.borderedProminent)
                }
            }
        }
    }

    private var stateTitle: String {
        switch transcriber.state {
        case .checking: return "Checking on-device recognition"
        case .unavailable: return "Voice capture unavailable"
        case .ready: return "Ready for deck audio"
        case .transcribing: return "Listening to the deck"
        case .finishing: return "Finishing transcript"
        case .completed: return "Transcript ready"
        }
    }

    private var stateDetail: String {
        switch transcriber.state {
        case .checking:
            return "Verifying permission and the local en-US recognizer."
        case .unavailable(let message):
            return message
        case .ready:
            return "Start capture from the Agent screen on the deck."
        case .transcribing:
            return "Audio is being processed by Apple Speech on this Mac."
        case .finishing:
            return "Waiting for the final on-device recognition result."
        case .completed:
            return "Review it on the deck, then choose Send, Retry, or Cancel."
        }
    }

    private var stateImage: String {
        switch transcriber.state {
        case .unavailable: return "exclamationmark.triangle.fill"
        case .transcribing, .finishing: return "waveform.circle.fill"
        case .completed: return "checkmark.circle.fill"
        case .checking, .ready: return "mic.circle"
        }
    }

    private var stateColor: Color {
        switch transcriber.state {
        case .unavailable: return .orange
        case .transcribing, .finishing: return .blue
        case .completed: return .green
        case .checking, .ready: return .secondary
        }
    }
}

@MainActor
private struct AgentLoopsView: View {
    @EnvironmentObject private var controller: AgentHarnessController
    @State private var expanded = false
    @State private var name = ""
    @State private var prompt = ""
    @State private var scheduleKind = ScheduleKind.daily
    @State private var hourlyInterval = 1
    @State private var selectedTime = Date()
    @State private var selectedDays: Set<Int> = [2, 3, 4, 5, 6]
    @State private var oneShotDate = Date().addingTimeInterval(3600)
    @State private var allowOverlap = false
    @State private var missedRunPolicy = MissedRunPolicy.runOnce

    private enum ScheduleKind: String, CaseIterable, Identifiable {
        case hourly = "Hourly"
        case daily = "Daily"
        case weekdays = "Weekdays"
        case once = "One time"

        var id: Self { self }
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                Label("Scheduled Loops", systemImage: "repeat.circle")
                    .font(.headline)
                Spacer()
                Button(expanded ? "Cancel" : "New Loop") {
                    expanded.toggle()
                }
            }

            if expanded {
                AgentCard {
                    VStack(alignment: .leading, spacing: 10) {
                        TextField("Loop name", text: $name)
                            .textFieldStyle(.roundedBorder)
                        TextField("Task prompt", text: $prompt, axis: .vertical)
                            .textFieldStyle(.roundedBorder)
                            .lineLimit(2...5)
                        Picker("Schedule", selection: $scheduleKind) {
                            ForEach(ScheduleKind.allCases) { kind in
                                Text(kind.rawValue).tag(kind)
                            }
                        }
                        .pickerStyle(.segmented)

                        scheduleEditor

                        HStack {
                            Toggle("Allow overlapping runs", isOn: $allowOverlap)
                            Picker("After sleep", selection: $missedRunPolicy) {
                                Text("Run one missed").tag(MissedRunPolicy.runOnce)
                                Text("Skip missed").tag(MissedRunPolicy.skip)
                            }
                            .pickerStyle(.menu)
                        }

                        HStack {
                            Text("Workspace: \(controller.workspacePath)")
                                .font(.caption)
                                .foregroundStyle(.secondary)
                                .lineLimit(1)
                            Spacer()
                            Button("Save Loop") { saveLoop() }
                                .buttonStyle(.borderedProminent)
                                .disabled(
                                    name.trimmingCharacters(in: .whitespaces).isEmpty ||
                                    prompt.trimmingCharacters(in: .whitespaces).isEmpty
                                )
                        }
                    }
                }
            }

            if controller.loops.isEmpty && !expanded {
                Text("No Loops yet. Scheduled tasks run only while the companion is running.")
                    .font(.callout)
                    .foregroundStyle(.secondary)
            } else {
                ForEach(controller.loops) { loop in
                    loopRow(loop)
                }
            }
        }
    }

    @ViewBuilder
    private var scheduleEditor: some View {
        switch scheduleKind {
        case .hourly:
            HStack {
                Stepper("Every \(hourlyInterval) hour\(hourlyInterval == 1 ? "" : "s")", value: $hourlyInterval, in: 1...24)
                DatePicker("at minute", selection: $selectedTime, displayedComponents: .hourAndMinute)
                    .labelsHidden()
            }
        case .daily:
            DatePicker("Run at", selection: $selectedTime, displayedComponents: .hourAndMinute)
        case .weekdays:
            VStack(alignment: .leading, spacing: 8) {
                HStack(spacing: 5) {
                    ForEach(1...7, id: \.self) { day in
                        Button(Self.shortWeekday(day)) {
                            if selectedDays.contains(day) {
                                selectedDays.remove(day)
                            } else {
                                selectedDays.insert(day)
                            }
                        }
                        .buttonStyle(.bordered)
                        .tint(selectedDays.contains(day) ? .accentColor : .secondary)
                    }
                }
                DatePicker("Run at", selection: $selectedTime, displayedComponents: .hourAndMinute)
            }
        case .once:
            DatePicker(
                "Run on",
                selection: $oneShotDate,
                in: Date()...,
                displayedComponents: [.date, .hourAndMinute]
            )
        }
    }

    private func loopRow(_ loop: AgentLoopDefinition) -> some View {
        AgentCard {
            HStack {
                VStack(alignment: .leading, spacing: 3) {
                    Text(loop.name).font(.headline)
                    Text(loop.schedule.displayName)
                        .font(.caption)
                        .foregroundStyle(.secondary)
                    Text(
                        (loop.allowOverlap ? "Overlap allowed" : "No overlap") +
                            " • " +
                            (loop.missedRunPolicy == .runOnce
                                ? "run one missed"
                                : "skip missed")
                    )
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    Text(loop.nextRun.map {
                        "Next: " + $0.formatted(date: .abbreviated, time: .shortened)
                    } ?? "No next run")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                    if !loop.enabled && loop.consecutiveFailures >= 3 {
                        Text("Paused after \(loop.consecutiveFailures) consecutive failures")
                            .font(.caption.weight(.semibold))
                            .foregroundStyle(.red)
                    }
                }
                Spacer()
                Toggle(
                    "Enabled",
                    isOn: Binding(
                        get: { loop.enabled },
                        set: { controller.setLoopEnabled(loop.id, enabled: $0) }
                    )
                )
                .labelsHidden()
                Button(role: .destructive) {
                    controller.deleteLoop(loop.id)
                } label: {
                    Image(systemName: "trash")
                }
                .buttonStyle(.borderless)
            }
        }
    }

    private func saveLoop() {
        let components = Calendar.current.dateComponents(
            [.hour, .minute],
            from: selectedTime
        )
        let hour = components.hour ?? 0
        let minute = components.minute ?? 0
        let schedule: LoopSchedule
        switch scheduleKind {
        case .hourly:
            schedule = .hourly(everyHours: hourlyInterval, minute: minute)
        case .daily:
            schedule = .daily(hour: hour, minute: minute)
        case .weekdays:
            schedule = .weekdays(
                days: selectedDays.sorted(),
                hour: hour,
                minute: minute
            )
        case .once:
            schedule = .once(oneShotDate)
        }
        controller.createLoop(
            name: name,
            prompt: prompt,
            workspace: controller.workspacePath,
            schedule: schedule,
            allowOverlap: allowOverlap,
            missedRunPolicy: missedRunPolicy
        )
        name = ""
        prompt = ""
        allowOverlap = false
        missedRunPolicy = .runOnce
        expanded = false
    }

    private static func shortWeekday(_ weekday: Int) -> String {
        Calendar.current.shortWeekdaySymbols[weekday - 1]
    }
}

private extension LoopSchedule {
    var displayName: String {
        switch self {
        case .hourly(let hours, let minute):
            return "Every \(hours) hour\(hours == 1 ? "" : "s") at :\(String(format: "%02d", minute))"
        case .daily(let hour, let minute):
            return String(format: "Daily at %02d:%02d", hour, minute)
        case .weekdays(let days, let hour, let minute):
            let names = days.map { Calendar.current.shortWeekdaySymbols[$0 - 1] }
                .joined(separator: ", ")
            return String(format: "%@ at %02d:%02d", names, hour, minute)
        case .once(let date):
            return "Once on " + date.formatted(date: .abbreviated, time: .shortened)
        }
    }
}

@MainActor
private struct AgentTaskCard: View {
    @EnvironmentObject private var controller: AgentHarnessController
    let task: AgentTask
    @State private var questionAnswers: [String: String] = [:]

    var body: some View {
        AgentCard {
            VStack(alignment: .leading, spacing: 10) {
                HStack(alignment: .top, spacing: 11) {
                    Image(systemName: task.state.systemImage)
                        .foregroundStyle(task.state.color)
                        .font(.system(size: 18, weight: .semibold))
                        .frame(width: 24)
                    VStack(alignment: .leading, spacing: 3) {
                        Text(task.title)
                            .font(.headline)
                            .lineLimit(2)
                        Text(task.activity)
                            .font(.callout)
                            .foregroundStyle(.secondary)
                            .lineLimit(2)
                    }
                    Spacer()
                    Text(task.state.displayName)
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(task.state.color)
                }

                if let recap = task.recap {
                    Divider()
                    Text(recap)
                        .font(.callout)
                        .textSelection(.enabled)
                }

                if let approval = task.pendingApproval {
                    approvalView(approval)
                }

                if let request = task.pendingQuestion {
                    questionView(request)
                }

                HStack {
                    Spacer()
                    if task.state.isCancellable {
                        Button("Cancel Task", role: .destructive) {
                            controller.cancel(taskId: task.id)
                        }
                    }
                    Button(role: .destructive) {
                        controller.deleteTask(task.id)
                    } label: {
                        Label(task.state.deleteActionTitle, systemImage: "trash")
                    }
                    .buttonStyle(.borderless)
                    .help(task.state.deleteActionTitle)
                }
            }
        }
    }

    private func approvalView(_ approval: CodexApprovalRequest) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            Divider()
            Label("Approval required", systemImage: "exclamationmark.shield")
                .font(.callout.weight(.semibold))
                .foregroundStyle(.orange)
            Text(approval.summary).font(.callout)
            Text(approval.detail)
                .font(.caption.monospaced())
                .foregroundStyle(.secondary)
                .textSelection(.enabled)
                .lineLimit(5)
            HStack {
                Button("Decline") {
                    controller.decideApproval(taskId: task.id, decision: .decline)
                }
                Button("Cancel Turn", role: .destructive) {
                    controller.decideApproval(taskId: task.id, decision: .cancel)
                }
                Spacer()
                Button("Accept Once") {
                    controller.decideApproval(taskId: task.id, decision: .accept)
                }
                .buttonStyle(.borderedProminent)
            }
        }
    }

    private func questionView(_ request: CodexQuestionRequest) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            Divider()
            Label("Answer needed", systemImage: "questionmark.bubble")
                .font(.callout.weight(.semibold))
                .foregroundStyle(.purple)

            ForEach(request.questions) { question in
                VStack(alignment: .leading, spacing: 6) {
                    Text(question.header)
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(.secondary)
                    Text(question.prompt).font(.callout)

                    if question.options.isEmpty || question.isOther {
                        if question.isSecret {
                            SecureField(
                                "Answer",
                                text: answerBinding(for: question.id)
                            )
                            .textFieldStyle(.roundedBorder)
                        } else {
                            TextField(
                                "Answer",
                                text: answerBinding(for: question.id)
                            )
                            .textFieldStyle(.roundedBorder)
                        }
                    } else {
                        ForEach(question.options) { option in
                            Button {
                                questionAnswers[question.id] = option.label
                            } label: {
                                HStack(alignment: .top) {
                                    Image(systemName: questionAnswers[question.id] == option.label
                                        ? "checkmark.circle.fill"
                                        : "circle")
                                    VStack(alignment: .leading, spacing: 2) {
                                        Text(option.label)
                                        if let description = option.description {
                                            Text(description)
                                                .font(.caption)
                                                .foregroundStyle(.secondary)
                                        }
                                    }
                                    Spacer()
                                }
                                .frame(maxWidth: .infinity, alignment: .leading)
                            }
                            .buttonStyle(.bordered)
                        }
                    }
                }
                .padding(.bottom, 4)
            }

            HStack {
                Spacer()
                Button("Send Answers") {
                    controller.answerQuestions(
                        taskId: task.id,
                        answers: questionAnswers
                    )
                    questionAnswers.removeAll()
                }
                .buttonStyle(.borderedProminent)
                .disabled(!allQuestionsAnswered(request.questions))
            }
        }
    }

    private func answerBinding(for questionId: String) -> Binding<String> {
        Binding(
            get: { questionAnswers[questionId] ?? "" },
            set: { questionAnswers[questionId] = $0 }
        )
    }

    private func allQuestionsAnswered(_ questions: [CodexQuestion]) -> Bool {
        !questions.isEmpty && questions.allSatisfy { question in
            !(questionAnswers[question.id] ?? "")
                .trimmingCharacters(in: .whitespacesAndNewlines)
                .isEmpty
        }
    }
}

@MainActor
private struct AgentCard<Content: View>: View {
    private let title: String?
    private let systemImage: String?
    private let content: Content

    init(
        title: String? = nil,
        systemImage: String? = nil,
        @ViewBuilder content: () -> Content
    ) {
        self.title = title
        self.systemImage = systemImage
        self.content = content()
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            if let title, let systemImage {
                Label(title, systemImage: systemImage)
                    .font(.headline)
            }
            content
        }
        .padding(17)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(
            RoundedRectangle(cornerRadius: 14)
                .fill(Color(nsColor: .controlBackgroundColor))
        )
        .overlay(
            RoundedRectangle(cornerRadius: 14)
                .stroke(Color.primary.opacity(0.08), lineWidth: 1)
        )
    }
}

private extension AgentTaskState {
    var deleteActionTitle: String {
        switch self {
        case .completed, .failed, .cancelled:
            return "Delete Task"
        case .queued, .running, .waitingForApproval, .waitingForAnswer:
            return "Cancel & Delete"
        }
    }

    var displayName: String {
        switch self {
        case .queued: return "Queued"
        case .running: return "Running"
        case .waitingForApproval: return "Approval"
        case .waitingForAnswer: return "Question"
        case .completed: return "Done"
        case .failed: return "Failed"
        case .cancelled: return "Cancelled"
        }
    }

    var systemImage: String {
        switch self {
        case .queued: return "clock"
        case .running: return "bolt.horizontal.circle"
        case .waitingForApproval: return "exclamationmark.shield"
        case .waitingForAnswer: return "questionmark.bubble"
        case .completed: return "checkmark.circle.fill"
        case .failed: return "xmark.octagon.fill"
        case .cancelled: return "stop.circle.fill"
        }
    }

    var color: Color {
        switch self {
        case .queued: return .secondary
        case .running: return .blue
        case .waitingForApproval: return .orange
        case .waitingForAnswer: return .purple
        case .completed: return .green
        case .failed: return .red
        case .cancelled: return .secondary
        }
    }

    var isCancellable: Bool {
        switch self {
        case .running, .waitingForApproval, .waitingForAnswer:
            return true
        case .queued, .completed, .failed, .cancelled:
            return false
        }
    }
}

private extension GoalRunState {
    var displayName: String {
        switch self {
        case .ready: return "Ready"
        case .running: return "Running"
        case .waitingForApproval: return "Approval needed"
        case .waitingForAnswer: return "Answer needed"
        case .waitingForConfirmation: return "Confirm completion"
        case .completed: return "Completed"
        case .cancelled: return "Cancelled"
        case .stoppedByLimit: return "Stopped by limit"
        case .failed: return "Failed"
        }
    }

    var color: Color {
        switch self {
        case .completed: return .green
        case .failed, .stoppedByLimit: return .red
        case .waitingForApproval: return .orange
        case .waitingForAnswer, .waitingForConfirmation: return .purple
        case .running: return .blue
        case .ready, .cancelled: return .secondary
        }
    }

    var isActive: Bool {
        switch self {
        case .running, .waitingForApproval, .waitingForAnswer:
            return true
        case .ready, .waitingForConfirmation, .completed, .cancelled,
             .stoppedByLimit, .failed:
            return false
        }
    }
}
