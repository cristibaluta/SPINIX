/// FIT (Garmin's binary activity format) export of a ride, holding everything SpinTX
/// records. What FIT has no field for (humidity, wheel speed, tenths of a degree, SpinTX
/// battery) goes in developer fields, which Strava and others skip.
public enum FIT {
    /// Unix time of the FIT epoch, 1989-12-31T00:00:00Z.
    static let epoch: Int64 = 631_065_600

    /// An activity file with one ride.
    public static func activity(_ track: Track) -> [UInt8] {
        let points = track.segments.joined()
        let stats = RideStats(track)
        // SpinTX reports cadence and wheel speed 0 without a sensor; leave them out unless the ride has some.
        let hasCadence = points.contains { ($0.cadenceRpm ?? 0) > 0 }
        let hasWheelSpeed = points.contains { ($0.wheelSpeedKmh ?? 0) > 0 }
        let hasTemperature = points.contains { $0.temperatureC != nil }
        let hasHumidity = points.contains { $0.humidityPct != nil }
        let hasPressure = points.contains { $0.pressureHpa != nil }
        let hasBattery = points.contains { $0.batteryPct != nil }
        let hasHeading = points.contains { $0.headingDeg != nil }

        let start = timestamp(stats.startTime)
        let end = timestamp(stats.endTime)
        var writer = Writer()

        // file_id: an activity, made by a "development" manufacturer
        writer.message(0, 0, [
            Field(0, Base.enumeration, UInt8(4)),
            Field(1, Base.uint16, UInt16(255)),
            Field(2, Base.uint16, UInt16(1)),
            Field(4, Base.uint32, start),
        ])

        var developerFields: [(number: UInt8, type: UInt8, name: String, units: String)] = []
        if hasHumidity { developerFields.append((Developer.humidity, Base.uint8, "humidity", "%")) }
        if hasWheelSpeed { developerFields.append((Developer.wheelSpeed, Base.float32, "wheel_speed", "m/s")) }
        if hasTemperature { developerFields.append((Developer.temperature, Base.float32, "temperature_precise", "C")) }
        if hasBattery { developerFields.append((Developer.battery, Base.uint8, "spintx_battery", "%")) }
        if hasHeading { developerFields.append((Developer.heading, Base.uint16, "heading", "deg")) }
        if !developerFields.isEmpty {
            // developer_data_id, then a field_description for each field
            writer.message(1, 207, [
                Field(1, bytes: Array("SpinixRideData01".utf8)),
                Field(3, Base.uint8, UInt8(0)),
            ])
            for field in developerFields {
                writer.message(2, 206, [
                    Field(0, Base.uint8, UInt8(0)),
                    Field(1, Base.uint8, field.number),
                    Field(2, Base.uint8, field.type),
                    Field(3, string: field.name),
                    Field(8, string: field.units),
                ])
            }
        }

        // Each segment is a timer start ... stop
        func timerEvent(_ type: UInt8, _ unixTime: Int64) {
            writer.message(3, 21, [
                Field(253, Base.uint32, timestamp(unixTime)),
                Field(0, Base.enumeration, UInt8(0)),
                Field(1, Base.enumeration, type),
            ])
        }

        var distanceM = 0.0
        var timerSeconds: Int64 = 0
        for segment in track.segments {
            guard let first = segment.first, let last = segment.last else { continue }
            timerSeconds += max(0, last.unixTime - first.unixTime)
            timerEvent(0, first.unixTime)
            var previous = first
            for point in segment {
                // Same rule as RideStats
                let seconds = point.unixTime - previous.unixTime
                let meters = RideStats.distanceM(previous, point)
                if seconds > 0, meters / Double(seconds) * 3.6 >= RideStats.movingSpeedKmh {
                    distanceM += meters
                }
                previous = point

                var fields = [
                    Field(253, Base.uint32, timestamp(point.unixTime)),
                    Field(0, Base.sint32, semicircles(point.latitudeDeg)),
                    Field(1, Base.sint32, semicircles(point.longitudeDeg)),
                    Field(5, Base.uint32, scaled(distanceM, 100) as UInt32?),
                    Field(78, Base.uint32, scaled(point.altitudeM.map { $0 + 500 }, 5) as UInt32?),
                    Field(73, Base.uint32, scaled(point.gpsSpeedKmh, 1000 / 3.6) as UInt32?),
                    Field(13, Base.sint8, scaled(point.temperatureC) as Int8?),
                ]
                if hasCadence {
                    fields.append(Field(4, Base.uint8, point.cadenceRpm.flatMap { UInt8(exactly: $0) }))
                }
                if hasPressure {
                    fields.append(Field(91, Base.uint32, scaled(point.pressureHpa, 100) as UInt32?))
                }
                let developer = developerFields.map { field in
                    switch field.number {
                    case Developer.humidity:
                        Field(field.number, field.type, point.humidityPct.flatMap { UInt8(exactly: $0) })
                    case Developer.wheelSpeed:
                        Field(field.number, field.type, point.wheelSpeedKmh.map { Float($0 / 3.6).bitPattern })
                    case Developer.battery:
                        Field(field.number, field.type, point.batteryPct.flatMap { UInt8(exactly: $0) })
                    case Developer.heading:
                        Field(field.number, field.type, point.headingDeg.flatMap { UInt16(exactly: $0) })
                    default:
                        Field(field.number, field.type, point.temperatureC.map { Float($0).bitPattern })
                    }
                }
                writer.message(4, 20, fields, developer: developer)
            }
            timerEvent(4, last.unixTime)
        }

        let elapsedMs: UInt32? = scaled(Double(stats.endTime - stats.startTime), 1000)
        let timerMs: UInt32? = scaled(Double(timerSeconds), 1000)
        let totalCm: UInt32? = scaled(stats.distanceM, 100)
        // What lap and session share: time range, totals, sport cycling
        let totals = [
            Field(253, Base.uint32, end),
            Field(254, Base.uint16, UInt16(0)),
            Field(2, Base.uint32, start),
            Field(7, Base.uint32, elapsedMs),
            Field(8, Base.uint32, timerMs),
            Field(9, Base.uint32, totalCm),
        ]
        writer.message(5, 19, totals + [
            Field(0, Base.enumeration, UInt8(9)),
            Field(1, Base.enumeration, UInt8(1)),
            Field(25, Base.enumeration, UInt8(2)),
        ])
        writer.message(6, 18, totals + [
            Field(0, Base.enumeration, UInt8(8)),
            Field(1, Base.enumeration, UInt8(1)),
            Field(5, Base.enumeration, UInt8(2)),
            Field(6, Base.enumeration, UInt8(0)),
            Field(14, Base.uint16, scaled(stats.averageSpeedKmh, 1000 / 3.6) as UInt16?),
            Field(15, Base.uint16, scaled(stats.maxSpeedKmh, 1000 / 3.6) as UInt16?),
            Field(18, Base.uint8, stats.averageCadenceRpm.flatMap { UInt8(exactly: $0) }),
            Field(22, Base.uint16, scaled(stats.climbM) as UInt16?),
            Field(57, Base.sint8, scaled(stats.averageTemperatureC) as Int8?),
            Field(25, Base.uint16, UInt16(0)),
            Field(26, Base.uint16, UInt16(1)),
        ])
        // activity: one session, recorded manually
        writer.message(7, 34, [
            Field(253, Base.uint32, end),
            Field(0, Base.uint32, timerMs),
            Field(1, Base.uint16, UInt16(1)),
            Field(2, Base.enumeration, UInt8(0)),
            Field(3, Base.enumeration, UInt8(26)),
            Field(4, Base.enumeration, UInt8(1)),
        ])
        return writer.file()
    }

