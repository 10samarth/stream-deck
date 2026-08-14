import Foundation

@main
struct GoalVerifierSourceTests {
    static func main() async throws {
        let workspace = URL(
            fileURLWithPath: FileManager.default.currentDirectoryPath
        )
        .appendingPathComponent(".build", isDirectory: true)
        .appendingPathComponent("agent-harness-verifier-\(UUID())")
        try FileManager.default.createDirectory(
            at: workspace,
            withIntermediateDirectories: true
        )
        defer { try? FileManager.default.removeItem(at: workspace) }

        let outsideWorkspace = workspace.deletingLastPathComponent()
            .appendingPathComponent("agent-harness-outside-(UUID())")
        try Data("secret".utf8).write(to: outsideWorkspace)
        defer { try? FileManager.default.removeItem(at: outsideWorkspace) }

        let verifier = GoalVerifier()
        let passed = try await verifier.run(
            command: "touch verified.txt; test -f verified.txt",
            workspace: workspace.path,
            timeout: .seconds(2)
        )
        if !passed.passed {
            print("pass result: \(passed.exitCode) \(passed.timedOut) \(passed.output)")
        }
        guard passed.passed else {
            throw TestFailure.pass(
                passed.exitCode,
                passed.timedOut,
                passed.output
            )
        }

        let deniedRead = try await verifier.run(
            command: "cat (outsideWorkspace.path)",
            workspace: workspace.path,
            timeout: .seconds(2)
        )
        guard !deniedRead.passed else {
            throw TestFailure.outsideWorkspaceReadable(deniedRead.output)
        }

        let failed = try await verifier.run(
            command: "echo expected-failure; exit 7",
            workspace: workspace.path,
            timeout: .seconds(2)
        )
        if failed.exitCode != 7 || failed.output != "expected-failure" {
            print("failure result: \(failed.exitCode) \(failed.timedOut) \(failed.output)")
        }
        guard !failed.passed,
              failed.exitCode == 7,
              failed.output == "expected-failure" else {
            throw TestFailure.failure(
                failed.exitCode,
                failed.timedOut,
                failed.output
            )
        }

        let timedOut = try await verifier.run(
            command: "/bin/sleep 2",
            workspace: workspace.path,
            timeout: .milliseconds(25)
        )
        if !timedOut.timedOut {
            print("timeout result: \(timedOut.exitCode) \(timedOut.timedOut) \(timedOut.output)")
        }
        guard timedOut.timedOut else {
            throw TestFailure.timeout(
                timedOut.exitCode,
                timedOut.timedOut,
                timedOut.output
            )
        }
        print("Goal verifier source tests passed")
    }

    enum TestFailure: Error {
        case pass(Int32, Bool, String)
        case failure(Int32, Bool, String)
        case timeout(Int32, Bool, String)
        case outsideWorkspaceReadable(String)
    }
}
