import Foundation

enum LoopScheduleError: LocalizedError, Equatable {
    case invalidInterval
    case invalidTime
    case missingWeekday
    case dateHasPassed

    var errorDescription: String? {
        switch self {
        case .invalidInterval: return "The hourly interval must be between 1 and 24 hours."
        case .invalidTime: return "Choose a valid hour and minute."
        case .missingWeekday: return "Choose at least one weekday."
        case .dateHasPassed: return "The one-shot date must be in the future."
        }
    }
}

enum LoopScheduleCalculator {
    static func validate(_ schedule: LoopSchedule, now: Date = Date()) throws {
        switch schedule {
        case .hourly(let everyHours, let minute):
            guard (1...24).contains(everyHours) else {
                throw LoopScheduleError.invalidInterval
            }
            guard (0...59).contains(minute) else {
                throw LoopScheduleError.invalidTime
            }
        case .daily(let hour, let minute):
            try validateTime(hour: hour, minute: minute)
        case .weekdays(let days, let hour, let minute):
            try validateTime(hour: hour, minute: minute)
            guard !days.isEmpty,
                  days.allSatisfy({ (1...7).contains($0) }) else {
                throw LoopScheduleError.missingWeekday
            }
        case .once(let date):
            guard date > now else { throw LoopScheduleError.dateHasPassed }
        }
    }

    static func nextDate(
        after date: Date,
        schedule: LoopSchedule,
        calendar: Calendar = .current
    ) -> Date? {
        switch schedule {
        case .hourly(let everyHours, let minute):
            guard (1...24).contains(everyHours), (0...59).contains(minute),
                  let hourStart = calendar.dateInterval(of: .hour, for: date)?.start,
                  var candidate = calendar.date(
                    bySetting: .minute,
                    value: minute,
                    of: hourStart
                  ) else { return nil }
            if candidate <= date {
                candidate = calendar.date(
                    byAdding: .hour,
                    value: everyHours,
                    to: candidate
                ) ?? candidate
            }
            return candidate

        case .daily(let hour, let minute):
            guard (0...23).contains(hour), (0...59).contains(minute) else {
                return nil
            }
            return calendar.nextDate(
                after: date,
                matching: DateComponents(hour: hour, minute: minute),
                matchingPolicy: .nextTime,
                repeatedTimePolicy: .first,
                direction: .forward
            )

        case .weekdays(let days, let hour, let minute):
            guard !days.isEmpty,
                  (0...23).contains(hour),
                  (0...59).contains(minute) else { return nil }
            return Set(days).compactMap { weekday in
                calendar.nextDate(
                    after: date,
                    matching: DateComponents(
                        hour: hour,
                        minute: minute,
                        weekday: weekday
                    ),
                    matchingPolicy: .nextTime,
                    repeatedTimePolicy: .first,
                    direction: .forward
                )
            }.min()

        case .once(let runDate):
            return runDate > date ? runDate : nil
        }
    }

    static func nextDateAfterMissedRun(
        scheduledDate: Date,
        now: Date,
        schedule: LoopSchedule,
        calendar: Calendar = .current
    ) -> Date? {
        var cursor = scheduledDate
        for _ in 0..<10_000 {
            guard let next = nextDate(
                after: cursor,
                schedule: schedule,
                calendar: calendar
            ) else { return nil }
            if next > now { return next }
            cursor = next
        }
        return nextDate(after: now, schedule: schedule, calendar: calendar)
    }

    private static func validateTime(hour: Int, minute: Int) throws {
        guard (0...23).contains(hour), (0...59).contains(minute) else {
            throw LoopScheduleError.invalidTime
        }
    }
}
