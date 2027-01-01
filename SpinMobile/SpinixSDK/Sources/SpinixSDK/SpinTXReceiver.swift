/// Turns the values SpinTX sends over BLE (notifications or indications, in order) into
/// messages. Protocol: SpinTX core/ble_protocol.h.
///
/// Every value holds whole lines. Live lines come once per second while subscribed.
/// After the GET_GPS command the recorded track comes as "BEGIN\n", its lines, then
/// "END\n"; live lines pause meanwhile. Command replies are lines with a ':'.
public struct SpinTXReceiver: Sendable {
    public enum Message: Equatable, Sendable {
        /// A live line, without its newline. Apply it to `BikeValues`.
        case live(String)
        /// The recorded track started arriving.
        case trackStarted
        /// The whole recorded track, in the track file format (see `TrackFile`).
        case track(String)
        /// Wheel size stored on SpinTX: reply to `SpinTXCommand.getWheel` / `.setWheel`.
        case wheel(circumferenceMm: Int)
        /// Reply to `SpinTXCommand.clearTrack`: whether the track was deleted.
        case trackCleared(Bool)
        /// Firmware version, e.g. "1.0": reply to `SpinTXCommand.getVersion`.
        case version(String)
        /// Battery of SpinTX, nil if it has none: sent after subscribing, when it
        /// changes, and as reply to `SpinTXCommand.getBattery`.
        case battery(SpinTXBattery?)
    }

    private var pending: [UInt8] = []  // after the last '\n'
    private var track: [UInt8]?        // between BEGIN and END

    public init() {}

    /// Bytes received so far of the recorded track, for progress.
    public var trackBytesReceived: Int {
        track?.count ?? 0
    }

    public mutating func receive<Bytes: Sequence>(_ bytes: Bytes) -> [Message] where Bytes.Element == UInt8 {
        var messages: [Message] = []
        for byte in bytes {
            guard byte == UInt8(ascii: "\n") else {
                pending.append(byte)
                continue
            }
            let line = pending
            pending.removeAll(keepingCapacity: true)

            if track != nil {
                if line == Self.end {
                    messages.append(.track(String(decoding: track!, as: UTF8.self)))
                    track = nil
                } else {
                    track!.append(contentsOf: line)
                    track!.append(byte)
                }
            } else if line == Self.begin {
                track = []
                messages.append(.trackStarted)
            } else if line.starts(with: Self.wheelPrefix) {
                let text = String(decoding: line.dropFirst(Self.wheelPrefix.count), as: UTF8.self)
                if let diameter = Double(text) {
                    messages.append(.wheel(circumferenceMm: Wheel.circumferenceMm(diameterM: diameter)))
                }
            } else if line.starts(with: Self.clearPrefix) {
                messages.append(.trackCleared(line.dropFirst(Self.clearPrefix.count).elementsEqual(Self.ok)))
            } else if line.starts(with: Self.versionPrefix) {
                messages.append(.version(String(decoding: line.dropFirst(Self.versionPrefix.count), as: UTF8.self)))
            } else if line.starts(with: Self.batteryPrefix) {
                let text = String(decoding: line.dropFirst(Self.batteryPrefix.count), as: UTF8.self)
                if text == "-" {
                    messages.append(.battery(nil))
                } else if let battery = SpinTXBattery(text) {
                    messages.append(.battery(battery))
                }
            } else if !line.isEmpty {
                messages.append(.live(String(decoding: line, as: UTF8.self)))
            }
        }
        return messages
    }

    /// Call when the connection is lost: drops partial lines and an unfinished track.
    public mutating func reset() {
        pending.removeAll()
        track = nil
    }

    private static let begin = Array("BEGIN".utf8)
    private static let end = Array("END".utf8)
    private static let wheelPrefix = Array("WHEEL:".utf8)
    private static let clearPrefix = Array("CLEAR:".utf8)
    private static let ok = Array("OK".utf8)
    private static let versionPrefix = Array("VERSION:".utf8)
    private static let batteryPrefix = Array("BATTERY:".utf8)
}

/// Battery level and charging state of SpinTX.
public struct SpinTXBattery: Equatable, Sendable {
    public enum State: String, Sendable {
        case discharging = "DISCHARGING"
        case charging = "CHARGING"
        /// On USB, not charging.
        case full = "FULL"
    }

    /// 0...100, estimated from the voltage.
    public var percent: Int
    public var state: State

    public init(percent: Int, state: State) {
        self.percent = percent
        self.state = state
    }

    /// "85,CHARGING"
    init?(_ text: String) {
        let parts = text.split(separator: ",", omittingEmptySubsequences: false)
        guard parts.count == 2,
                let percent = Int(parts[0]), (0...100).contains(percent),
                let state = State(rawValue: String(parts[1])) else {
            return nil
        }
        self.init(percent: percent, state: state)
    }
}
