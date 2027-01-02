//
//  ReceivedTrackView.swift
//  Spinix
//

import SpinixSDK
import SwiftUI

/// A track file as received from SpinTX, one row per line.
struct ReceivedTrack: Identifiable {
    struct Row: Identifiable {
        let id: Int  // line number, from 1
        let values: BikeValues
    }

    let id = UUID()
    let text: String
    let rows: [Row]
    /// Bytes after the last newline: a line SpinTX was still writing.
    let unfinishedBytes: Int

    init(text: String) {
        self.text = text
        var lines = text.split(separator: "\n", omittingEmptySubsequences: false)
        unfinishedBytes = lines.removeLast().utf8.count
        // Lines carry only what changed, so each row shows the values after applying it.
        var values = BikeValues()
        var rows: [Row] = []
        rows.reserveCapacity(lines.count)
        for (index, line) in lines.enumerated() {
            values.apply(line: line)
            rows.append(Row(id: index + 1, values: values))
        }
        self.rows = rows
    }
}

/// Shows every line received from SpinTX in a table.
struct ReceivedTrackView: View {
    @Environment(\.dismiss) private var dismiss
    let track: ReceivedTrack

    private struct Column {
        let title: String
        let width: CGFloat
        let value: (BikeValues) -> String
    }

    private static let columns: [Column] = [
        Column(title: "Time", width: 150) { v in
            v.unixTime.map {
                Date(timeIntervalSince1970: TimeInterval($0))
                    .formatted(.dateTime.day().month(.abbreviated).hour().minute().second())
            } ?? "–"
        },
        Column(title: "Lat", width: 90) { format($0.latitudeDeg, digits: 5) },
        Column(title: "Lon", width: 90) { format($0.longitudeDeg, digits: 5) },
        Column(title: "Alt m", width: 60) { format($0.altitudeM, digits: 1) },
        Column(title: "GPS km/h", width: 70) { format($0.gpsSpeedKmh, digits: 1) },
        Column(title: "Wheel km/h", width: 80) { format($0.wheelSpeedKmh, digits: 1) },
        Column(title: "Cad rpm", width: 60) { $0.cadenceRpm.map(String.init) ?? "–" },
        Column(title: "Temp °C", width: 60) { format($0.temperatureC, digits: 1) },
        Column(title: "Hum %", width: 50) { $0.humidityPct.map(String.init) ?? "–" },
        Column(title: "hPa", width: 70) { format($0.pressureHpa, digits: 1) },
        Column(title: "Batt %", width: 50) { $0.batteryPct.map(String.init) ?? "–" },
        Column(title: "Head °", width: 50) { $0.headingDeg.map(String.init) ?? "–" },
    ]

    private static let numberWidth: CGFloat = 56

    private static func format(_ value: Double?, digits: Int) -> String {
        value.map { $0.formatted(.number.precision(.fractionLength(digits)).grouping(.never)) } ?? "–"
    }

    var body: some View {
        NavigationStack {
            Group {
                if track.rows.isEmpty {
                    ContentUnavailableView("Empty track", systemImage: "doc",
                                           description: Text("SpinTX hasn't recorded anything yet."))
                } else {
                    table
                }
            }
            .navigationTitle("Received from SpinTX")
            .navigationBarTitleDisplayMode(.inline)
            .safeAreaInset(edge: .bottom) {
                Text(summary)
                    .font(.footnote)
                    .foregroundStyle(.secondary)
                    .monospacedDigit()
                    .frame(maxWidth: .infinity)
                    .padding(8)
                    .background(.bar)
            }
            .toolbar {
                ToolbarItem(placement: .confirmationAction) {
                    Button("Done") { dismiss() }
                }
                ToolbarItem(placement: .topBarLeading) {
                    ShareLink(item: track.text, preview: SharePreview("track.txt"))
                }
            }
        }
    }

    private var summary: String {
        var text = "\(track.rows.count) lines · \(track.text.utf8.count.formatted(.byteCount(style: .file)))"
        if track.unfinishedBytes > 0 {
            text += " · last line unfinished"
        }
        return text
    }

    private var table: some View {
        ScrollView([.horizontal, .vertical]) {
            LazyVStack(alignment: .leading, spacing: 0, pinnedViews: .sectionHeaders) {
                Section {
                    ForEach(track.rows) { row in
                        HStack(spacing: 0) {
                            cell(String(row.id), width: Self.numberWidth, style: .secondary)
                            ForEach(Self.columns.indices, id: \.self) { i in
                                cell(Self.columns[i].value(row.values), width: Self.columns[i].width)
                            }
                        }
                        .background(row.id.isMultiple(of: 2) ? Color.secondary.opacity(0.08) : .clear)
                    }
                } header: {
                    HStack(spacing: 0) {
                        cell("#", width: Self.numberWidth, style: .secondary)
                        ForEach(Self.columns.indices, id: \.self) { i in
                            cell(Self.columns[i].title, width: Self.columns[i].width)
                        }
                    }
                    .font(.caption.bold())
                    .background(.bar)
                }
            }
            .font(.caption.monospacedDigit())
        }
    }

    private func cell(_ text: String, width: CGFloat, style: HierarchicalShapeStyle = .primary) -> some View {
        Text(text)
            .foregroundStyle(style)
            .lineLimit(1)
            .frame(width: width, alignment: .trailing)
            .padding(.vertical, 4)
            .padding(.trailing, 8)
    }
}

#Preview {
    ReceivedTrackView(track: ReceivedTrack(text: """
        T1798365600 X21.22571 Y45.75372 Z92.4 V18.3 S18.1 C82 E21.4 H48 P1013.2 B87
        T1798365601 X21.22590 Y45.75380 V18.6 S18.4
        T1798365602 X- Y- Z- V-
        E21.5 H47 P1013.1

        """))
}
