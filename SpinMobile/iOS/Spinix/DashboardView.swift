//
//  DashboardView.swift
//  Spinix
//
//  Created by Cristian Baluta on 22.02.2026.
//

import SpinixSDK
import SwiftUI

/// Live values from SpinTX and the device it's connected to.
struct DashboardView: View {
    @Environment(SpinTXConnection.self) private var spintx

    private let columns = [GridItem(.flexible(), spacing: 12), GridItem(.flexible(), spacing: 12)]

    var body: some View {
        NavigationStack {
            ScrollView {
                VStack(spacing: 12) {
                    DeviceCard()
                    speedCard
                    LazyVGrid(columns: columns, spacing: 12) {
                        ValueCard(title: "Cadence", symbol: "arrow.triangle.2.circlepath",
                                  value: format(spintx.values.cadenceRpm), unit: "rpm")
                        ValueCard(title: "GPS speed", symbol: "location.fill",
                                  value: format(spintx.values.gpsSpeedKmh, decimals: 1), unit: "km/h")
                        ValueCard(title: "Altitude", symbol: "mountain.2.fill",
                                  value: format(spintx.values.altitudeM, decimals: 0), unit: "m")
                        ValueCard(title: "Temperature", symbol: "thermometer.medium",
                                  value: format(spintx.values.temperatureC, decimals: 1), unit: "°C")
                        ValueCard(title: "Humidity", symbol: "humidity.fill",
                                  value: format(spintx.values.humidityPct), unit: "%")
                        ValueCard(title: "Pressure", symbol: "gauge.with.dots.needle.33percent",
                                  value: format(spintx.values.pressureHpa, decimals: 1), unit: "hPa")
                    }
                    positionCard
                    rawLineCard
                }
                .padding()
            }
            .background(Color(.systemGroupedBackground))
            .navigationTitle("Dashboard")
        }
    }

    private var speedCard: some View {
        VStack(spacing: 4) {
            Text("Speed")
                .font(.subheadline)
                .foregroundStyle(.secondary)
            HStack(alignment: .firstTextBaseline, spacing: 6) {
                Text(format(spintx.values.wheelSpeedKmh, decimals: 1))
                    .font(.system(size: 72, weight: .bold, design: .rounded))
                    .monospacedDigit()
                    .contentTransition(.numericText())
                Text("km/h")
                    .font(.title3)
                    .foregroundStyle(.secondary)
            }
        }
        .frame(maxWidth: .infinity)
        .padding(.vertical, 20)
        .card()
    }

