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
        let values = device.values
        return Section(device.name ?? "SpinTX") {
            LabeledContent("Last heard") {
                Text("\(Text(device.lastSeen, style: .relative)) ago")
            }
            row("Signal", "\(device.rssi) dBm")
            row("Time", values.unixTime.map {
                Date(timeIntervalSince1970: TimeInterval($0)).formatted(date: .abbreviated, time: .standard)
            })
            row("Speed", String(format: "%.1f km/h", values.wheelSpeedKmh))
            row("Cadence", "\(values.cadenceRpm) rpm")
            row("GPS speed", values.gpsSpeedKmh.map { String(format: "%.1f km/h", $0) })
            row("Altitude", values.altitudeM.map { "\($0) m" })
            row("Temperature", values.temperatureC.map { String(format: "%.1f °C", $0) })
            row("Humidity", values.humidityPct.map { "\($0) %" })
            row("Pressure", values.pressureHpa.map { String(format: "%.1f hPa", $0) })
            row("Heart rate", values.heartRate.map { "\($0) bpm" })
            row("Distance", "\(values.distanceM) m")
            row("Ascent", "\(values.ascentM) m")
            row("Descent", "\(values.descentM) m")
            Text(device.bytes.map { String(format: "%02X", $0) }.joined(separator: " "))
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
