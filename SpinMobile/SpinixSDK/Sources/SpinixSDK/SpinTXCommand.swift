/// Commands the phone writes to SpinTX (SpinTX core/ble_protocol.h).
public enum SpinTXCommand: Equatable, Sendable {
    public enum LedColor: Sendable {
        case red, green, blue
    }

    /// Recorded track; arrives as `SpinTXReceiver.Message.trackStarted`, then `.track`.
    case getTrack
    /// Deletes the recorded track; arrives as `SpinTXReceiver.Message.trackCleared`.
    case clearTrack
    /// Firmware version; arrives as `SpinTXReceiver.Message.version`.
    case getVersion
    /// Wheel size stored on SpinTX; arrives as `SpinTXReceiver.Message.wheel`.
    case getWheel
    /// Stores the wheel size on SpinTX, which replies like `getWheel`.
    /// `circumferenceMm` must be in `Wheel.circumferenceRangeMm`.
    case setWheel(circumferenceMm: Int)
    case setLed(LedColor)
    /// Battery level and state; arrives as `SpinTXReceiver.Message.battery`.
    case getBattery

    /// Bytes to write to the characteristic.
    public var bytes: [UInt8] {
        Array(text.utf8)
    }

    var text: String {
        switch self {
            case .getTrack: "GET_GPS"
            case .clearTrack: "CLEAR_TRACK"
            case .getVersion: "GET_VERSION"
            case .getWheel: "GET_WHEEL"
            case .setWheel(let mm): "SET_WHEEL:" + UTCTime.fixed(Wheel.diameterM(circumferenceMm: mm), decimals: 4)
            case .setLed(.red): "SET_RED"
            case .setLed(.green): "SET_GREEN"
            case .setLed(.blue): "SET_BLUE"
            case .getBattery: "GET_BATTERY"
        }
    }
}

/// SpinTX stores the wheel diameter; the app shows the circumference.
public enum Wheel {
    /// Circumferences SpinTX accepts (diameter 0.3 .. 1.5 m, exclusive).
    public static let circumferenceRangeMm = 943...4712

    static func diameterM(circumferenceMm: Int) -> Double {
        Double(circumferenceMm) / 1000 / Double.pi
    }

    static func circumferenceMm(diameterM: Double) -> Int {
        Int((diameterM * Double.pi * 1000).rounded())
    }
}
