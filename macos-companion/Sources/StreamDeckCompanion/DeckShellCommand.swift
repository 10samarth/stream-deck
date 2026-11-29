import Foundation

struct DeckShellCommand: Codable, Equatable, Sendable {
    let id: UUID
    let script: String

    init(script: String) {
        id = UUID()
        self.script = script
    }

    func run() async throws {
        try await withCheckedThrowingContinuation { (completion: CheckedContinuation<Void, Error>) in
            let process = Process()
            process.executableURL = URL(fileURLWithPath: "/bin/zsh")
            process.arguments = ["-c", script]
            process.currentDirectoryURL = FileManager.default.homeDirectoryForCurrentUser
            process.standardInput = FileHandle.nullDevice
            process.standardOutput = FileHandle.nullDevice
            process.terminationHandler = { process in
                let status = process.terminationStatus
                switch process.terminationReason {
                case .exit where status == 0:
                    completion.resume()
                case .uncaughtSignal:
                    completion.resume(throwing: RunError.signal(status))
                default:
                    completion.resume(throwing: RunError.exitStatus(status))
                }
            }

            do {
                try process.run()
            } catch {
                completion.resume(throwing: error)
            }
        }
    }

    private enum RunError: LocalizedError {
        case exitStatus(Int32)
        case signal(Int32)

        var errorDescription: String? {
            switch self {
            case .exitStatus(let status): return "The shell exited with status \(status)."
            case .signal(let signal): return "The shell was terminated by signal \(signal)."
            }
        }
    }
}
