import XCTest
@testable import SpinixSDK

final class SpinixSDKTests: XCTestCase {

    // Examples from SpinTX core/track_line.h
    func testLiveLines() {
        var v = BikeValues()
        v.apply(line: "T1798365600 X21.22571 Y45.75372 Z92.4 V18.3 S18.1 C82 E21.4 H48 P1013.2")
        XCTAssertEqual(v.unixTime, 1_798_365_600)
        XCTAssertEqual(v.longitudeDeg, 21.22571)
        XCTAssertEqual(v.latitudeDeg, 45.75372)
        XCTAssertEqual(v.altitudeM, 92.4)
        XCTAssertEqual(v.gpsSpeedKmh, 18.3)
        XCTAssertEqual(v.wheelSpeedKmh, 18.1)
        XCTAssertEqual(v.cadenceRpm, 82)
        XCTAssertEqual(v.temperatureC, 21.4)
        XCTAssertEqual(v.humidityPct, 48)
        XCTAssertEqual(v.pressureHpa, 1013.2)

        v.apply(line: "T1798365601 X21.22590 Y45.75380 V18.6 S18.4")
        XCTAssertEqual(v.longitudeDeg, 21.2259)
        XCTAssertEqual(v.altitudeM, 92.4)  // unchanged, kept
        XCTAssertEqual(v.wheelSpeedKmh, 18.4)

        v.apply(line: "T1798365602 X- Y- Z- V-")
        XCTAssertNil(v.longitudeDeg)
        XCTAssertNil(v.latitudeDeg)
        XCTAssertNil(v.altitudeM)
        XCTAssertNil(v.gpsSpeedKmh)
        XCTAssertEqual(v.cadenceRpm, 82)

        v.apply(line: "T- S0.0 C0 Q5 Xabc")  // unknown letter and malformed value skipped
        XCTAssertNil(v.unixTime)
        XCTAssertEqual(v.cadenceRpm, 0)
        XCTAssertNil(v.longitudeDeg)
    }

    func testReceiverSplitsChunksAndTrack() {
        var r = SpinTXReceiver()
        XCTAssertEqual(r.receive(Array("T- S0.0 C0\nT".utf8)), [.live("T- S0.0 C0")])
        XCTAssertEqual(r.receive(Array("-\nBEGIN\nT1 X1.0 Y2.0\n".utf8)), [.live("T-"), .trackStarted])
        XCTAssertEqual(r.trackBytesReceived, 13)
        XCTAssertEqual(r.receive(Array("T2\nEND\nT-\n".utf8)),
                       [.track("T1 X1.0 Y2.0\nT2\n"), .live("T-")])
    }

    func testWheel() {
        // Round trip through SpinTX's 4-decimal diameter keeps whole millimetres
        for mm in Wheel.circumferenceRangeMm {
            let sent = SpinTXCommand.setWheel(circumferenceMm: mm).text
            var r = SpinTXReceiver()
            let reply = "WHEEL:" + sent.dropFirst("SET_WHEEL:".count) + "\n"
            XCTAssertEqual(r.receive(Array(reply.utf8)), [.wheel(circumferenceMm: mm)], sent)
        }
        XCTAssertEqual(SpinTXCommand.setWheel(circumferenceMm: 2105).text, "SET_WHEEL:0.6700")
        XCTAssertEqual(SpinTXCommand.setWheel(circumferenceMm: 943).text, "SET_WHEEL:0.3002")
        XCTAssertEqual(SpinTXCommand.setWheel(circumferenceMm: 4712).text, "SET_WHEEL:1.4999")
        XCTAssertEqual(SpinTXCommand.getWheel.bytes, Array("GET_WHEEL".utf8))

        var r = SpinTXReceiver()
        XCTAssertEqual(r.receive(Array("T-\nWHEEL:0.6700\nWHEEL:x\n".utf8)), [.live("T-"), .wheel(circumferenceMm: 2105)])
    }

    func testDateMath() {
        XCTAssertEqual(UTCTime.iso8601(0), "1970-01-01T00:00:00Z")
        XCTAssertEqual(UTCTime.iso8601(1_798_365_600), "2026-12-27T10:00:00Z")
        XCTAssertEqual(UTCTime.iso8601(951_825_599), "2000-02-29T11:59:59Z")
        XCTAssertEqual(UTCTime.iso8601(-1), "1969-12-31T23:59:59Z")
        XCTAssertEqual(CalendarDay(unixTime: 1_798_412_399, utcOffsetSeconds: 0).description, "2026-12-27")
        XCTAssertEqual(CalendarDay(unixTime: 1_798_412_399, utcOffsetSeconds: 7200).description, "2026-12-28")
    }

