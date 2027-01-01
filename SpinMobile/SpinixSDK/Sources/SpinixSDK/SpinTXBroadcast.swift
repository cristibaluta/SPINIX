/// Values SpinTX broadcasts in its BLE advertising for SpinRX, no connection needed
/// (SPINIX shared/spinix_broadcast.h). There are two packets: the ride one, on air all
/// the time, and the status one, sent for a second every 30 s.
/// nil: SpinTX marked the value unavailable.
public enum SpinTXBroadcast: Equatable, Sendable {
    case ride(Ride)
    case status(Status)

    public struct Ride: Equatable, Sendable {
        /// UTC, Unix seconds.
        public var unixTime: Int64?
        public var wheelSpeedKmh: Double
        public var cadenceRpm: Int
        public var gpsSpeedKmh: Double?
        public var altitudeM: Int?
        public var heartRate: Int?
        /// Distance, ascent and descent since SpinTX started.
        public var distanceM: Int
        public var ascentM: Int
        public var descentM: Int
    }

    public struct Status: Equatable, Sendable {
        public var temperatureC: Double?
        public var humidityPct: Int?
        public var pressureHpa: Double?
        public var battery: SpinTXBattery?
    }

    private static let companyID = 0xFFFF
    private static let version: UInt8 = 3
    private static let ridePayloadLength = 23
    private static let statusPayloadLength = 11

    /// `manufacturerData` starts with the company id, as CoreBluetooth gives it.
    /// nil if it isn't a SpinTX broadcast.
    public init?<Bytes: Sequence>(manufacturerData: Bytes) where Bytes.Element == UInt8 {
        let data = Array(manufacturerData)
        let p = 2  // start of the payload
        guard data.count >= p + 4 else {
            return nil
        }

        func u16(_ offset: Int) -> Int {
            Int(data[offset]) | Int(data[offset + 1]) << 8
        }
        guard u16(0) == Self.companyID,
              data[p] == UInt8(ascii: "S"), data[p + 1] == Self.version else {
            return nil
        }
        func i16(_ offset: Int) -> Int {
            Int(Int16(truncatingIfNeeded: u16(p + offset)))
        }

        let type = data[p + 2]
        let flags = data[p + 3]
        // A longer payload is accepted: new fields are only ever appended.
        switch type {
        case 0 where data.count >= p + Self.ridePayloadLength:
            let gps = flags & 0x01 != 0
            let time = flags & 0x02 != 0
            let hr = flags & 0x10 != 0
            self = .ride(Ride(
                unixTime: time ? Int64(u16(p + 4)) | Int64(u16(p + 6)) << 16 : nil,
                wheelSpeedKmh: Double(u16(p + 8)) / 10,
                cadenceRpm: Int(data[p + 10]),
                gpsSpeedKmh: gps ? Double(u16(p + 11)) / 10 : nil,
                altitudeM: gps ? i16(13) : nil,
                heartRate: hr ? Int(data[p + 15]) : nil,
                distanceM: u16(p + 16) | Int(data[p + 18]) << 16,
                ascentM: u16(p + 19),
                descentM: u16(p + 21)))
        case 1 where data.count >= p + Self.statusPayloadLength:
            let env = flags & 0x04 != 0
            let baro = flags & 0x08 != 0
            var battery: SpinTXBattery?
            if flags & 0x20 != 0 {
                let states: [SpinTXBattery.State] = [.discharging, .charging, .full]
                let state = Int(data[p + 10])
                if state < states.count {
                    battery = SpinTXBattery(percent: Int(data[p + 9]), state: states[state])
                }
            }
            self = .status(Status(
                temperatureC: env ? Double(i16(4)) / 10 : nil,
                humidityPct: env ? Int(data[p + 6]) : nil,
                pressureHpa: baro ? Double(u16(p + 7)) / 10 : nil,
                battery: battery))
        default:
            return nil
        }
    }
}
