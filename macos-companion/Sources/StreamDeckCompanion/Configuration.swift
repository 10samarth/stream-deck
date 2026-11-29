import Foundation

enum TemperatureUnit: String, CaseIterable, Identifiable, Sendable {
    case celsius
    case fahrenheit

    var id: Self { self }
    var openMeteoValue: String { rawValue }
    var protocolValue: Character { self == .fahrenheit ? "F" : "C" }
    var displayName: String { self == .fahrenheit ? "Fahrenheit" : "Celsius" }
}

struct CompanionConfiguration: Equatable, Sendable {
    let portPath: String?
    let latitude: Double?
    let longitude: Double?
    let temperatureUnit: TemperatureUnit
    let localStatusEnabled: Bool
    let localStatusPort: UInt16
    let localStatusExtensionID: String
    let localStatusPairingKey: String

    static func validated(
        automaticPort: Bool,
        portPath: String,
        weatherEnabled: Bool,
        latitude: String,
        longitude: String,
        temperatureUnit: TemperatureUnit,
        localStatusEnabled: Bool = false,
        localStatusPort: String = "3977",
        localStatusExtensionID: String = "",
        localStatusPairingKey: String = ""
    ) throws -> CompanionConfiguration {
        let trimmedPort = portPath.trimmingCharacters(in: .whitespacesAndNewlines)
        if !automaticPort && trimmedPort.isEmpty {
            throw ConfigurationError.missingPort
        }

        var parsedLatitude: Double?
        var parsedLongitude: Double?
        if weatherEnabled {
            let trimmedLatitude = latitude.trimmingCharacters(in: .whitespacesAndNewlines)
            let trimmedLongitude = longitude.trimmingCharacters(in: .whitespacesAndNewlines)
            guard let value = Double(trimmedLatitude), (-90...90).contains(value) else {
                throw ConfigurationError.invalidLatitude
            }
            parsedLatitude = value
            guard let value = Double(trimmedLongitude), (-180...180).contains(value) else {
                throw ConfigurationError.invalidLongitude
            }
            parsedLongitude = value
        }

        let parsedStatusPort = UInt16(localStatusPort)
        if localStatusEnabled {
            guard let parsedStatusPort, parsedStatusPort >= 1024 else {
                throw ConfigurationError.invalidStatusPort
            }
            guard localStatusExtensionID.count == 32,
                  localStatusExtensionID.utf8.allSatisfy({ (97...112).contains($0) }) else {
                throw ConfigurationError.invalidExtensionID
            }
            guard (32...64).contains(localStatusPairingKey.count),
                  localStatusPairingKey.utf8.allSatisfy({
                      (48...57).contains($0) || (97...102).contains($0) || (65...70).contains($0)
                  }) else {
                throw ConfigurationError.invalidPairingKey
            }
        }

        return CompanionConfiguration(
            portPath: automaticPort ? nil : trimmedPort,
            latitude: parsedLatitude,
            longitude: parsedLongitude,
            temperatureUnit: temperatureUnit,
            localStatusEnabled: localStatusEnabled,
            localStatusPort: parsedStatusPort ?? 3977,
            localStatusExtensionID: localStatusExtensionID,
            localStatusPairingKey: localStatusPairingKey
        )
    }
}

enum ConfigurationError: LocalizedError {
    case missingPort
    case invalidLatitude
    case invalidLongitude
    case invalidStatusPort
    case invalidExtensionID
    case invalidPairingKey

    var errorDescription: String? {
        switch self {
        case .missingPort:
            return "Enter a serial device path or enable automatic detection."
        case .invalidLatitude:
            return "Latitude must be a number from -90 through 90."
        case .invalidLongitude:
            return "Longitude must be a number from -180 through 180."
        case .invalidStatusPort:
            return "Local status port must be from 1024 through 65535."
        case .invalidExtensionID:
            return "Enter the installed Chrome extension's 32-character ID."
        case .invalidPairingKey:
            return "Generate a 32–64 character hexadecimal pairing key."
        }
    }
}
