/// GPX 1.1 export, with temperature, cadence and speed in the Garmin
/// TrackPointExtension (read by Strava, Garmin Connect, Komoot and others).
public enum GPX {
    /// One GPX document holding `tracks` (usually one day each).
    public static func document(_ tracks: [Track], creator: String = "Spinix") -> String {
        var out = """
        <?xml version="1.0" encoding="UTF-8"?>
        <gpx version="1.1" creator="\(escape(creator))" \
        xmlns="http://www.topografix.com/GPX/1/1" \
        xmlns:gpxtpx="http://www.garmin.com/xmlschemas/TrackPointExtension/v2" \
        xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" \
        xsi:schemaLocation="http://www.topografix.com/GPX/1/1 http://www.topografix.com/GPX/1/1/gpx.xsd \
        http://www.garmin.com/xmlschemas/TrackPointExtension/v2 http://www.garmin.com/xmlschemas/TrackPointExtensionv2.xsd">

        """
        if let first = tracks.lazy.flatMap({ $0.segments.joined() }).first {
            out += "  <metadata><time>\(UTCTime.iso8601(first.unixTime))</time></metadata>\n"
        }
        for track in tracks {
            write(track, to: &out)
        }
        out += "</gpx>\n"
        return out
    }

    private static func write(_ track: Track, to out: inout String) {
        // SpinTX reports cadence 0 without a sensor; leave it out unless the ride has some.
        let hasCadence = track.segments.joined().contains { ($0.cadenceRpm ?? 0) > 0 }

        out += "  <trk>\n    <name>\(track.day)</name>\n    <type>cycling</type>\n"
        for segment in track.segments {
            out += "    <trkseg>\n"
            for point in segment {
                out += "      <trkpt lat=\"\(UTCTime.fixed(point.latitudeDeg, decimals: 5))\""
                    + " lon=\"\(UTCTime.fixed(point.longitudeDeg, decimals: 5))\">"
                if let altitude = point.altitudeM {
                    out += "<ele>\(UTCTime.fixed(altitude, decimals: 1))</ele>"
                }
                out += "<time>\(UTCTime.iso8601(point.unixTime))</time>"

                var ext = ""
                if let temperature = point.temperatureC {
                    ext += "<gpxtpx:atemp>\(UTCTime.fixed(temperature, decimals: 1))</gpxtpx:atemp>"
                }
                if hasCadence, let cadence = point.cadenceRpm {
                    ext += "<gpxtpx:cad>\(cadence)</gpxtpx:cad>"
                }
                if let speed = point.gpsSpeedKmh {
                    ext += "<gpxtpx:speed>\(UTCTime.fixed(speed / 3.6, decimals: 2))</gpxtpx:speed>"
                }
                if !ext.isEmpty {
                    out += "<extensions><gpxtpx:TrackPointExtension>\(ext)</gpxtpx:TrackPointExtension></extensions>"
                }
                out += "</trkpt>\n"
            }
            out += "    </trkseg>\n"
        }
        out += "  </trk>\n"
    }

    private static func escape(_ text: String) -> String {
        var out = ""
        for c in text {
            switch c {
                case "&": out += "&amp;"
                case "<": out += "&lt;"
                case ">": out += "&gt;"
                case "\"": out += "&quot;"
                case "'": out += "&apos;"
                default: out.append(c)
            }
        }
        return out
    }
}
