import Foundation

@main
struct StreamDeckCompanion {
    static func main() async {
        let configuration: Configuration
        do {
            configuration = try Configuration.parse(
                arguments: CommandLine.arguments
            )
        } catch {
            fputs("\(error)\n\n\(Configuration.usage)\n", stderr)
            return
        }

        let link = SerialDeckLink(requestedPath: configuration.portPath)
        print("Stream Deck companion running. Press Control-C to stop.")
        if configuration.latitude == nil {
            print("Weather disabled; provide --latitude and --longitude to enable it.")
        }

        async let telemetry: Void = runTelemetry(link: link)
        async let battery: Void = runBattery(link: link)
        async let weather: Void = runWeather(
            link: link,
            configuration: configuration
        )
        _ = await (telemetry, battery, weather)
    }

    private static func runTelemetry(link: SerialDeckLink) async {
        let metrics = SystemMetricsSampler()
        let calendar = Calendar.current

        while !Task.isCancelled {
            let components = calendar.dateComponents(
                [.weekday, .month, .day, .hour, .minute, .second],
                from: Date()
            )
            if let hour = components.hour,
               let minute = components.minute,
               let second = components.second {
                link.send("TIME \(hour) \(minute) \(second)")
            }
            if let weekday = components.weekday,
               let month = components.month,
               let day = components.day {
                link.send("DATE \(weekday) \(month) \(day)")
            }

            if let reading = metrics.sample() {
                let cpuTenths = Int((reading.cpuPercent * 10).rounded())
                let ramTenths = Int((reading.ramPercent * 10).rounded())
                link.send("METRICS \(cpuTenths) \(ramTenths)")
            }

            if let volume = SystemVolumeReader.read() {
                link.send(
                    "VOLUME \(volume.percent) \(volume.muted ? 1 : 0)"
                )
            }

            try? await Task.sleep(for: .seconds(1))
        }
    }

    private static func runBattery(link: SerialDeckLink) async {
        while !Task.isCancelled {
            if let percent = MacBatteryReader.readPercent() {
                link.send("BATTERY \(percent)")
            }
            try? await Task.sleep(for: .seconds(30))
        }
    }

    private static func runWeather(
        link: SerialDeckLink,
        configuration: Configuration
    ) async {
        guard let latitude = configuration.latitude,
              let longitude = configuration.longitude else {
            while !Task.isCancelled {
                try? await Task.sleep(for: .seconds(3600))
            }
            return
        }

        let client = WeatherClient(
            latitude: latitude,
            longitude: longitude,
            unit: configuration.temperatureUnit
        )
        while !Task.isCancelled {
            do {
                let reading = try await client.fetch()
                link.send(
                    "WEATHER \(reading.temperatureTenths) " +
                    "\(reading.unit.protocolValue) \(reading.code) " +
                    reading.description
                )
            } catch {
                fputs("Weather update failed: \(error)\n", stderr)
            }
            try? await Task.sleep(for: .seconds(900))
        }
    }
}
