/// Values carried by SpinTX track lines (SpinTX core/track_line.h), one line per second:
///
///     T1798365600 X21.22571 Y45.75372 Z92.4 V18.3 S18.1 C82 E21.4 H48 P1013.2 B87 D274
///     T1798365601 X21.22590 Y45.75380 V18.6 S18.4
///     T1798365602 X- Y- Z- V-
///
/// A line lists only the values that changed since the previous one, so apply lines in
/// order to the same `BikeValues`. "<letter>-" means the value became unavailable.
/// nil: unavailable (no GPS fix, sensor missing) or not received yet.
public struct BikeValues: Equatable, Sendable {
    /// UTC, Unix seconds.
    public var unixTime: Int64?
    public var longitudeDeg: Double?
    public var latitudeDeg: Double?
    public var altitudeM: Double?
    public var gpsSpeedKmh: Double?
    public var wheelSpeedKmh: Double?
    public var cadenceRpm: Int?
    public var temperatureC: Double?
    public var humidityPct: Int?
    public var pressureHpa: Double?
    /// Battery of SpinTX. Its charging state comes separately, see `SpinTXBattery`.
    public var batteryPct: Int?
    /// Magnetic heading, degrees clockwise from north (0-359), from SpinTX's compass.
    public var headingDeg: Int?

    public init() {}

    /// Applies one line, without its trailing newline. Unknown letters and malformed
    /// words are skipped.
    public mutating func apply(line: String) {
        apply(line: line[...])
    }

    public mutating func apply(line: Substring) {
        for word in line.split(separator: " ") {
            guard let letter = word.first else {
                continue
            }
            let text = word.dropFirst()
            let unavailable = text == "-"

            switch letter {
                case "T": Self.set(&unixTime, text, unavailable)
                case "X": Self.set(&longitudeDeg, text, unavailable)
                case "Y": Self.set(&latitudeDeg, text, unavailable)
                case "Z": Self.set(&altitudeM, text, unavailable)
                case "V": Self.set(&gpsSpeedKmh, text, unavailable)
                case "S": Self.set(&wheelSpeedKmh, text, unavailable)
                case "C": Self.set(&cadenceRpm, text, unavailable)
                case "E": Self.set(&temperatureC, text, unavailable)
                case "H": Self.set(&humidityPct, text, unavailable)
                case "P": Self.set(&pressureHpa, text, unavailable)
                case "B": Self.set(&batteryPct, text, unavailable)
                case "D": Self.set(&headingDeg, text, unavailable)
                default: break
            }
        }
    }

    private static func set<T: LosslessStringConvertible>(_ field: inout T?,
                                                          _ text: Substring,
                                                          _ unavailable: Bool) {
        if unavailable {
            field = nil
        } else if let value = T(String(text)) {
            field = value
        }
    }
}
