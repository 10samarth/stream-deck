import Foundation
@preconcurrency import Dispatch

struct GoalVerificationResult: Equatable, Sendable {
    let exitCode: Int32
    let output: String
    let timedOut: Bool

    var passed: Bool { !timedOut && exitCode == 0 }
}

enum GoalVerifierError: LocalizedError {
    case invalidWorkspace
    case unavailable
    case launchFailed(String)

    var errorDescription: String? {
        switch self {
        case .invalidWorkspace:
            return "The Goal workspace is no longer available."
        case .unavailable:
            return "macOS sandbox-exec is unavailable."
        case .launchFailed(let message):
            return "Could not run Goal verification: \(message)"
        }
    }
}

actor GoalVerifier {
    private static let maximumOutputBytes = 16_384

    func run(
        command: String,
        workspace: String,
        timeout: Duration = .seconds(120)
    ) async throws -> GoalVerificationResult {
        let canonicalWorkspace = URL(fileURLWithPath: workspace)
            .standardizedFileURL
            .resolvingSymlinksInPath()
            .path
        var isDirectory: ObjCBool = false
        guard FileManager.default.fileExists(
            atPath: canonicalWorkspace,
            isDirectory: &isDirectory
        ), isDirectory.boolValue else {
            throw GoalVerifierError.invalidWorkspace
        }
        guard FileManager.default.isExecutableFile(
            atPath: "/usr/bin/sandbox-exec"
        ) else {
            throw GoalVerifierError.unavailable
        }

        let process = Process()
        let outputPipe = Pipe()
        process.executableURL = URL(fileURLWithPath: "/usr/bin/sandbox-exec")
        process.currentDirectoryURL = URL(fileURLWithPath: canonicalWorkspace)
        process.arguments = [
            "-p", Self.profile(workspace: canonicalWorkspace),
            "/bin/zsh", "-f", "-c", command
        ]
        process.standardOutput = outputPipe
        process.standardError = outputPipe

        let accumulator = LockedOutput(limit: Self.maximumOutputBytes)
        outputPipe.fileHandleForReading.readabilityHandler = { handle in
            accumulator.append(handle.availableData)
        }

        do {
            try process.run()
        } catch {
            outputPipe.fileHandleForReading.readabilityHandler = nil
            throw GoalVerifierError.launchFailed(error.localizedDescription)
        }

        let timedOut = await Self.wait(
            for: process,
            timeout: timeout
        )
        if timedOut {
            if process.isRunning { process.terminate() }
            outputPipe.fileHandleForReading.readabilityHandler = nil
            try? outputPipe.fileHandleForReading.close()
            return GoalVerificationResult(
                exitCode: -1,
                output: accumulator.string,
                timedOut: true
            )
        }
        if process.isRunning { process.waitUntilExit() }
        outputPipe.fileHandleForReading.readabilityHandler = nil
        accumulator.append(outputPipe.fileHandleForReading.readDataToEndOfFile())
        return GoalVerificationResult(
            exitCode: process.terminationStatus,
            output: accumulator.string,
            timedOut: timedOut
        )
    }

    private static func profile(workspace: String) -> String {
        let escaped = workspace
            .replacingOccurrences(of: "\\", with: "\\\\")
            .replacingOccurrences(of: "\"", with: "\\\"")
        return """
        (version 1)
        (deny default)
        (import "system.sb")
        (allow process*)
        (allow file-read* (subpath "/System"))
        (allow file-read* (subpath "/usr"))
        (allow file-read* (subpath "/bin"))
        (allow file-read* (subpath "/sbin"))
        (allow file-read* (subpath "/private/etc"))
        (allow file-read* (subpath "/private/var"))
        (allow file-read* (subpath "/Library"))
        (allow file-read* (subpath "/Applications"))
        (allow file-read* (subpath "/dev"))
        (allow file-read* (subpath "/private/tmp"))
        (allow file-read* (subpath "\(escaped)"))
        (allow file-write* (subpath "\(escaped)"))
        (allow file-write* (subpath "/private/tmp"))
        (deny network*)
        """
    }

    private static func wait(
        for process: Process,
        timeout: Duration
    ) async -> Bool {
        await withCheckedContinuation { continuation in
            let resolution = VerificationResolution()
            let timer = DispatchSource.makeTimerSource()
            let components = timeout.components
            let nanoseconds = max(
                Int64(1),
                components.seconds * 1_000_000_000 +
                    Int64(components.attoseconds / 1_000_000_000)
            )
            timer.schedule(deadline: .now() + .nanoseconds(Int(nanoseconds)))
            timer.setEventHandler {
                if resolution.resolve() {
                    continuation.resume(returning: true)
                }
                timer.cancel()
            }
            process.terminationHandler = { _ in
                if resolution.resolve() {
                    continuation.resume(returning: false)
                }
                timer.cancel()
            }
            timer.resume()
        }
    }
}

private final class LockedOutput: @unchecked Sendable {
    private let lock = NSLock()
    private let limit: Int
    private var data = Data()

    init(limit: Int) {
        self.limit = limit
    }

    func append(_ newData: Data) {
        guard !newData.isEmpty else { return }
        lock.lock()
        defer { lock.unlock() }
        guard data.count < limit else { return }
        data.append(newData.prefix(limit - data.count))
    }

    var string: String {
        lock.lock()
        defer { lock.unlock() }
        return String(decoding: data, as: UTF8.self)
            .trimmingCharacters(in: .whitespacesAndNewlines)
    }
}

private final class VerificationResolution: @unchecked Sendable {
    private let lock = NSLock()
    private var resolved = false

    func resolve() -> Bool {
        lock.lock()
        defer { lock.unlock() }
        guard !resolved else { return false }
        resolved = true
        return true
    }
}
