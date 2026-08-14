import Foundation
import Testing
@testable import StreamDeckCompanion

private let utcCalendar: Calendar = {
    var calendar = Calendar(identifier: .gregorian)
    calendar.timeZone = TimeZone(secondsFromGMT: 0)!
    return calendar
}()

private func utcDate(
    _ year: Int,
    _ month: Int,
    _ day: Int,
    _ hour: Int,
    _ minute: Int
) -> Date {
    utcCalendar.date(from: DateComponents(
        year: year,
        month: month,
        day: day,
        hour: hour,
        minute: minute
    ))!
}

@Test func dailyLoopAdvancesToNextOccurrence() {
    let after = utcDate(2026, 8, 13, 9, 30)
    let next = LoopScheduleCalculator.nextDate(
        after: after,
        schedule: .daily(hour: 10, minute: 15),
        calendar: utcCalendar
    )
    #expect(next == utcDate(2026, 8, 13, 10, 15))
}

@Test func weekdayLoopSkipsUnselectedDays() {
    let after = utcDate(2026, 8, 13, 12, 0)
    let next = LoopScheduleCalculator.nextDate(
        after: after,
        schedule: .weekdays(days: [2, 4], hour: 8, minute: 0),
        calendar: utcCalendar
    )
    #expect(next == utcDate(2026, 8, 17, 8, 0))
}

@Test func missedRunsCollapseToOneAndKeepSchedulePhase() {
    let scheduled = utcDate(2026, 8, 13, 8, 0)
    let now = utcDate(2026, 8, 13, 17, 0)
    let next = LoopScheduleCalculator.nextDateAfterMissedRun(
        scheduledDate: scheduled,
        now: now,
        schedule: .hourly(everyHours: 4, minute: 0),
        calendar: utcCalendar
    )
    #expect(next == utcDate(2026, 8, 13, 20, 0))
}