    private var positionCard: some View {
        VStack(alignment: .leading, spacing: 10) {
            Label("Position", systemImage: "mappin.and.ellipse")
                .font(.caption)
                .foregroundStyle(.secondary)
            if let lat = spintx.values.latitudeDeg, let lon = spintx.values.longitudeDeg {
                Text(String(format: "%.5f, %.5f", lat, lon))
                    .font(.title3.weight(.semibold))
                    .monospacedDigit()
                    .textSelection(.enabled)
            } else {
                Text("No GPS fix")
                    .font(.title3.weight(.semibold))
                    .foregroundStyle(.secondary)
            }
            HStack {
                Image(systemName: "clock")
                if let unixTime = spintx.values.unixTime {
                    Text(Date(timeIntervalSince1970: TimeInterval(unixTime)),
                         format: .dateTime.hour().minute().second())
                        .monospacedDigit()
                } else {
                    Text("No time yet")
                }
            }
            .font(.subheadline)
            .foregroundStyle(.secondary)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .padding()
        .card()
    }

    private var rawLineCard: some View {
        VStack(alignment: .leading, spacing: 8) {
            Label("Raw line", systemImage: "text.alignleft")
                .font(.caption)
                .foregroundStyle(.secondary)
            Text(spintx.rawLine.isEmpty ? "Waiting for data…" : spintx.rawLine)
                .font(.system(.footnote, design: .monospaced))
                .foregroundStyle(spintx.rawLine.isEmpty ? .secondary : .primary)
                .textSelection(.enabled)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .padding()
        .card()
    }

    private func format(_ value: Double?, decimals: Int) -> String {
        value.map { String(format: "%.\(decimals)f", $0) } ?? "—"
    }

    private func format(_ value: Int?) -> String {
        value.map(String.init) ?? "—"
    }
}

struct ValueCard: View {
    let title: String
    let symbol: String
    let value: String
    let unit: String

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Label(title, systemImage: symbol)
                .font(.caption)
                .foregroundStyle(.secondary)
            HStack(alignment: .firstTextBaseline, spacing: 4) {
                Text(value)
                    .font(.title2.weight(.semibold))
                    .monospacedDigit()
                    .contentTransition(.numericText())
                Text(unit)
                    .font(.caption)
                    .foregroundStyle(.secondary)
            }
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .padding()
        .card()
    }
}

/// The SpinTX the app is connected to (or looking for), with its settings.
private struct DeviceCard: View {
    @Environment(SpinTXConnection.self) private var spintx

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 12) {
                Image(systemName: "bicycle")
                    .font(.title2)
                    .foregroundStyle(.white)
                    .frame(width: 44, height: 44)
                    .background(spintx.isConnected ? Color.accentColor : Color.gray, in: RoundedRectangle(cornerRadius: 10))
                VStack(alignment: .leading, spacing: 4) {
                    Text(spintx.deviceName ?? "SpinTX")
                        .font(.headline)
                    StatusBadge(state: spintx.state)
                }
                Spacer()
                if let battery = spintx.battery {
                    BatteryBadge(battery: battery)
                }
            }
            NavigationLink {
                DeviceSettingsView()
            } label: {
                Label("Device settings", systemImage: "slider.horizontal.3")
                    .frame(maxWidth: .infinity)
            }
            .buttonStyle(.bordered)
            .disabled(!spintx.isConnected)
        }
        .padding()
        .card()
    }
}

private struct BatteryBadge: View {
    let battery: SpinTXBattery

    var body: some View {
        VStack(alignment: .trailing, spacing: 2) {
            HStack(spacing: 4) {
                Text("\(battery.percent)%")
                    .font(.subheadline.weight(.semibold))
                    .monospacedDigit()
                Image(systemName: symbol)
                    .foregroundStyle(color)
            }
            if let status {
                Text(status)
                    .font(.caption)
                    .foregroundStyle(.secondary)
            }
        }
        .accessibilityElement(children: .combine)
    }

    private var symbol: String {
        if battery.state == .charging { return "battery.100percent.bolt" }
        return switch battery.percent {
        case 88...: "battery.100percent"
        case 63...: "battery.75percent"
        case 38...: "battery.50percent"
        case 13...: "battery.25percent"
        default: "battery.0percent"
        }
    }

    private var color: Color {
        if battery.state != .discharging { return .green }
        return battery.percent <= 20 ? .red : .primary
    }

    private var status: String? {
        switch battery.state {
        case .charging: "Charging"
        case .full: "Charged"
        case .discharging: nil
        }
    }
}

private struct StatusBadge: View {
    let state: SpinTXConnection.State

    var body: some View {
        HStack(spacing: 6) {
            if state == .scanning || state == .connecting {
                ProgressView().controlSize(.mini)
            } else {
                Circle().fill(color).frame(width: 8, height: 8)
            }
            Text(text)
                .font(.subheadline)
                .foregroundStyle(.secondary)
        }
    }

    private var text: String {
        switch state {
        case .bluetoothOff: "Bluetooth is off"
        case .unauthorized: "Allow Bluetooth in Settings"
        case .scanning: "Looking for SpinTX…"
        case .connecting: "Connecting…"
        case .connected: "Connected"
        }
    }

    private var color: Color {
        switch state {
        case .connected: .green
        case .scanning, .connecting: .orange
        case .bluetoothOff, .unauthorized: .red
        }
    }
}

extension View {
    func card() -> some View {
        background(Color(.secondarySystemGroupedBackground), in: RoundedRectangle(cornerRadius: 16))
    }
}

#Preview {
    DashboardView()
        .environment(SpinTXConnection())
}
