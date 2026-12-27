//
//  RidesView.swift
//  Spinix
//

import SpinixSDK
import SwiftUI

/// Downloads the track file from SpinTX, splits it by day and uploads days to Strava.
struct RidesView: View {
    @Environment(SpinTXConnection.self) private var spintx
    @Environment(StravaClient.self) private var strava

    private enum Upload {
        case uploading
        case done(activityID: Int64)
        case failed(String)
    }

    @State private var tracks: [Track] = []
    @State private var parsing = false
    @State private var uploads: [CalendarDay: Upload] = [:]

    var body: some View {
        List {
            Section {
                downloadRow
            } footer: {
                Text("Copies the whole track file from SpinTX and splits it into one ride per day.")
            }

            if !tracks.isEmpty && !strava.isConnected {
                Section {
                    Text(strava.isConfigured ? "Connect Strava in Settings to upload rides."
                                             : "Strava isn't set up in this build.")
                        .foregroundStyle(.secondary)
                }
            }

            if !tracks.isEmpty {
                Section("Days") {
                    ForEach(tracks.reversed(), id: \.day) { track in
                        row(track)
                    }
                }
            }
        }
        .navigationTitle("Rides")
        .onChange(of: spintx.trackDownload, initial: true) { _, download in
            guard case .done(let text) = download else { return }
            parsing = true
            Task {
                let offset = TimeZone.current.secondsFromGMT()
                tracks = await Task.detached { TrackFile.tracksByDay(text, utcOffsetSeconds: offset) }.value
                parsing = false
            }
        }
    }

    @ViewBuilder
    private var downloadRow: some View {
        switch spintx.trackDownload {
        case .receiving(let bytes):
            HStack {
                ProgressView()
                Text("Receiving \(bytes.formatted(.byteCount(style: .file)))…")
                    .monospacedDigit()
            }
        case .idle, .done:
            if parsing {
                HStack {
                    ProgressView()
                    Text("Reading track…")
                }
            } else {
                Button {
                    spintx.downloadTrack()
                } label: {
                    Label(tracks.isEmpty ? "Download from SpinTX" : "Download again", systemImage: "arrow.down.circle")
                }
                .disabled(!spintx.isConnected)
            }
        }
    }

    private func row(_ track: Track) -> some View {
        let points = track.segments.joined()
        let start = points.first?.unixTime ?? 0
        let end = points.last?.unixTime ?? 0

        return HStack {
            VStack(alignment: .leading, spacing: 4) {
                Text(date(track.day), format: .dateTime.weekday(.wide).day().month().year())
                    .font(.headline)
                Text("\(time(start))–\(time(end)) · \(points.count) points")
                    .font(.subheadline)
                    .foregroundStyle(.secondary)
                    .monospacedDigit()
                if case .failed(let message) = uploads[track.day] {
                    Text(message)
                        .font(.footnote)
                        .foregroundStyle(.red)
                }
            }
            Spacer()
            uploadControl(track)
        }
    }

    @ViewBuilder
    private func uploadControl(_ track: Track) -> some View {
        switch uploads[track.day] {
        case .uploading:
            ProgressView()
        case .done(let activityID):
            Link(destination: URL(string: "https://www.strava.com/activities/\(activityID)")!) {
                Label("On Strava", systemImage: "checkmark.circle.fill")
            }
            .foregroundStyle(.green)
        case .failed, nil:
            Button("Upload") { upload(track) }
                .buttonStyle(.bordered)
                .tint(.orange)
                .disabled(!strava.isConnected)
        }
    }

    private func upload(_ track: Track) {
        uploads[track.day] = .uploading
        Task {
            do {
                let gpx = GPX.document([track], creator: "SpinTX")
                let id = try await strava.uploadRide(gpx: gpx, externalID: "spintx-\(track.day)")
                uploads[track.day] = .done(activityID: id)
            } catch {
                uploads[track.day] = .failed(error.localizedDescription)
            }
        }
    }

    private func date(_ day: CalendarDay) -> Date {
        Calendar.current.date(from: DateComponents(year: day.year, month: day.month, day: day.day)) ?? .now
    }

    private func time(_ unixTime: Int64) -> String {
        Date(timeIntervalSince1970: TimeInterval(unixTime)).formatted(date: .omitted, time: .shortened)
    }
}

#Preview {
    NavigationStack {
        RidesView()
    }
    .environment(SpinTXConnection())
    .environment(StravaClient())
}