    /// Developer field numbers.
    enum Developer {
        static let humidity: UInt8 = 0
        static let wheelSpeed: UInt8 = 1
        static let temperature: UInt8 = 2
        static let battery: UInt8 = 3
        static let heading: UInt8 = 4
    }

    /// CRC-16 of the file header and of the whole file.
    static func crc(_ bytes: some Sequence<UInt8>) -> UInt16 {
        let table: [UInt16] = [0x0000, 0xCC01, 0xD801, 0x1400, 0xF001, 0x3C00, 0x2800, 0xE401,
                               0xA001, 0x6C00, 0x7800, 0xB401, 0x5000, 0x9C01, 0x8801, 0x4400]
        var crc: UInt16 = 0
        for byte in bytes {
            for nibble in [byte & 0x0F, byte >> 4] {
                let tmp = table[Int(crc & 0x0F)]
                crc = (crc >> 4) ^ tmp ^ table[Int(nibble)]
            }
        }
        return crc
    }

    private enum Base {
        static let enumeration: UInt8 = 0x00
        static let sint8: UInt8 = 0x01
        static let uint8: UInt8 = 0x02
        static let string: UInt8 = 0x07
        static let byte: UInt8 = 0x0D
        static let uint16: UInt8 = 0x84
        static let sint32: UInt8 = 0x85
        static let uint32: UInt8 = 0x86
        static let float32: UInt8 = 0x88
    }

