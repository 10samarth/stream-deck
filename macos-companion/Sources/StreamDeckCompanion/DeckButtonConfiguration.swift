import Foundation
import SwiftUI

enum DeckActionKind: Int, CaseIterable, Codable, Identifiable, Sendable {
    case empty = 0
    case openApplication = 1
    case openWebsite = 2
    case pomodoro = 3
    case settings = 4
    case dashboard = 5
    case agent = 6
    case shellCommand = 7

    var id: Self { self }

    var displayName: String {
        switch self {
        case .empty: return "Empty"
        case .openApplication: return "Open application"
        case .openWebsite: return "Open website"
        case .pomodoro: return "Pomodoro"
        case .settings: return "Deck settings"
        case .dashboard: return "Dashboard"
        case .agent: return "Agent tasks"
        case .shellCommand: return "Run shell command"
        }
    }

    var requiresTarget: Bool {
        self == .openApplication || self == .openWebsite
    }
}

enum DeckIcon: Int, CaseIterable, Codable, Identifiable, Sendable {
    case firefox = 0
    case chatGPT = 1
    case vsCode = 2
    case githubDesktop = 3
    case leetCode = 4
    case youTube = 5
    case slack = 8
    case outlook = 9
    case chrome = 10
    case pomodoro = 11
    case youTubeMusic = 12
    case settings = 13
    case none = 14
    case dashboard = 15
    case customApplication = 16
    case customWebsite = 17
    case agent = 18
    case terminal = 19

    var id: Self { self }

    var displayName: String {
        switch self {
        case .firefox: return "Firefox"
        case .chatGPT: return "ChatGPT"
        case .vsCode: return "Visual Studio Code"
        case .githubDesktop: return "GitHub Desktop"
        case .leetCode: return "LeetCode"
        case .youTube: return "YouTube"
        case .slack: return "Slack"
        case .outlook: return "Outlook"
        case .chrome: return "Chrome"
        case .pomodoro: return "Pomodoro"
        case .youTubeMusic: return "YouTube Music"
        case .settings: return "Settings"
        case .none: return "No icon"
        case .dashboard: return "Dashboard"
        case .customApplication: return "Generic application"
        case .customWebsite: return "Generic website"
        case .agent: return "Agent"
        case .terminal: return "Terminal"
        }
    }

    var systemImage: String {
        switch self {
        case .firefox: return "flame.fill"
        case .chatGPT: return "bubble.left.and.bubble.right.fill"
        case .vsCode: return "chevron.left.forwardslash.chevron.right"
        case .githubDesktop: return "point.3.connected.trianglepath.dotted"
        case .leetCode: return "curlybraces"
        case .youTube, .youTubeMusic: return "play.rectangle.fill"
        case .slack: return "number"
        case .outlook: return "envelope.fill"
        case .chrome: return "globe"
        case .pomodoro: return "timer"
        case .settings: return "slider.horizontal.3"
        case .none: return "minus"
        case .dashboard: return "gauge.with.dots.needle.67percent"
        case .customApplication: return "macwindow"
        case .customWebsite: return "network"
        case .agent: return "sparkles.rectangle.stack.fill"
        case .terminal: return "terminal"
        }
    }
}

enum DeckColorChoice: String, CaseIterable, Codable, Identifiable, Sendable {
    case deepPurple
    case lightGray
    case blue
    case purple
    case charcoal
    case white
    case gold
    case plum
    case outlookBlue
    case offWhite
    case steel
    case green
    case coral
    case teal

    var id: Self { self }

    var displayName: String {
        switch self {
        case .deepPurple: return "Deep purple"
        case .lightGray: return "Light gray"
        case .blue: return "Blue"
        case .purple: return "Purple"
        case .charcoal: return "Charcoal"
        case .white: return "White"
        case .gold: return "Gold"
        case .plum: return "Plum"
        case .outlookBlue: return "Outlook blue"
        case .offWhite: return "Off-white"
        case .steel: return "Steel"
        case .green: return "Green"
        case .coral: return "Coral"
        case .teal: return "Teal"
        }
    }

    private var rgb: (red: UInt8, green: UInt8, blue: UInt8) {
        switch self {
        case .deepPurple: return (43, 11, 63)
        case .lightGray: return (235, 235, 235)
        case .blue: return (0, 122, 204)
        case .purple: return (92, 66, 135)
        case .charcoal: return (30, 30, 30)
        case .white: return (255, 255, 255)
        case .gold: return (232, 183, 64)
        case .plum: return (74, 21, 75)
        case .outlookBlue: return (0, 120, 212)
        case .offWhite: return (245, 245, 245)
        case .steel: return (45, 75, 100)
        case .green: return (28, 92, 76)
        case .coral: return (218, 76, 88)
        case .teal: return (20, 137, 145)
        }
    }

    var rgb565: UInt16 {
        let value = rgb
        return UInt16(value.red & 0xF8) << 8 |
            UInt16(value.green & 0xFC) << 3 |
            UInt16(value.blue) >> 3
    }

