import Foundation

struct WeatherReading {
    let temperatureTenths: Int
    let unit: TemperatureUnit
    let code: Int
    let description: String
}

struct WeatherClient: Sendable {
    private struct Response: Decodable {
        struct Current: Decodable {
            let temperature: Double
            let weatherCode: Int

            enum CodingKeys: String, CodingKey {
                case temperature = "temperature_2m"
                case weatherCode = "weather_code"
            }
        }

        let current: Current
    }

    let latitude: Double
    let longitude: Double
    let unit: TemperatureUnit

    func fetch() async throws -> WeatherReading {
        var components = URLComponents(
            string: "https://api.open-meteo.com/v1/forecast"
        )!
        components.queryItems = [
            URLQueryItem(name: "latitude", value: String(latitude)),
            URLQueryItem(name: "longitude", value: String(longitude)),
            URLQueryItem(
                name: "current",
                value: "temperature_2m,weather_code"
            ),
            URLQueryItem(name: "temperature_unit", value: unit.openMeteoValue),
            URLQueryItem(name: "timezone", value: "auto")
        ]
        guard let url = components.url else {
            throw WeatherError.invalidURL
        }

        var request = URLRequest(url: url)
        request.timeoutInterval = 15
        let (data, response) = try await URLSession.shared.data(for: request)
        guard let httpResponse = response as? HTTPURLResponse,
              (200..<300).contains(httpResponse.statusCode) else {
            throw WeatherError.badResponse
        }

        let result = try JSONDecoder().decode(Response.self, from: data)
        return WeatherReading(
            temperatureTenths: Int((result.current.temperature * 10).rounded()),
            unit: unit,
            code: result.current.weatherCode,
            description: description(for: result.current.weatherCode)
        )
    }

    private func description(for code: Int) -> String {
        switch code {
        case 0: return "CLEAR"
        case 1: return "MOSTLY CLEAR"
        case 2: return "PARTLY CLOUDY"
        case 3: return "OVERCAST"
        case 45, 48: return "FOG"
        case 51, 53, 55: return "DRIZZLE"
        case 56, 57: return "FREEZING DRIZZLE"
        case 61, 63, 65: return "RAIN"
        case 66, 67: return "FREEZING RAIN"
        case 71, 73, 75, 77: return "SNOW"
        case 80, 81, 82: return "RAIN SHOWERS"
        case 85, 86: return "SNOW SHOWERS"
        case 95, 96, 99: return "THUNDERSTORM"
        default: return "WEATHER"
        }
    }
}

enum WeatherError: Error {
    case invalidURL
    case badResponse
}