    private struct Field {
        let number: UInt8
        let type: UInt8
        let bytes: [UInt8]

        /// nil is written as the type's "invalid" value, the largest one.
        init<T: FixedWidthInteger>(_ number: UInt8, _ type: UInt8, _ value: T?) {
            self.number = number
            self.type = type
            bytes = FIT.littleEndian(value ?? T.max)
        }

        init(_ number: UInt8, string: String) {
            self.number = number
            type = Base.string
            bytes = Array(string.utf8) + [0]
        }

        init(_ number: UInt8, bytes: [UInt8]) {
            self.number = number
            type = Base.byte
            self.bytes = bytes
        }
    }

    /// Builds the data records. A message is preceded by its definition when that changed.
    private struct Writer {
        private var records: [UInt8] = []
        private var definitions = [[UInt8]](repeating: [], count: 16)

        mutating func message(_ local: UInt8, _ global: UInt16, _ fields: [Field], developer: [Field] = []) {
            var definition: [UInt8] = [0, 0]  // reserved, little endian
            definition += FIT.littleEndian(global)
            definition.append(UInt8(fields.count))
            for field in fields {
                definition += [field.number, UInt8(field.bytes.count), field.type]
            }
            if !developer.isEmpty {
                definition.append(UInt8(developer.count))
                for field in developer {
                    definition += [field.number, UInt8(field.bytes.count), 0]  // developer data index
                }
            }
            if definition != definitions[Int(local)] {
                records.append(0x40 | (developer.isEmpty ? 0 : 0x20) | local)
                records += definition
                definitions[Int(local)] = definition
            }
            records.append(local)
            for field in fields { records += field.bytes }
            for field in developer { records += field.bytes }
        }

        /// Header, records and CRC.
        func file() -> [UInt8] {
            var out: [UInt8] = [14, 0x20]  // header size, protocol 2.0 (for developer fields)
            out += FIT.littleEndian(UInt16(2132))  // profile version
            out += FIT.littleEndian(UInt32(records.count))
            out += Array(".FIT".utf8)
            out += FIT.littleEndian(FIT.crc(out))
            out += records
            out += FIT.littleEndian(FIT.crc(out))
            return out
        }
    }

    private static func littleEndian<T: FixedWidthInteger>(_ value: T) -> [UInt8] {
        withUnsafeBytes(of: value.littleEndian) { Array($0) }
    }

    /// nil when out of range.
    private static func scaled<T: FixedWidthInteger>(_ value: Double?, _ scale: Double = 1) -> T? {
        value.flatMap { T(exactly: ($0 * scale).rounded()) }
    }

    private static func timestamp(_ unixTime: Int64) -> UInt32? {
        UInt32(exactly: unixTime - epoch)
    }

    /// FIT angles: 2^31 semicircles are 180 degrees.
    private static func semicircles(_ degrees: Double) -> Int32? {
        scaled(degrees, 2_147_483_648 / 180)
    }
}
