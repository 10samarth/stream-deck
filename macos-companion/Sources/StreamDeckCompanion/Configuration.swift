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

    static func validated(
        automaticPort: Bool,
        portPath: String,
        weatherEnabled: Bool,
        latitude: String,
        longitude: String,
        temperatureUnit: TemperatureUnit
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

        return CompanionConfiguration(
            portPath: automaticPort ? nil : trimmedPort,
            latitude: parsedLatitude,
            longitude: parsedLongitude,
            temperatureUnit: temperatureUnit
        )
    }
}

enum ConfigurationError: LocalizedError {
    case missingPort
    case invalidLatitude
    case invalidLongitude

    var errorDescription: String? {
        switch self {
        case .missingPort:
            return "Enter a serial device path or enable automatic detection."
        case .invalidLatitude:
            return "Latitude must be a number from -90 through 90."
        case .invalidLongitude:
            return "Longitude must be a number from -180 through 180."
        }
    }
}
