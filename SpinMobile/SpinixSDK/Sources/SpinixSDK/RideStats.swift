// Trigonometry comes from the platform C library (libm), present on every target.
#if canImport(Darwin)
import Darwin
#elseif canImport(Glibc)
import Glibc
#elseif canImport(Android)
import Android
#elseif canImport(Musl)
import Musl
#endif

/// Totals for one ride, the same on every platform.
public struct RideStats: Hashable, Codable, Sendable {
    /// UTC, Unix seconds.
    public var startTime: Int64
    public var endTime: Int64
    public var pointCount: Int
    /// Counted while moving, so GPS wander while stopped doesn't add up.
    public var distanceM: Double
    /// Time spent above `movingSpeedKmh`.
    public var movingSeconds: Int64
    public var maxSpeedKmh: Double?
    /// Total ascent, ignoring changes under `climbThresholdM` (GPS altitude noise).
    public var climbM: Double
    public var averageTemperatureC: Double?
    /// While pedalling (cadence above 0).
    public var averageCadenceRpm: Int?

    public static let movingSpeedKmh = 2.0
    public static let climbThresholdM = 3.0

    public var averageSpeedKmh: Double? {
        movingSeconds > 0 ? distanceM / Double(movingSeconds) * 3.6 : nil
    }

    public init(_ track: Track) {
        let points = track.segments.joined()
        startTime = points.first?.unixTime ?? 0
        endTime = points.last?.unixTime ?? 0
        pointCount = points.count
        distanceM = 0
        movingSeconds = 0
        climbM = 0

        for segment in track.segments {
            var climbBase = segment.first?.altitudeM
            for (a, b) in zip(segment, segment.dropFirst()) {
                let seconds = b.unixTime - a.unixTime
                let meters = Self.distanceM(a, b)
                if seconds > 0, meters / Double(seconds) * 3.6 >= Self.movingSpeedKmh {
                    distanceM += meters
                    movingSeconds += seconds
                }
                if let altitude = b.altitudeM {
                    let base = climbBase ?? altitude
                    if altitude - base >= Self.climbThresholdM {
                        climbM += altitude - base
                        climbBase = altitude
                    } else if base - altitude >= Self.climbThresholdM || climbBase == nil {
                        climbBase = altitude
                    }
                }
            }
        }

        maxSpeedKmh = points.compactMap(\.gpsSpeedKmh).max()
        let temperatures = points.compactMap(\.temperatureC)
        averageTemperatureC = temperatures.isEmpty ? nil : temperatures.reduce(0, +) / Double(temperatures.count)
        let cadences = points.compactMap(\.cadenceRpm).filter { $0 > 0 }
        averageCadenceRpm = cadences.isEmpty ? nil : cadences.reduce(0, +) / cadences.count
    }

    /// Great-circle distance (haversine, mean Earth radius).
    public static func distanceM(_ a: TrackPoint, _ b: TrackPoint) -> Double {
        let radians = Double.pi / 180
        let dLat = (b.latitudeDeg - a.latitudeDeg) * radians
        let dLon = (b.longitudeDeg - a.longitudeDeg) * radians
        let h = sin(dLat / 2) * sin(dLat / 2)
            + cos(a.latitudeDeg * radians) * cos(b.latitudeDeg * radians) * sin(dLon / 2) * sin(dLon / 2)
        return 2 * 6_371_008.8 * asin(min(1, h.squareRoot()))
    }
}
