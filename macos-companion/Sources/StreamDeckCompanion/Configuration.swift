import Foundation

enum TemperatureUnit: String {
    case celsius
    case fahrenheit

    var openMeteoValue: String { rawValue }
    var protocolValue: Character { self == .fahrenheit ? "F" : "C" }
}

struct Configuration {
    let portPath: String?
    let latitude: Double?
    let longitude: Double?
    let temperatureUnit: TemperatureUnit

    static func parse(arguments: [String]) throws -> Configuration {
        var portPath: String?
        var latitude: Double?
        var longitude: Double?
        var temperatureUnit = TemperatureUnit.celsius

        var index = 1
        while index < arguments.count {
            let argument = arguments[index]
            guard index + 1 < arguments.count else {
                throw ConfigurationError.missingValue(argument)
            }
            let value = arguments[index + 1]

            switch argument {
            case "--port":
                portPath = value
            case "--latitude":
                guard let parsed = Double(value), (-90...90).contains(parsed) else {
                    throw ConfigurationError.invalidValue(argument, value)
                }
                latitude = parsed
            case "--longitude":
                guard let parsed = Double(value), (-180...180).contains(parsed) else {
                    throw ConfigurationError.invalidValue(argument, value)
                }
                longitude = parsed
            case "--temperature-unit":
                guard let parsed = TemperatureUnit(rawValue: value.lowercased()) else {
                    throw ConfigurationError.invalidValue(argument, value)
                }
                temperatureUnit = parsed
            default:
                throw ConfigurationError.unknownArgument(argument)
            }
            index += 2
        }

        if (latitude == nil) != (longitude == nil) {
            throw ConfigurationError.incompleteLocation
        }

        return Configuration(
            portPath: portPath,
            latitude: latitude,
            longitude: longitude,
            temperatureUnit: temperatureUnit
        )
    }

    static let usage = """
    Usage: stream-deck-companion [options]

      --port /dev/cu.usbmodem...       Use an exact serial device path.
      --latitude 37.7749                Enable weather for this latitude.
      --longitude -122.4194             Enable weather for this longitude.
      --temperature-unit celsius        Use celsius or fahrenheit.

    Without --port, the companion automatically reconnects to the first
    /dev/cu.usbmodem* device. Weather remains disabled until both coordinates
    are supplied.
    """
}

enum ConfigurationError: Error, CustomStringConvertible {
    case missingValue(String)
    case invalidValue(String, String)
    case unknownArgument(String)
    case incompleteLocation

    var description: String {
        switch self {
        case .missingValue(let argument):
            return "Missing value for \(argument)."
        case .invalidValue(let argument, let value):
            return "Invalid value '\(value)' for \(argument)."
        case .unknownArgument(let argument):
            return "Unknown argument \(argument)."
        case .incompleteLocation:
            return "Weather requires both --latitude and --longitude."
        }
    }
}
