extension FIT {
    /// Reads back a ride written by `activity(_:)`. nil if the file is damaged or has no
    /// positions. It doesn't read every FIT file (no compressed timestamps, and developer
    /// fields are taken to be the ones written here).
    public static func track(from bytes: [UInt8], day: CalendarDay) -> Track? {
        guard bytes.count >= 14, bytes[0] >= 12, Array(bytes[8..<12]) == Array(".FIT".utf8) else { return nil }
        let headerSize = Int(bytes[0])
        let end = headerSize + Int(number(bytes[4..<8], bigEndian: false))
        guard end + 2 <= bytes.count, crc(bytes[0..<end + 2]) == 0 else { return nil }

        struct Definition {
            var global: UInt32
            var bigEndian: Bool
            var fields: [(number: UInt8, size: Int, developer: Bool)]
        }
        var definitions: [UInt8: Definition] = [:]
        var segments: [[TrackPoint]] = []
        var i = headerSize

        func take(_ count: Int) -> [UInt8]? {
            guard count <= end - i else { return nil }
            defer { i += count }
            return Array(bytes[i..<i + count])
        }

        while i < end {
            guard let header = take(1)?[0], header & 0x80 == 0 else { return nil }
            let local = header & 0x0F

            if header & 0x40 != 0 {  // definition
                guard let fixed = take(5) else { return nil }
                let bigEndian = fixed[1] == 1
                var definition = Definition(global: number(fixed[2..<4], bigEndian: bigEndian),
                                            bigEndian: bigEndian, fields: [])
                var count = Int(fixed[4])
                for developer in [false, true] {
                    if developer {
                        guard header & 0x20 != 0 else { break }
                        guard let byte = take(1) else { return nil }
                        count = Int(byte[0])
                    }
                    for _ in 0..<count {
                        guard let field = take(3) else { return nil }
                        definition.fields.append((field[0], Int(field[1]), developer))
                    }
                }
                definitions[local] = definition
                continue
            }

            guard let definition = definitions[local] else { return nil }
            var values: [UInt8: UInt32] = [:]
            var developerValues: [UInt8: UInt32] = [:]
            for field in definition.fields {
                guard let raw = take(field.size) else { return nil }
                guard field.size <= 4 else { continue }
                let value = number(raw[...], bigEndian: definition.bigEndian)
                if field.developer {
                    developerValues[field.number] = value
                } else {
                    values[field.number] = value
                }
            }

            switch definition.global {
            case 21 where values[0] == 0 && values[1] == 0:  // timer start
                segments.append([])
            case 20:  // record
                guard let point = point(values, developerValues) else { continue }
                if segments.isEmpty { segments.append([]) }
                segments[segments.count - 1].append(point)
            default:
                break
            }
        }

        segments.removeAll { $0.isEmpty }
        return segments.isEmpty ? nil : Track(day: day, segments: segments)
    }

    private static func point(_ values: [UInt8: UInt32], _ developer: [UInt8: UInt32]) -> TrackPoint? {
        func valid(_ value: UInt32?, _ invalid: UInt32 = .max) -> UInt32? {
            value == invalid ? nil : value
        }
        func rounded(_ value: Double, _ steps: Double) -> Double {
            (value * steps).rounded() / steps
        }
        func degrees(_ value: UInt32) -> Double {
            rounded(Double(Int32(bitPattern: value)) * 180 / 2_147_483_648, 1_000_000)
        }
        func float(_ value: UInt32) -> Double {
            Double(Float(bitPattern: value))
        }

        guard let time = valid(values[253]),
              let latitude = valid(values[0], 0x7FFF_FFFF),
              let longitude = valid(values[1], 0x7FFF_FFFF) else {
            return nil
        }
        var point = TrackPoint(unixTime: Int64(time) + epoch,
                               latitudeDeg: degrees(latitude), longitudeDeg: degrees(longitude))
        point.altitudeM = valid(values[78]).map { rounded(Double($0) / 5 - 500, 10) }
        point.gpsSpeedKmh = valid(values[73]).map { rounded(Double($0) * 3.6 / 1000, 10) }
        point.cadenceRpm = valid(values[4], 0xFF).map { Int($0) }
        point.temperatureC = valid(developer[Developer.temperature]).map { rounded(float($0), 10) }
            ?? valid(values[13], 0x7F).map { Double(Int8(truncatingIfNeeded: $0)) }
        point.pressureHpa = valid(values[91]).map { rounded(Double($0) / 100, 10) }
        point.humidityPct = valid(developer[Developer.humidity], 0xFF).map { Int($0) }
        point.batteryPct = valid(developer[Developer.battery], 0xFF).map { Int($0) }
        point.headingDeg = valid(developer[Developer.heading], 0xFFFF).map { Int($0) }
        point.wheelSpeedKmh = valid(developer[Developer.wheelSpeed]).map { rounded(float($0) * 3.6, 10) }
        return point
    }

    /// Up to 4 bytes as an unsigned number.
    private static func number(_ bytes: ArraySlice<UInt8>, bigEndian: Bool) -> UInt32 {
        var value: UInt32 = 0
        for byte in bigEndian ? Array(bytes) : bytes.reversed() {
            value = value << 8 | UInt32(byte)
        }
        return value
    }
}
