import Foundation

actor AutomationStore {
    enum StoreError: LocalizedError {
        case unsupportedVersion(Int)

        var errorDescription: String? {
            switch self {
            case .unsupportedVersion(let version):
                return "Automation data version \(version) is newer than this app supports."
            }
        }
    }

    private let directoryURL: URL
    private let fileManager: FileManager
    private let fileName = "automation-state.json"
    private var latestRevision: UInt64 = 0

    init(
        directoryURL: URL? = nil,
        fileManager: FileManager = .default
    ) {
        self.fileManager = fileManager
        self.directoryURL = directoryURL ?? Self.defaultDirectory(
            fileManager: fileManager
        )
    }

    func load() throws -> AutomationStateDocument {
        let fileURL = directoryURL.appendingPathComponent(fileName)
        guard fileManager.fileExists(atPath: fileURL.path) else {
            return .empty
        }

        let data = try Data(contentsOf: fileURL)
        let document = try Self.decoder.decode(
            AutomationStateDocument.self,
            from: data
        )
        guard document.version == AutomationStateDocument.currentVersion else {
            throw StoreError.unsupportedVersion(document.version)
        }
        return document
    }

    func save(_ document: AutomationStateDocument) throws {
        latestRevision &+= 1
        if latestRevision == 0 {
            latestRevision = 1
        }
        try write(document)
    }

    func save(
        _ document: AutomationStateDocument,
        revision: UInt64
    ) throws {
        guard revision >= latestRevision else { return }
        try write(document)
        latestRevision = revision
    }

    private func write(_ document: AutomationStateDocument) throws {
        guard document.version == AutomationStateDocument.currentVersion else {
            throw StoreError.unsupportedVersion(document.version)
        }

        try ensureDirectory()
        let data = try Self.encoder.encode(document)
        let fileURL = directoryURL.appendingPathComponent(fileName)
        try data.write(to: fileURL, options: .atomic)
        try fileManager.setAttributes(
            [.posixPermissions: 0o600],
            ofItemAtPath: fileURL.path
        )
    }

    private func ensureDirectory() throws {
        try fileManager.createDirectory(
            at: directoryURL,
            withIntermediateDirectories: true,
            attributes: [.posixPermissions: 0o700]
        )
        try fileManager.setAttributes(
            [.posixPermissions: 0o700],
            ofItemAtPath: directoryURL.path
        )
    }

    private static func defaultDirectory(fileManager: FileManager) -> URL {
        let base = (try? fileManager.url(
            for: .applicationSupportDirectory,
            in: .userDomainMask,
            appropriateFor: nil,
            create: false
        )) ?? URL(fileURLWithPath: NSTemporaryDirectory(), isDirectory: true)
        return base
            .appendingPathComponent("StreamDeckCompanion", isDirectory: true)
            .appendingPathComponent("AgentHarness", isDirectory: true)
    }

    private static let encoder: JSONEncoder = {
        let encoder = JSONEncoder()
        encoder.dateEncodingStrategy = .iso8601
        encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        return encoder
    }()

    private static let decoder: JSONDecoder = {
        let decoder = JSONDecoder()
        decoder.dateDecodingStrategy = .iso8601
        return decoder
    }()
}
