//
//  RideDetailView.swift
//  Spinix
//

import Charts
import MapKit
import SpinixSDK
import SwiftUI

/// One ride: route, totals, graphs, and sending it to Strava.
struct RideDetailView: View {
    let day: CalendarDay

    @Environment(RideStore.self) private var rides
    @Environment(StravaClient.self) private var strava
    @State private var route: Route?
    @State private var gpxURL: URL?

    /// The ride prepared for drawing.
    struct Route {
        var segments: [[CLLocationCoordinate2D]]
        var samples: [Sample]
        var hasCadence: Bool
    }

    struct Sample: Identifiable {
        var id: Int
        var time: Date
        /// Lines aren't drawn across GPS gaps.
        var segment: Int
        var altitudeM: Double?
        var speedKmh: Double?
        var cadenceRpm: Double?
    }

    var body: some View {
        if let ride = rides.ride(day) {
            ScrollView {
                VStack(spacing: 16) {
                    map
                    stats(ride.stats)
                    if let route {
                        chart("Altitude", unit: "m", color: .green, \.altitudeM, route)
                        chart("Speed", unit: "km/h", color: .blue, \.speedKmh, route)
                        if route.hasCadence {
                            chart("Cadence", unit: "rpm", color: .purple, \.cadenceRpm, route)
                        }
                    }
                    stravaCard(ride)
                }
                .padding()
            }
            .background(Color(.systemGroupedBackground))
            .navigationTitle(ride.date.formatted(.dateTime.day().month().year()))
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                Menu("Export", systemImage: "square.and.arrow.up") {
                    ShareLink("FIT file", item: rides.fitURL(day))
                    if let gpxURL {
                        ShareLink("GPX file", item: gpxURL)
                    }
                }
            }
            .task {
                guard let track = await rides.track(day) else { return }
                route = await Task.detached { Self.prepare(track) }.value
                gpxURL = await rides.exportGPX(track)
            }
        } else {
            ContentUnavailableView("Ride not found", systemImage: "bicycle")
        }
    }

    // MARK: Map

    @ViewBuilder
    private var map: some View {
        Group {
            if let route {
                Map(initialPosition: .automatic) {
                    ForEach(route.segments.indices, id: \.self) { index in
                        MapPolyline(coordinates: route.segments[index])
                            .stroke(.orange, lineWidth: 4)
                    }
                    if let start = route.segments.first?.first {
                        Marker("Start", systemImage: "flag.fill", coordinate: start)
                            .tint(.green)
                    }
                    if let finish = route.segments.last?.last {
                        Marker("Finish", systemImage: "flag.checkered", coordinate: finish)
                            .tint(.red)
                    }
                }
                .mapControls {
                    MapCompass()
                    MapScaleView()
                }
            } else {
                ProgressView()
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
                    .card()
            }
        }
        .frame(height: 320)
        .clipShape(RoundedRectangle(cornerRadius: 16))
    }

    // MARK: Totals

    private func stats(_ stats: RideStats) -> some View {
        LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], spacing: 12) {
            ValueCard(title: "Distance", symbol: "point.topleft.down.to.point.bottomright.curvepath",
                      value: (stats.distanceM / 1000).formatted(.number.precision(.fractionLength(1))), unit: "km")
            ValueCard(title: "Moving time", symbol: "timer",
                      value: Duration.seconds(stats.movingSeconds).formatted(.time(pattern: .hourMinuteSecond)), unit: "")
            ValueCard(title: "Avg speed", symbol: "speedometer",
                      value: format(stats.averageSpeedKmh), unit: "km/h")
            ValueCard(title: "Max speed", symbol: "hare",
                      value: format(stats.maxSpeedKmh), unit: "km/h")
            ValueCard(title: "Climb", symbol: "mountain.2",
                      value: stats.climbM.formatted(.number.precision(.fractionLength(0))), unit: "m")
            ValueCard(title: "Temperature", symbol: "thermometer.medium",
                      value: format(stats.averageTemperatureC), unit: "°C")
            if let cadence = stats.averageCadenceRpm {
                ValueCard(title: "Avg cadence", symbol: "arrow.triangle.2.circlepath",
                          value: "\(cadence)", unit: "rpm")
            }
            ValueCard(title: "Time", symbol: "clock",
                      value: timeRange(stats), unit: "")
        }
    }

    private func format(_ value: Double?) -> String {
        value.map { $0.formatted(.number.precision(.fractionLength(1))) } ?? "—"
    }

    private func timeRange(_ stats: RideStats) -> String {
        let start = Date(timeIntervalSince1970: TimeInterval(stats.startTime))
        let end = Date(timeIntervalSince1970: TimeInterval(stats.endTime))
        return "\(start.formatted(date: .omitted, time: .shortened))–\(end.formatted(date: .omitted, time: .shortened))"
    }

    // MARK: Graphs

    private func chart(_ title: String, unit: String, color: Color,
                       _ value: KeyPath<Sample, Double?>, _ route: Route) -> some View {
        let samples = route.samples.filter { $0[keyPath: value] != nil }
        return VStack(alignment: .leading, spacing: 8) {
            Text("\(title) (\(unit))")
                .font(.headline)
            if samples.isEmpty {
                Text("No data")
                    .foregroundStyle(.secondary)
                    .frame(maxWidth: .infinity, minHeight: 60)
            } else {
                Chart(samples) { sample in
                    LineMark(x: .value("Time", sample.time),
                             y: .value(title, sample[keyPath: value]!),
                             series: .value("Segment", sample.segment))
                        .foregroundStyle(color)
                        .interpolationMethod(.monotone)
                }
                .chartYScale(domain: .automatic(includesZero: false))
                .chartXAxis {
                    AxisMarks(values: .automatic(desiredCount: 5)) {
                        AxisGridLine()
                        AxisValueLabel(format: .dateTime.hour().minute())
                    }
                }
                .frame(height: 160)
            }
        }
        .padding()
        .card()
    }

    /// Charts slow down with thousands of marks: keep about 600 points (every n-th one).
    nonisolated private static func prepare(_ track: Track) -> Route {
        let count = track.segments.reduce(0) { $0 + $1.count }
        let step = max(1, count / 600)
        var samples: [Sample] = []
        var hasCadence = false
        for (segmentIndex, segment) in track.segments.enumerated() {
            for (index, point) in segment.enumerated() where index % step == 0 || index == segment.count - 1 {
                hasCadence = hasCadence || (point.cadenceRpm ?? 0) > 0
                samples.append(Sample(id: samples.count,
                                      time: Date(timeIntervalSince1970: TimeInterval(point.unixTime)),
                                      segment: segmentIndex,
                                      altitudeM: point.altitudeM,
                                      speedKmh: point.gpsSpeedKmh,
                                      cadenceRpm: point.cadenceRpm.map(Double.init)))
            }
        }
        let segments = track.segments.map { segment in
            segment.map { CLLocationCoordinate2D(latitude: $0.latitudeDeg, longitude: $0.longitudeDeg) }
        }
        return Route(segments: segments, samples: samples, hasCadence: hasCadence)
    }

    // MARK: Strava

    private func stravaCard(_ ride: Ride) -> some View {
        VStack(alignment: .leading, spacing: 12) {
            Label("Strava", systemImage: "arrow.up.forward.app")
                .font(.headline)

            if let url = ride.stravaURL {
                Link(destination: url) {
                    Label("View on Strava", systemImage: "checkmark.circle.fill")
                        .frame(maxWidth: .infinity)
                }
                .buttonStyle(.bordered)
                .tint(.orange)
            } else if rides.uploading.contains(day) {
                HStack {
                    ProgressView()
                    Text("Sending to Strava…")
                }
                .frame(maxWidth: .infinity)
            } else {
                Button {
                    Task { await rides.upload(day, using: strava) }
                } label: {
                    Label("Send to Strava", systemImage: "paperplane.fill")
                        .frame(maxWidth: .infinity)
                }
                .buttonStyle(.borderedProminent)
                .tint(.orange)
                .disabled(!strava.isConnected)
            }

            if let error = rides.uploadErrors[day] {
                Text(error)
                    .font(.footnote)
                    .foregroundStyle(.red)
            }
            if let note = stravaNote(ride) {
                Text(note)
                    .font(.footnote)
                    .foregroundStyle(.secondary)
            }
        }
        .padding()
        .frame(maxWidth: .infinity, alignment: .leading)
        .card()
    }

    private func stravaNote(_ ride: Ride) -> String? {
        if ride.stravaActivityID != nil {
            return nil
        }
        if !strava.isConnected {
            return "Connect Strava in Settings to send rides."
        }
        if !ride.isFinished {
            return rides.autoUpload
                ? "This day may not be over yet. It will be sent automatically after a download on a later day."
                : "This day may not be over yet; anything recorded later won't be included."
        }
        return nil
    }
}

#Preview {
    NavigationStack {
        RideDetailView(day: CalendarDay(year: 2026, month: 12, day: 27))
    }
    .environment(RideStore())
    .environment(StravaClient())
}
