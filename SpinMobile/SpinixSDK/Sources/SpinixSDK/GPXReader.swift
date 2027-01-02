extension GPX {
    /// Reads the tracks of a GPX document, as written by `document(_:)`. Other GPX files
    /// work too: waypoints and routes are ignored, and so are points without a time,
    /// unless `plannedSpeedKmh` is set: then they get times as if ridden at that steady
    /// speed, starting at the document's metadata time (route planners leave times out).
    /// A track named like "2026-12-27" gets that day, others the UTC day of their first point.
    /// Wheel speed isn't in GPX, so it comes back nil.
    public static func tracks(from text: String, plannedSpeedKmh: Double? = nil) -> [Track] {
        var reader = GPXReader(Array(text.utf8))
        return reader.read(plannedSpeedKmh: plannedSpeedKmh)
    }
}

/// A small scanner for the GPX subset above; no XML library, to stay portable.
private struct GPXReader {
    private let b: [UInt8]
    private var i = 0

    init(_ bytes: [UInt8]) {
        b = bytes
    }

    private struct Tag {
        /// Without namespace prefix; "/trkpt" for a closing tag.
        var name: String
        var attributes: [String: String]
        var selfClosing: Bool
    }

    mutating func read(plannedSpeedKmh: Double?) -> [Track] {
        var tracks: [Track] = []
        var inTrack = false
        var name: String?
        var segments: [[TrackPoint]] = []
        var point: TrackPoint?
        var time: Int64?
        var metadataTime: Int64?
        /// Time of the last planned point, in seconds with fraction.
        var plannedClock: (time: Double, point: TrackPoint)?

        while let tag = nextTag() {
            switch tag.name {
            case "time" where !inTrack && metadataTime == nil:
                metadataTime = UTCTime.unixTime(iso8601: Substring(text()))
            case "trk":
                inTrack = true
                name = nil
                segments = []
            case "/trk":
                segments.removeAll { $0.isEmpty }
                if inTrack, let first = segments.first?.first {
                    let day = name.flatMap(CalendarDay.init) ?? CalendarDay(unixTime: first.unixTime, utcOffsetSeconds: 0)
                    tracks.append(Track(day: day, segments: segments))
                }
                inTrack = false
            case "name" where inTrack && point == nil:
                name = text()
            case "trkseg" where inTrack:
                segments.append([])
            case "trkpt" where !segments.isEmpty:
                point = nil
                time = nil
                if let lat = tag.attributes["lat"].flatMap(Double.init),
                   let lon = tag.attributes["lon"].flatMap(Double.init), !tag.selfClosing {
                    point = TrackPoint(unixTime: 0, latitudeDeg: lat, longitudeDeg: lon)
                }
            case "/trkpt":
                if var finished = point, let time {
                    finished.unixTime = time
                    segments[segments.count - 1].append(finished)
                } else if var finished = point, let speed = plannedSpeedKmh, speed > 0 {
                    var clock = Double(metadataTime ?? FIT.epoch)  // FIT can't hold earlier times
                    if let last = plannedClock {
                        clock = last.time + RideStats.distanceM(last.point, finished) / (speed / 3.6)
                    }
                    finished.unixTime = Int64(clock.rounded())
                    finished.gpsSpeedKmh = finished.gpsSpeedKmh ?? speed
                    plannedClock = (clock, finished)
                    segments[segments.count - 1].append(finished)
                }
                point = nil
            case "ele" where point != nil:
                point?.altitudeM = Double(text())
            case "time" where point != nil:
                time = UTCTime.unixTime(iso8601: Substring(text()))
            case "atemp" where point != nil:
                point?.temperatureC = Double(text())
            case "cad" where point != nil:
                point?.cadenceRpm = Int(text())
            case "speed" where point != nil:
                point?.gpsSpeedKmh = Double(text()).map { $0 * 3.6 }
            default:
                break
            }
        }
        return tracks
    }

    /// The next element tag; skips the XML declaration, comments and doctype.
    private mutating func nextTag() -> Tag? {
        while i < b.count {
            guard b[i] == UInt8(ascii: "<") else {
                i += 1
                continue
            }
            let start = i + 1
            guard let end = b[start...].firstIndex(of: UInt8(ascii: ">")) else {
                return nil
            }
            i = end + 1
            guard start < end, b[start] != UInt8(ascii: "?"), b[start] != UInt8(ascii: "!") else {
                continue
            }
            return parseTag(b[start..<end])
        }
        return nil
    }

    private func parseTag(_ bytes: ArraySlice<UInt8>) -> Tag {
        var j = bytes.startIndex
        let closing = bytes[j] == UInt8(ascii: "/")

        if closing {
            j += 1
        }
        let nameStart = j
        while j < bytes.endIndex, !isSpace(bytes[j]), bytes[j] != UInt8(ascii: "/") {
            j += 1
        }
        var name = localName(bytes[nameStart..<j])
        if closing {
            name = "/" + name
        }

        var attributes: [String: String] = [:]

        while j < bytes.endIndex {
            while j < bytes.endIndex, isSpace(bytes[j]) {
                j += 1
            }
            let keyStart = j
            while j < bytes.endIndex, bytes[j] != UInt8(ascii: "="), !isSpace(bytes[j]) {
                j += 1
            }
            let key = localName(bytes[keyStart..<j])
            while j < bytes.endIndex, bytes[j] != UInt8(ascii: "\""), bytes[j] != UInt8(ascii: "'") {
                j += 1
            }
            guard j < bytes.endIndex else {
                break
            }
            let quote = bytes[j]
            let valueStart = j + 1
            guard let valueEnd = bytes[valueStart...].firstIndex(of: quote) else {
                break
            }
            attributes[key] = unescape(String(decoding: bytes[valueStart..<valueEnd], as: UTF8.self))
            j = valueEnd + 1
        }
        let selfClosing = bytes.last == UInt8(ascii: "/")

        return Tag(name: name, attributes: attributes, selfClosing: selfClosing)
    }

    /// Text up to the next tag.
    private func text() -> String {
        let end = b[i...].firstIndex(of: UInt8(ascii: "<")) ?? b.count
        var text = unescape(String(decoding: b[i..<end], as: UTF8.self))
        while let c = text.first, c.isWhitespace {
            text.removeFirst()
        }
        while let c = text.last, c.isWhitespace {
            text.removeLast()
        }
        return text
    }

    private func localName(_ bytes: ArraySlice<UInt8>) -> String {
        let local = bytes.lastIndex(of: UInt8(ascii: ":")).map { bytes[($0 + 1)...] } ?? bytes
        return String(decoding: local, as: UTF8.self)
    }

    private func isSpace(_ c: UInt8) -> Bool {
        c == 32 || c == 9 || c == 10 || c == 13
    }

    private func unescape(_ text: String) -> String {
        guard text.contains("&") else {
            return text
        }
        var out = ""
        var entity: String?

        for c in text {
            if c == "&" {
                entity = ""
            } else if c == ";", let name = entity {
                switch name {
                    case "amp": out += "&"
                    case "lt": out += "<"
                    case "gt": out += ">"
                    case "quot": out += "\""
                    case "apos": out += "'"
                    default: out += "&\(name);"
                }
                entity = nil
            } else if entity != nil {
                entity!.append(c)
            } else {
                out.append(c)
            }
        }

        if let entity {
            out += "&" + entity
        }

        return out
    }
}
