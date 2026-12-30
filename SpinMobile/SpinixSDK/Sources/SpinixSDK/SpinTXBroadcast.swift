/// Live values SpinTX broadcasts in its BLE advertising for SpinRX, no connection needed
/// (SPINIX shared/spinix_broadcast.h). nil: SpinTX marked the value unavailable.
public struct SpinTXBroadcast: Equatable, Sendable {
    /// UTC, Unix seconds.
    public var unixTime: Int64?
    public var wheelSpeedKmh: Double
    public var cadenceRpm: Int
    public var gpsSpeedKmh: Double?
    public var altitudeM: Int?
    public var temperatureC: Double?
    public var humidityPct: Int?
    public var pressureHpa: Double?
    public var heartRate: Int?
    /// Distance, ascent and descent since SpinTX started.
    public var distanceM: Int
    public var ascentM: Int
    public var descentM: Int

    private static let companyID = 0xFFFF
    private static let version: UInt8 = 2
    private static let payloadLength = 27

    /// `manufacturerData` starts with the company id, as CoreBluetooth gives it.
    /// nil if it isn't a SpinTX broadcast.
    public init?<Bytes: Sequence>(manufacturerData: Bytes) where Bytes.Element == UInt8 {
        let data = Array(manufacturerData)
        // A longer payload is accepted: new fields are only ever appended.
        guard data.count >= 2 + Self.payloadLength else { return nil }

        func u16(_ offset: Int) -> Int { Int(data[offset]) | Int(data[offset + 1]) << 8 }
        guard u16(0) == Self.companyID else { return nil }

        let p = 2  // start of the payload
        guard data[p] == UInt8(ascii: "S"), data[p + 1] == Self.version else { return nil }
        func i16(_ offset: Int) -> Int { Int(Int16(truncatingIfNeeded: u16(p + offset))) }

        let flags = data[p + 6]
        let gps = flags & 0x01 != 0
        let time = flags & 0x02 != 0
        let env = flags & 0x04 != 0
        let baro = flags & 0x08 != 0
        let hr = flags & 0x10 != 0

        unixTime = time ? Int64(u16(p + 2)) | Int64(u16(p + 4)) << 16 : nil
        wheelSpeedKmh = Double(u16(p + 7)) / 10
        cadenceRpm = Int(data[p + 9])
        gpsSpeedKmh = gps ? Double(u16(p + 10)) / 10 : nil
        altitudeM = gps ? i16(12) : nil
        temperatureC = env ? Double(i16(14)) / 10 : nil
        humidityPct = env ? Int(data[p + 16]) : nil
        pressureHpa = baro ? Double(u16(p + 17)) / 10 : nil
        heartRate = hr ? Int(data[p + 19]) : nil
        distanceM = u16(p + 20) | Int(data[p + 22]) << 16
        ascentM = u16(p + 23)
        descentM = u16(p + 25)
    }
}
