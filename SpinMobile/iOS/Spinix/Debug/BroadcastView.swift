//
//  BroadcastView.swift
//  Spinix
//

#if DEBUG
import CoreBluetooth
import SpinixSDK
import SwiftUI

/// Debug builds only: the values SpinTX broadcasts for SpinRX, heard without connecting.
struct BroadcastView: View {
    @State private var listener = BroadcastListener()

    var body: some View {
        Group {
            switch listener.bluetoothState {
            case .poweredOff:
                ContentUnavailableView("Bluetooth is off", systemImage: "antenna.radiowaves.left.and.right.slash")
            case .unauthorized:
                ContentUnavailableView("Allow Bluetooth in Settings", systemImage: "antenna.radiowaves.left.and.right.slash")
            default:
                if listener.devices.isEmpty {
                    ContentUnavailableView("Listening…", systemImage: "antenna.radiowaves.left.and.right",
                                           description: Text("No SpinTX broadcast heard yet."))
                } else {
                    List(listener.devices) { device in
                        deviceSection(device)
                    }
                }
            }
        }
        .onAppear { listener.start() }
        .onDisappear { listener.stop() }
    }

    private func deviceSection(_ device: BroadcastListener.Device) -> some View {
        let ride = device.ride
        let status = device.status
        return Section(device.name ?? "SpinTX") {
            LabeledContent("Last heard") {
                Text("\(Text(device.lastSeen, style: .relative)) ago")
            }
            row("Signal", "\(device.rssi) dBm")
            row("Time", ride?.unixTime.map {
                Date(timeIntervalSince1970: TimeInterval($0)).formatted(date: .abbreviated, time: .standard)
            })
            row("Speed", ride.map { String(format: "%.1f km/h", $0.wheelSpeedKmh) })
            row("Cadence", ride.map { "\($0.cadenceRpm) rpm" })
            row("GPS speed", ride?.gpsSpeedKmh.map { String(format: "%.1f km/h", $0) })
            row("Altitude", ride?.altitudeM.map { "\($0) m" })
            row("Heart rate", ride?.heartRate.map { "\($0) bpm" })
            row("Distance", ride.map { "\($0.distanceM) m" })
            row("Ascent", ride.map { "\($0.ascentM) m" })
            row("Descent", ride.map { "\($0.descentM) m" })
            row("Temperature", status?.temperatureC.map { String(format: "%.1f °C", $0) })
            row("Humidity", status?.humidityPct.map { "\($0) %" })
            row("Pressure", status?.pressureHpa.map { String(format: "%.1f hPa", $0) })
            row("Battery", status?.battery.map { "\($0.percent) %, \($0.state.rawValue.lowercased())" })
            bytesRow(device.rideBytes)
            bytesRow(device.statusBytes)
        }
    }

    @ViewBuilder
    private func bytesRow(_ bytes: [UInt8]) -> some View {
        if !bytes.isEmpty {
            Text(bytes.map { String(format: "%02X", $0) }.joined(separator: " "))
                .font(.caption.monospaced())
                .foregroundStyle(.secondary)
                .textSelection(.enabled)
        }
    }

    private func row(_ title: String, _ value: String?) -> some View {
        LabeledContent(title) {
            Text(value ?? "—").monospacedDigit()
        }
    }
}

#Preview {
    BroadcastView()
}
#endif