    var color: Color {
        let value = rgb
        return Color(
            red: Double(value.red) / 255,
            green: Double(value.green) / 255,
            blue: Double(value.blue) / 255
        )
    }
}

struct DeckButtonConfiguration: Codable, Equatable, Identifiable, Sendable {
    static let buttonsPerPage = 4
    static let defaultPageCount = 4
    static let maximumPageCount = 16

    private(set) var slot: Int
    var kind: DeckActionKind
    var icon: DeckIcon
    var color: DeckColorChoice
    var label: String
    var target: String
    var shellCommand: DeckShellCommand? = nil

    var id: Int { slot }
    var page: Int { slot / Self.buttonsPerPage }
    var position: Int { slot % Self.buttonsPerPage }

    static func empty(at slot: Int) -> Self {
        .init(slot: slot, kind: .empty, icon: .none, color: .charcoal, label: "", target: "")
    }

    static func removingPage(_ page: Int, from buttons: [Self]) -> [Self]? {
        let pageCount = buttons.count / buttonsPerPage
        guard pageCount > defaultPageCount, (0..<pageCount).contains(page) else {
            return nil
        }

        let firstSlot = page * buttonsPerPage
        var remaining = buttons
        remaining.removeSubrange(firstSlot..<(firstSlot + buttonsPerPage))
        for slot in firstSlot..<remaining.count {
            remaining[slot].slot = slot
        }
        return remaining
    }

    static func protocolLines(for buttons: [Self]) throws -> [String] {
        let pageCount = buttons.count / buttonsPerPage
        guard (defaultPageCount...maximumPageCount).contains(pageCount),
              buttons.count.isMultiple(of: buttonsPerPage),
              buttons.enumerated().allSatisfy({ $0.offset == $0.element.slot }) else {
            throw DeckButtonConfigurationError.invalid(
                "The deck layout must have \(defaultPageCount) to \(maximumPageCount) complete pages with buttons in order."
            )
        }

        let begin = pageCount == defaultPageCount ? "CONFIG BEGIN 1" : "CONFIG BEGIN 2 \(pageCount)"
        return [begin] + (try buttons.map { try $0.protocolLine() }) + ["CONFIG COMMIT"]
    }

    func protocolLine() throws -> String {
        let cleanLabel = label.trimmingCharacters(in: .whitespacesAndNewlines)
        let cleanTarget = target.trimmingCharacters(in: .whitespacesAndNewlines)

        if kind != .empty {
            try Self.validateText(
                cleanLabel,
                maximumBytes: 15,
                field: "label",
                slot: slot
            )
            if cleanLabel.isEmpty {
                throw DeckButtonConfigurationError.invalid(
                    "Button \(slot + 1) needs a label."
                )
            }
        }

        if kind.requiresTarget {
            try Self.validateText(
                cleanTarget,
                maximumBytes: 96,
                field: "target",
                slot: slot
            )
            if cleanTarget.isEmpty {
                let field = kind == .openApplication ? "application name" : "URL"
                throw DeckButtonConfigurationError.invalid(
                    "Button \(slot + 1) needs an \(field)."
                )
            }
        }

        if kind == .openWebsite {
            guard let components = URLComponents(string: cleanTarget),
                  let scheme = components.scheme?.lowercased(),
                  (scheme == "http" || scheme == "https"),
                  components.host != nil else {
                throw DeckButtonConfigurationError.invalid(
                    "Button \(slot + 1) needs a complete http:// or https:// URL."
                )
            }
        }

        let wireTarget: String
        if kind == .shellCommand {
            guard let shellCommand,
                  !shellCommand.script.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty,
                  !shellCommand.script.utf8.contains(0) else {
                throw DeckButtonConfigurationError.invalid(
                    "Button \(slot + 1) needs a shell command without null characters."
                )
            }
            wireTarget = shellCommand.id.uuidString
        } else {
            wireTarget = kind.requiresTarget ? cleanTarget : ""
        }

        return "BUTTON \(slot) \(kind.rawValue) \(icon.rawValue) " +
            "\(color.rgb565) \(kind == .empty ? "" : cleanLabel)|\(wireTarget)"
    }

    private static func validateText(
        _ text: String,
        maximumBytes: Int,
        field: String,
        slot: Int
    ) throws {
        guard text.utf8.count <= maximumBytes else {
            throw DeckButtonConfigurationError.invalid(
                "Button \(slot + 1) \(field) is limited to \(maximumBytes) characters."
            )
        }
        let valid = text.unicodeScalars.allSatisfy {
            $0.value >= 32 && $0.value <= 126 && $0.value != 124
        }
        guard valid else {
            throw DeckButtonConfigurationError.invalid(
                "Button \(slot + 1) \(field) must use basic characters and cannot contain |."
            )
        }
    }