    func testFixed() {
        XCTAssertEqual(UTCTime.fixed(45.75372, decimals: 5), "45.75372")
        XCTAssertEqual(UTCTime.fixed(-0.456, decimals: 2), "-0.46")
        XCTAssertEqual(UTCTime.fixed(-0.001, decimals: 1), "0.0")
        XCTAssertEqual(UTCTime.fixed(0.05, decimals: 2), "0.05")
        XCTAssertEqual(UTCTime.fixed(82, decimals: 0), "82")
    }

    func testTracksByDay() {
        // 2026-12-27 23:59:58 UTC, two days, a fix loss, a reboot and an unfinished last line
        let file = """
            T- S0.0 C0
            T1798415998 X21.00000 Y45.00000 Z90.0 V10.0 S0.0 C0 E5.0 H80 P1000.0
            T1798415999 X21.00010
            T1798416000 X21.00020
            T1798416001 X- Y- Z- V-
            T1798416002
            T1798416003 X21.00030 Y45.00010 Z91.0 V12.0
            T- X- Y- Z- V- S0.0 C0 E- H- P-
            T1798416010 X21.00040 Y45.00020 Z92.0 V11.0 S0.0 C0 E- H- P-
            T1798416011 X21.0

            """.dropLast()  // no newline after the last line

        let tracks = TrackFile.tracksByDay(String(file))
        XCTAssertEqual(tracks.map(\.day.description), ["2026-12-27", "2026-12-28"])
        XCTAssertEqual(tracks[0].segments.map(\.count), [2])
        XCTAssertEqual(tracks[1].segments.map(\.count), [1, 1, 1])  // after midnight, fix loss, reboot
        XCTAssertEqual(tracks[1].segments[2][0],
                       TrackPoint(unixTime: 1_798_416_010, latitudeDeg: 45.0002, longitudeDeg: 21.0004,
                                  altitudeM: 92, gpsSpeedKmh: 11, wheelSpeedKmh: 0, cadenceRpm: 0))

        // Local days at UTC+2: all on the 28th
        XCTAssertEqual(TrackFile.tracksByDay(String(file), utcOffsetSeconds: 7200).map(\.day.description),
                       ["2026-12-28"])
    }

    func testGPX() {
        let track = Track(day: CalendarDay(year: 2026, month: 12, day: 27), segments: [[
            TrackPoint(unixTime: 1_798_365_600, latitudeDeg: 45.75372, longitudeDeg: 21.22571, altitudeM: 92.4,
                       gpsSpeedKmh: 18.0, cadenceRpm: 0, temperatureC: 21.4),
            TrackPoint(unixTime: 1_798_365_601, latitudeDeg: 45.7538, longitudeDeg: 21.2259),
        ]])
        let gpx = GPX.document([track], creator: "A & B")
        XCTAssertTrue(gpx.hasPrefix("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<gpx version=\"1.1\" creator=\"A &amp; B\""))
        XCTAssertTrue(gpx.contains("http://www.topografix.com/GPX/1/1/gpx.xsd http://www.garmin.com"))
        XCTAssertTrue(gpx.contains("<metadata><time>2026-12-27T10:00:00Z</time></metadata>"))
        XCTAssertTrue(gpx.contains("<name>2026-12-27</name>"))
        XCTAssertTrue(gpx.contains(
            "<trkpt lat=\"45.75372\" lon=\"21.22571\"><ele>92.4</ele><time>2026-12-27T10:00:00Z</time>"
            + "<extensions><gpxtpx:TrackPointExtension><gpxtpx:atemp>21.4</gpxtpx:atemp>"
            + "<gpxtpx:speed>5.00</gpxtpx:speed></gpxtpx:TrackPointExtension></extensions></trkpt>\n"))
        XCTAssertTrue(gpx.contains(
            "<trkpt lat=\"45.75380\" lon=\"21.22590\"><time>2026-12-27T10:00:01Z</time></trkpt>\n"))
        XCTAssertFalse(gpx.contains("gpxtpx:cad"))  // no cadence sensor
        XCTAssertTrue(gpx.hasSuffix("  </trk>\n</gpx>\n"))
    }
}
