/// A calendar day.
public struct CalendarDay: Hashable, Comparable, Codable, Sendable, LosslessStringConvertible {
    public let year: Int
    public let month: Int  // 1...12
    public let day: Int    // 1...31

    public init(year: Int, month: Int, day: Int) {
        self.year = year
        self.month = month
        self.day = day
    }

    /// Parses "2026-12-27".
    public init?(_ description: String) {
        let parts = description.split(separator: "-", omittingEmptySubsequences: false)
        guard parts.count == 3, parts[0].count == 4, parts[1].count == 2, parts[2].count == 2,
              let year = Int(parts[0]), let month = Int(parts[1]), let day = Int(parts[2]),
              (1...12).contains(month), (1...31).contains(day) else {
            return nil
        }
        self.init(year: year, month: month, day: day)
    }

    /// The day containing `unixTime` shifted by `utcOffsetSeconds`.
    public init(unixTime: Int64, utcOffsetSeconds: Int) {
        let (days, _) = UTCTime.split(unixTime + Int64(utcOffsetSeconds))
        (year, month, day) = UTCTime.civil(fromDays: days)
    }

    /// "2026-12-27"
    public var description: String {
        "\(UTCTime.pad(year, 4))-\(UTCTime.pad(month, 2))-\(UTCTime.pad(day, 2))"
    }

    public static func < (a: CalendarDay, b: CalendarDay) -> Bool {
        (a.year, a.month, a.day) < (b.year, b.month, b.day)
    }
}

/// Calendar math and text formatting without Foundation.
enum UTCTime {
    /// Whole days since 1970-01-01 and seconds into that day.
    static func split(_ unixTime: Int64) -> (days: Int64, seconds: Int64) {
        let days = unixTime >= 0 ? unixTime / 86_400 : (unixTime - 86_399) / 86_400
        return (days, unixTime - days * 86_400)
    }

    /// http://howardhinnant.github.io/date_algorithms.html#civil_from_days
    static func civil(fromDays days: Int64) -> (year: Int, month: Int, day: Int) {
        let z = days + 719_468
        let era = (z >= 0 ? z : z - 146_096) / 146_097
        let doe = z - era * 146_097
        let yoe = (doe - doe / 1460 + doe / 36524 - doe / 146_096) / 365
        let doy = doe - (365 * yoe + yoe / 4 - yoe / 100)
        let mp = (5 * doy + 2) / 153
        let day = doy - (153 * mp + 2) / 5 + 1
        let month = mp < 10 ? mp + 3 : mp - 9
        let year = yoe + era * 400 + (month <= 2 ? 1 : 0)

        return (Int(year), Int(month), Int(day))
    }

    /// Inverse of `civil(fromDays:)`.
    static func days(fromCivil year: Int, _ month: Int, _ day: Int) -> Int64 {
        let y = Int64(month <= 2 ? year - 1 : year)
        let era = (y >= 0 ? y : y - 399) / 400
        let yoe = y - era * 400
        let mp = Int64(month > 2 ? month - 3 : month + 9)
        let doy = (153 * mp + 2) / 5 + Int64(day) - 1
        let doe = yoe * 365 + yoe / 4 - yoe / 100 + doy

        return era * 146_097 + doe - 719_468
    }

    /// Parses "2026-12-27T10:00:00Z", also with fractional seconds or a "+02:00" offset.
    static func unixTime(iso8601 text: Substring) -> Int64? {
        let b = Array(text.utf8)
        func number(_ from: Int, _ count: Int) -> Int? {
            guard from + count <= b.count else { return nil }
            var value = 0
            for c in b[from..<from + count] {
                guard c >= 48, c <= 57 else { return nil }
                value = value * 10 + Int(c - 48)
            }
            return value
        }
        guard b.count >= 19, b[4] == 45, b[7] == 45, b[10] == 84 || b[10] == 116, b[13] == 58, b[16] == 58,
              let year = number(0, 4), let month = number(5, 2), let day = number(8, 2),
              let hour = number(11, 2), let minute = number(14, 2), let second = number(17, 2) else {
            return nil
        }
        var i = 19
        if i < b.count, b[i] == 46 {  // ".123"
            i += 1
            while i < b.count, b[i] >= 48, b[i] <= 57 { i += 1 }
        }
        var offset = 0
        if i < b.count, b[i] == 43 || b[i] == 45 {  // "+02:00" / "-05:00"
            guard let h = number(i + 1, 2), let m = number(i + 4, 2) else { return nil }
            offset = (h * 3600 + m * 60) * (b[i] == 45 ? -1 : 1)
        }
        return days(fromCivil: year, month, day) * 86_400
            + Int64(hour * 3600 + minute * 60 + second - offset)
    }

    /// ISO 8601 in UTC: "2026-12-27T10:00:00Z"
    static func iso8601(_ unixTime: Int64) -> String {
        let (days, seconds) = split(unixTime)
        let (year, month, day) = civil(fromDays: days)
        let s = Int(seconds)

        return "\(pad(year, 4))-\(pad(month, 2))-\(pad(day, 2))T"
            + "\(pad(s / 3600, 2)):\(pad(s / 60 % 60, 2)):\(pad(s % 60, 2))Z"
    }

    static func pad(_ value: Int, _ width: Int) -> String {
        let digits = String(value)
        return String(repeating: "0", count: max(0, width - digits.count)) + digits
    }

    /// `value` rounded to `decimals` places: (-0.456, 2) -> "-0.46"
    static func fixed(_ value: Double, decimals: Int) -> String {
        var scale = 1.0
        for _ in 0..<decimals {
            scale *= 10
        }
        let scaled = Int64((value * scale).rounded())
        let magnitude = String(scaled.magnitude)
        let padded = String(repeating: "0", count: max(0, decimals + 1 - magnitude.count)) + magnitude
        let sign = scaled < 0 ? "-" : ""

        guard decimals > 0 else {
            return sign + padded
        }
        return sign + padded.dropLast(decimals) + "." + padded.suffix(decimals)
    }
}
