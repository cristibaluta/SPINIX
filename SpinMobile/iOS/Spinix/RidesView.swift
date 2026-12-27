//
//  RidesView.swift
//  Spinix
//

import SpinixSDK
import SwiftUI

/// The rides saved on this phone, and downloading new ones from SpinTX.
struct RidesView: View {
    @Environment(SpinTXConnection.self) private var spintx
    @Environment(RideStore.self) private var rides
    @State private var received: ReceivedTrack?

    var body: some View {
        List {
            Section {
                downloadRow
            } footer: {
                Text("Copies the track file from SpinTX and saves one ride per day on this phone.")
            }

            if rides.rides.isEmpty {
                ContentUnavailableView("No rides yet", systemImage: "bicycle",
                                       description: Text("Download the track from SpinTX."))
            } else {
                Section("Rides") {
                    ForEach(rides.rides) { ride in
                        NavigationLink {
                            RideDetailView(day: ride.day)
                        } label: {
                            RideRow(ride: ride)
                        }
                    }
                }
            }
        }
        .navigationTitle("Rides")
        .onChange(of: spintx.trackDownload) { _, download in
            if case .done(let text) = download {
                received = ReceivedTrack(text: text)
            }
        }
        .sheet(item: $received) { track in
            ReceivedTrackView(track: track)
        }
    }

    @ViewBuilder
    private var downloadRow: some View {
        if case .receiving(let bytes) = spintx.trackDownload {
            HStack {
                ProgressView()
                Text("Receiving \(bytes.formatted(.byteCount(style: .file)))…")
                    .monospacedDigit()
            }
        } else if rides.isImporting {
            HStack {
                ProgressView()
                Text("Saving rides…")
            }
        } else {
            Button {
                spintx.downloadTrack()
            } label: {
                Label("Download from SpinTX", systemImage: "arrow.down.circle")
            }
            .disabled(!spintx.isConnected)
        }
    }
}

private struct RideRow: View {
    @Environment(RideStore.self) private var rides
    let ride: Ride

    var body: some View {
        HStack {
            VStack(alignment: .leading, spacing: 4) {
                Text(ride.date, format: .dateTime.weekday(.wide).day().month().year())
                    .font(.headline)
                Text(summary)
                    .font(.subheadline)
                    .foregroundStyle(.secondary)
                    .monospacedDigit()
            }
            Spacer()
            status
        }
    }

    private var summary: String {
        var parts = [RideFormat.distance(ride.stats.distanceM), RideFormat.duration(ride.stats.movingSeconds)]
        if let speed = ride.stats.averageSpeedKmh {
            parts.append(RideFormat.speed(speed))
        }
        return parts.joined(separator: " · ")
    }

    @ViewBuilder
    private var status: some View {
        if ride.stravaActivityID != nil {
            Image(systemName: "checkmark.circle.fill")
                .foregroundStyle(.orange)
                .accessibilityLabel("On Strava")
        } else if rides.uploading.contains(ride.day) {
            ProgressView()
        } else if rides.uploadErrors[ride.day] != nil {
            Image(systemName: "exclamationmark.triangle.fill")
                .foregroundStyle(.red)
                .accessibilityLabel("Upload failed")
        } else if !ride.isFinished {
            Text("In progress")
                .font(.caption)
                .foregroundStyle(.secondary)
        }
    }
}

enum RideFormat {
    static func distance(_ meters: Double) -> String {
        (meters / 1000).formatted(.number.precision(.fractionLength(1))) + " km"
    }

    static func duration(_ seconds: Int64) -> String {
        Duration.seconds(seconds).formatted(.time(pattern: .hourMinute))
    }

    static func speed(_ kmh: Double) -> String {
        kmh.formatted(.number.precision(.fractionLength(1))) + " km/h"
    }
}

#Preview {
    NavigationStack {
        RidesView()
    }
    .environment(SpinTXConnection())
    .environment(RideStore())
}