    static let defaults: [DeckButtonConfiguration] = [
        .init(slot: 0, kind: .openApplication, icon: .firefox, color: .deepPurple, label: "Firefox", target: "Firefox"),
        .init(slot: 1, kind: .openApplication, icon: .chatGPT, color: .lightGray, label: "ChatGPT", target: "ChatGPT"),
        .init(slot: 2, kind: .openApplication, icon: .vsCode, color: .blue, label: "VS Code", target: "Visual Studio Code"),
        .init(slot: 3, kind: .openApplication, icon: .githubDesktop, color: .purple, label: "GitHub Desktop", target: "GitHub Desktop"),
        .init(slot: 4, kind: .openWebsite, icon: .leetCode, color: .charcoal, label: "LeetCode", target: "https://leetcode.com"),
        .init(slot: 5, kind: .openWebsite, icon: .youTube, color: .white, label: "YouTube", target: "https://youtube.com"),
        .init(slot: 6, kind: .pomodoro, icon: .pomodoro, color: .gold, label: "Pomodoro", target: ""),
        .init(slot: 7, kind: .openWebsite, icon: .youTubeMusic, color: .white, label: "YouTube Music", target: "https://music.youtube.com/"),
        .init(slot: 8, kind: .openApplication, icon: .slack, color: .plum, label: "Slack", target: "Slack"),
        .init(slot: 9, kind: .openApplication, icon: .outlook, color: .outlookBlue, label: "Outlook", target: "Microsoft Outlook"),
        .init(slot: 10, kind: .openApplication, icon: .chrome, color: .offWhite, label: "Chrome", target: "Google Chrome"),
        .init(slot: 11, kind: .openApplication, icon: .vsCode, color: .blue, label: "VS Code", target: "Visual Studio Code"),
        .init(slot: 12, kind: .settings, icon: .settings, color: .steel, label: "Settings", target: ""),
        .init(slot: 13, kind: .dashboard, icon: .dashboard, color: .green, label: "Dashboard", target: ""),
        .init(slot: 14, kind: .agent, icon: .agent, color: .blue, label: "Agent", target: ""),
        .empty(at: 15)
    ]
}

struct DeckButtonPreset: Identifiable {
    let id: String
    let title: String
    let kind: DeckActionKind
    let icon: DeckIcon
    let color: DeckColorChoice
    let label: String
    let target: String

    func configuration(for slot: Int) -> DeckButtonConfiguration {
        DeckButtonConfiguration(
            slot: slot,
            kind: kind,
            icon: icon,
            color: color,
            label: label,
            target: target
        )
    }

    static let all: [DeckButtonPreset] = [
        .init(id: "firefox", title: "Firefox", kind: .openApplication, icon: .firefox, color: .deepPurple, label: "Firefox", target: "Firefox"),
        .init(id: "chatgpt", title: "ChatGPT", kind: .openApplication, icon: .chatGPT, color: .lightGray, label: "ChatGPT", target: "ChatGPT"),
        .init(id: "vscode", title: "Visual Studio Code", kind: .openApplication, icon: .vsCode, color: .blue, label: "VS Code", target: "Visual Studio Code"),
        .init(id: "github", title: "GitHub Desktop", kind: .openApplication, icon: .githubDesktop, color: .purple, label: "GitHub Desktop", target: "GitHub Desktop"),
        .init(id: "slack", title: "Slack", kind: .openApplication, icon: .slack, color: .plum, label: "Slack", target: "Slack"),
        .init(id: "outlook", title: "Microsoft Outlook", kind: .openApplication, icon: .outlook, color: .outlookBlue, label: "Outlook", target: "Microsoft Outlook"),
        .init(id: "chrome", title: "Google Chrome", kind: .openApplication, icon: .chrome, color: .offWhite, label: "Chrome", target: "Google Chrome"),
        .init(id: "leetcode", title: "LeetCode", kind: .openWebsite, icon: .leetCode, color: .charcoal, label: "LeetCode", target: "https://leetcode.com"),
        .init(id: "youtube", title: "YouTube", kind: .openWebsite, icon: .youTube, color: .white, label: "YouTube", target: "https://youtube.com"),
        .init(id: "music", title: "YouTube Music", kind: .openWebsite, icon: .youTubeMusic, color: .white, label: "YouTube Music", target: "https://music.youtube.com/"),
        .init(id: "pomodoro", title: "Pomodoro", kind: .pomodoro, icon: .pomodoro, color: .gold, label: "Pomodoro", target: ""),
        .init(id: "settings", title: "Deck Settings", kind: .settings, icon: .settings, color: .steel, label: "Settings", target: ""),
        .init(id: "dashboard", title: "Dashboard", kind: .dashboard, icon: .dashboard, color: .green, label: "Dashboard", target: ""),
        .init(id: "agent", title: "Agent Tasks", kind: .agent, icon: .agent, color: .blue, label: "Agent", target: ""),
        .init(id: "custom-app", title: "Custom application", kind: .openApplication, icon: .customApplication, color: .teal, label: "My App", target: "Application Name"),
        .init(id: "custom-url", title: "Custom website", kind: .openWebsite, icon: .customWebsite, color: .coral, label: "Website", target: "https://example.com"),
        .init(id: "empty", title: "Empty", kind: .empty, icon: .none, color: .charcoal, label: "", target: "")
    ]
}

enum DeckButtonConfigurationError: LocalizedError {
    case invalid(String)

    var errorDescription: String? {
        switch self {
        case .invalid(let message): return message
        }
    }
}
