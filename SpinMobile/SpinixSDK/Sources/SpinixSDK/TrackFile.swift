/// One position from the track file.
public struct TrackPoint: Equatable, Sendable {
    /// UTC, Unix seconds.
    public var unixTime: Int64
    public var latitudeDeg: Double
    public var longitudeDeg: Double
    public var altitudeM: Double?
    public var gpsSpeedKmh: Double?
    public var wheelSpeedKmh: Double?
    public var cadenceRpm: Int?
    public var temperatureC: Double?
    public var humidityPct: Int?
    public var pressureHpa: Double?
    public var batteryPct: Int?
    /// Magnetic heading, degrees.
    public var headingDeg: Int?

    public init(unixTime: Int64, latitudeDeg: Double, longitudeDeg: Double, altitudeM: Double? = nil,
                gpsSpeedKmh: Double? = nil, wheelSpeedKmh: Double? = nil, cadenceRpm: Int? = nil,
                temperatureC: Double? = nil, humidityPct: Int? = nil, pressureHpa: Double? = nil,
                batteryPct: Int? = nil, headingDeg: Int? = nil) {
        self.unixTime = unixTime
        self.latitudeDeg = latitudeDeg
        self.longitudeDeg = longitudeDeg
        self.altitudeM = altitudeM
        self.gpsSpeedKmh = gpsSpeedKmh
        self.wheelSpeedKmh = wheelSpeedKmh
        self.cadenceRpm = cadenceRpm
        self.temperatureC = temperatureC
        self.humidityPct = humidityPct
        self.pressureHpa = pressureHpa
        self.batteryPct = batteryPct
        self.headingDeg = headingDeg
    }

    /// nil without time or position.
    public init?(_ values: BikeValues) {
        guard let time = values.unixTime, let lat = values.latitudeDeg, let lon = values.longitudeDeg else {
            return nil
        }
        self.init(unixTime: time, latitudeDeg: lat, longitudeDeg: lon, altitudeM: values.altitudeM,
                  gpsSpeedKmh: values.gpsSpeedKmh, wheelSpeedKmh: values.wheelSpeedKmh,
                  cadenceRpm: values.cadenceRpm, temperatureC: values.temperatureC,
                  humidityPct: values.humidityPct, pressureHpa: values.pressureHpa,
                  batteryPct: values.batteryPct, headingDeg: values.headingDeg)
    }
}

/// The positions recorded on one day.
public struct Track: Equatable, Sendable {
    public var day: CalendarDay
    /// Unbroken runs of positions; a new one starts after the GPS fix was lost.
    public var segments: [[TrackPoint]]

    public init(day: CalendarDay, segments: [[TrackPoint]]) {
        self.day = day
        self.segments = segments
    }
}

/// The SpinTX track file (track.txt): track lines, one per second, as in `BikeValues`.
public enum TrackFile {
    /// Splits the file into one track per day. A day starts at midnight at
    /// `utcOffsetSeconds` from UTC (pass the phone's time zone offset for local days).
    /// Lines without time or position are skipped; an unfinished last line (no newline,
    /// e.g. power lost while writing) is ignored.
    public static func tracksByDay(_ text: String, utcOffsetSeconds: Int = 0) -> [Track] {
        var lines = text.split(separator: "\n", omittingEmptySubsequences: false)
        lines.removeLast()  // after the last newline: empty, or an unfinished line

        var values = BikeValues()
        var tracks: [Track] = []
        var trackIndex: [CalendarDay: Int] = [:]
        var current: (day: CalendarDay, segmentOpen: Bool)?

        for line in lines {
            values.apply(line: line)
            guard let point = TrackPoint(values) else {
                current?.segmentOpen = false
                continue
            }
            let day = CalendarDay(unixTime: point.unixTime, utcOffsetSeconds: utcOffsetSeconds)
            if current?.day != day {
                current = (day, false)
            }
            let index: Int
            if let existing = trackIndex[day] {
                index = existing
            } else {
                index = tracks.count
                trackIndex[day] = index
                tracks.append(Track(day: day, segments: []))
            }
            if current?.segmentOpen != true {
                tracks[index].segments.append([])
                current?.segmentOpen = true
            }
            tracks[index].segments[tracks[index].segments.count - 1].append(point)
        }
        return tracks.sorted { $0.day < $1.day }
    }
}
