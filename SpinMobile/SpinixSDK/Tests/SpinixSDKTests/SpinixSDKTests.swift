import XCTest
@testable import SpinixSDK

final class SpinixSDKTests: XCTestCase {

    // Examples from SpinTX core/track_line.h
    func testLiveLines() {
        var v = BikeValues()
        v.apply(line: "T1798365600 X21.22571 Y45.75372 Z92.4 V18.3 S18.1 C82 E21.4 H48 P1013.2 B87 D274")
        XCTAssertEqual(v.batteryPct, 87)
        XCTAssertEqual(v.headingDeg, 274)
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

    func testVersionAndClear() {
        XCTAssertEqual(SpinTXCommand.getVersion.text, "GET_VERSION")
        XCTAssertEqual(SpinTXCommand.clearTrack.text, "CLEAR_TRACK")
        var r = SpinTXReceiver()
        XCTAssertEqual(r.receive(Array("VERSION:1.0\nCLEAR:OK\nCLEAR:FAILED\nT-\n".utf8)),
                       [.version("1.0"), .trackCleared(true), .trackCleared(false), .live("T-")])
    }

    func testBattery() {
        XCTAssertEqual(SpinTXCommand.getBattery.text, "GET_BATTERY")
        var r = SpinTXReceiver()
        XCTAssertEqual(r.receive(Array("BATTERY:85,CHARGING\nBATTERY:100,FULL\nBATTERY:0,DISCHARGING\nBATTERY:-\n".utf8)),
                       [.battery(SpinTXBattery(percent: 85, state: .charging)),
                        .battery(SpinTXBattery(percent: 100, state: .full)),
                        .battery(SpinTXBattery(percent: 0, state: .discharging)),
                        .battery(nil)])
        XCTAssertEqual(r.receive(Array("BATTERY:101,FULL\nBATTERY:5\nBATTERY:5,X\n".utf8)), [])
    }

    func testBroadcast() {
        // Written by spinix_broadcast_encode() (SPINIX shared/spinix_broadcast.c)
        var ride: [UInt8] = [
            0xFF, 0xFF, 0x53, 0x03, 0x00, 0x13, 0xA0, 0xE1, 0x30, 0x6B, 0xB5, 0x00, 0x52, 0xB7, 0x00, 0xF4,
            0xFF, 0x78, 0x40, 0xE2, 0x01, 0x59, 0x01, 0x2C, 0x01,
        ]
        guard case .ride(let r)? = SpinTXBroadcast(manufacturerData: ride) else { return XCTFail("no ride") }
        XCTAssertEqual(r.unixTime, 1_798_365_600)
        XCTAssertEqual(r.wheelSpeedKmh, 18.1)
        XCTAssertEqual(r.cadenceRpm, 82)
        XCTAssertEqual(r.gpsSpeedKmh, 18.3)
        XCTAssertEqual(r.altitudeM, -12)
        XCTAssertEqual(r.heartRate, 120)
        XCTAssertEqual(r.distanceM, 123_456)
        XCTAssertEqual(r.ascentM, 345)
        XCTAssertEqual(r.descentM, 300)

        var status: [UInt8] = [0xFF, 0xFF, 0x53, 0x03, 0x01, 0x2C, 0xCA, 0xFF, 0x30, 0x94, 0x27, 0x55, 0x01]
        guard case .status(let s)? = SpinTXBroadcast(manufacturerData: status) else { return XCTFail("no status") }
        XCTAssertEqual(s.temperatureC, -5.4)
        XCTAssertEqual(s.humidityPct, 48)
        XCTAssertEqual(s.pressureHpa, 1013.2)
        XCTAssertEqual(s.battery, SpinTXBattery(percent: 85, state: .charging))

        ride[5] = 0  // no group is valid
        guard case .ride(let none)? = SpinTXBroadcast(manufacturerData: ride) else { return XCTFail("no ride") }
        XCTAssertNil(none.unixTime)
        XCTAssertNil(none.gpsSpeedKmh)
        XCTAssertNil(none.altitudeM)
        XCTAssertNil(none.heartRate)
        status[5] = 0
        XCTAssertEqual(SpinTXBroadcast(manufacturerData: status),
                       .status(.init(temperatureC: nil, humidityPct: nil, pressureHpa: nil, battery: nil)))

        XCTAssertNotNil(SpinTXBroadcast(manufacturerData: ride + [0]))  // appended field
        XCTAssertNil(SpinTXBroadcast(manufacturerData: ride.dropLast()))
        XCTAssertNil(SpinTXBroadcast(manufacturerData: status.dropLast()))
        ride[3] = 2  // other version
        XCTAssertNil(SpinTXBroadcast(manufacturerData: ride))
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

    func testGPXRoundTrip() {
        let day = CalendarDay(year: 2026, month: 12, day: 27)
        let track = Track(day: day, segments: [
            [
                TrackPoint(unixTime: 1_798_365_600, latitudeDeg: 45.75372, longitudeDeg: 21.22571, altitudeM: 92.4,
                           gpsSpeedKmh: 18.0, cadenceRpm: 80, temperatureC: 21.4),
                TrackPoint(unixTime: 1_798_365_601, latitudeDeg: 45.7538, longitudeDeg: 21.2259, cadenceRpm: 0),
            ],
            [TrackPoint(unixTime: 1_798_365_700, latitudeDeg: -0.5, longitudeDeg: -1.25, altitudeM: -3)],
        ])
        XCTAssertEqual(GPX.tracks(from: GPX.document([track])), [track])

        // Other writers: namespace prefixes, offsets, fractions, entities, untimed points
        let other = """
        <?xml version="1.0"?><!-- x > y --><gpx><wpt lat="1" lon="2"><time>2026-01-01T00:00:00Z</time></wpt>
        <trk><name>Morning &amp; ride</name><trkseg>
        <trkpt lon='21.5' lat='45.5'><ele>100</ele><time>2026-12-27T12:00:00.250+02:00</time>
        <extensions><ns3:TrackPointExtension><ns3:atemp>5</ns3:atemp><ns3:hr>120</ns3:hr></ns3:TrackPointExtension></extensions></trkpt>
        <trkpt lat="45.6" lon="21.6"/><trkpt lat="45.7" lon="21.7"></trkpt>
        </trkseg></trk></gpx>
        """
        XCTAssertEqual(GPX.tracks(from: other), [Track(day: day, segments: [[
            TrackPoint(unixTime: 1_798_365_600, latitudeDeg: 45.5, longitudeDeg: 21.5, altitudeM: 100, temperatureC: 5),
        ]])])

        XCTAssertEqual(CalendarDay("2026-12-27"), day)
        XCTAssertNil(CalendarDay("2026-13-01"))
        XCTAssertNil(CalendarDay("27.12.2026"))

        // Planned route without times: 0.001° latitude ≈ 111.2 m at 20 km/h ≈ 20 s apart
        let route = """
        <gpx><metadata><time>2026-03-25T08:24:26Z</time></metadata><trk><name>route1</name><trkseg>
        <trkpt lat="45.000" lon="21"><ele>456</ele></trkpt><trkpt lat="45.001" lon="21"></trkpt>
        </trkseg></trk></gpx>
        """
        XCTAssertEqual(GPX.tracks(from: route), [])
        let planned = GPX.tracks(from: route, plannedSpeedKmh: 20)
        XCTAssertEqual(planned.first?.day.description, "2026-03-25")
        XCTAssertEqual(planned.first?.segments.first?.map(\.unixTime), [1_774_427_066, 1_774_427_086])
        XCTAssertEqual(planned.first?.segments.first?.first?.gpsSpeedKmh, 20)
    }

    func testFITRoundTrip() {
        let day = CalendarDay(year: 2026, month: 12, day: 27)
        let track = Track(day: day, segments: [
            [
                TrackPoint(unixTime: 1_798_365_600, latitudeDeg: 45.75372, longitudeDeg: 21.22571, altitudeM: 92.4,
                           gpsSpeedKmh: 18.1, wheelSpeedKmh: 17.9, cadenceRpm: 80, temperatureC: 21.4,
                           humidityPct: 48, pressureHpa: 1013.2, batteryPct: 87, headingDeg: 274),
                TrackPoint(unixTime: 1_798_365_601, latitudeDeg: 45.7538, longitudeDeg: 21.2259, cadenceRpm: 0),
            ],
            [TrackPoint(unixTime: 1_798_365_700, latitudeDeg: -0.5, longitudeDeg: -1.25, altitudeM: -3,
                        temperatureC: -5.5)],
        ])
        let file = FIT.activity(track)
        XCTAssertEqual(Array(file[8..<12]), Array(".FIT".utf8))
        XCTAssertEqual(FIT.crc(file), 0)
        XCTAssertEqual(FIT.track(from: file, day: day), track)

        // No sensors: cadence and wheel speed 0 are left out
        let bare = Track(day: day, segments: [[
            TrackPoint(unixTime: 1_798_365_600, latitudeDeg: 45, longitudeDeg: 21, wheelSpeedKmh: 0, cadenceRpm: 0),
        ]])
        XCTAssertEqual(FIT.track(from: FIT.activity(bare), day: day), Track(day: day, segments: [[
            TrackPoint(unixTime: 1_798_365_600, latitudeDeg: 45, longitudeDeg: 21),
        ]]))

        var damaged = file
        damaged[file.count / 2] ^= 1
        XCTAssertNil(FIT.track(from: damaged, day: day))
        XCTAssertNil(FIT.track(from: Array(file.dropLast()), day: day))
        XCTAssertNil(FIT.track(from: [], day: day))
    }

    func testRideStats() {
        // 0.001° of latitude ≈ 111.2 m; 10 s apart = 40 km/h
        func point(_ t: Int64, _ lat: Double, _ alt: Double) -> TrackPoint {
            TrackPoint(unixTime: t, latitudeDeg: lat, longitudeDeg: 21, altitudeM: alt, gpsSpeedKmh: 40,
                       cadenceRpm: t == 0 ? 0 : 90, temperatureC: 20)
        }
        let track = Track(day: CalendarDay(year: 2026, month: 12, day: 27), segments: [
            [point(0, 45.000, 100), point(10, 45.001, 102), point(20, 45.002, 105),
             point(30, 45.002, 104), point(40, 45.003, 100)],  // stopped from 20 to 30 s
            [point(100, 46.000, 200)],
        ])
        let stats = RideStats(track)
        XCTAssertEqual(stats.startTime, 0)
        XCTAssertEqual(stats.endTime, 100)
        XCTAssertEqual(stats.pointCount, 6)
        XCTAssertEqual(stats.distanceM, 333.6, accuracy: 0.5)  // not across the gap
        XCTAssertEqual(stats.movingSeconds, 30)
        XCTAssertEqual(stats.averageSpeedKmh!, 40.0, accuracy: 0.1)
        XCTAssertEqual(stats.climbM, 5)  // 100 -> 105; +2 alone is noise
        XCTAssertEqual(stats.maxSpeedKmh, 40)
        XCTAssertEqual(stats.averageTemperatureC, 20)
        XCTAssertEqual(stats.averageCadenceRpm, 90)
    }
}
