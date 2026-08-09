import Foundation

enum MacBatteryReader {
    static func readPercent() -> Int? {
        let process = Process()
        let output = Pipe()
        process.executableURL = URL(fileURLWithPath: "/usr/bin/pmset")
        process.arguments = ["-g", "batt"]
        process.standardOutput = output
        process.standardError = FileHandle.nullDevice

        do {
            try process.run()
            process.waitUntilExit()
        } catch {
            return nil
        }

        guard process.terminationStatus == 0 else {
            return nil
        }
        let data = output.fileHandleForReading.readDataToEndOfFile()
        guard let text = String(data: data, encoding: .utf8),
              let match = text.range(
                of: #"\b(?:100|[1-9]?\d)%"#,
                options: .regularExpression
              ) else {
            return nil
        }

        return Int(text[match].dropLast())
    }
}
