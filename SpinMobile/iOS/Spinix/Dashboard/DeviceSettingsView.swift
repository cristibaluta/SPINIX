//
//  DeviceSettingsView.swift
//  Spinix
//

import SpinixSDK
import SwiftUI

/// Settings stored on the connected SpinTX, read and written over Bluetooth.
struct DeviceSettingsView: View {
    @Environment(SpinTXConnection.self) private var spintx
    /// What the user typed; starts as the value read from SpinTX. Not persisted.
    @State private var wheelText = ""
    @State private var confirmClear = false
    @FocusState private var editingWheel: Bool

    private var range: ClosedRange<Int> { Wheel.circumferenceRangeMm }
    private var newCircumferenceMm: Int? { Int(wheelText) }

    private var canSave: Bool {
        guard spintx.isConnected, let mm = newCircumferenceMm else { return false }
        return range.contains(mm) && mm != spintx.wheelCircumferenceMm
    }

    var body: some View {
        Form {
            wheelSection
            recordedDataSection

            Section("Status LED") {
                HStack {
                    ledButton("Red", .red, .red)
                    ledButton("Green", .green, .green)
                    ledButton("Blue", .blue, .blue)
                }
                .disabled(!spintx.isConnected)
            }

            Section("About") {
                LabeledContent("Firmware") {
                    if let version = spintx.firmwareVersion {
                        Text(version).monospacedDigit()
                    } else if spintx.isConnected {
                        ProgressView()
                    } else {
                        Text("Not connected")
                    }
                }
            }
        }
        .navigationTitle(spintx.deviceName ?? "SpinTX")
        .onChange(of: spintx.wheelCircumferenceMm, initial: true) { _, mm in
            wheelText = mm.map(String.init) ?? ""
        }
    }

    private var wheelSection: some View {
        Section {
            HStack {
                TextField(spintx.isConnected ? "Reading…" : "Not connected", text: $wheelText)
                    .keyboardType(.numberPad)
                    .monospacedDigit()
                    .focused($editingWheel)
                Text("mm")
                    .foregroundStyle(.secondary)
                if canSave {
                    Button("Save") {
                        if let mm = newCircumferenceMm {
                            spintx.setWheel(circumferenceMm: mm)
                        }
                        editingWheel = false
                    }
                    .buttonStyle(.borderless)
                    .bold()
                }
            }
            .disabled(spintx.wheelCircumferenceMm == nil)
        } header: {
            Text("Wheel circumference")
        } footer: {
            VStack(alignment: .leading, spacing: 4) {
                if let mm = newCircumferenceMm, !range.contains(mm) {
                    Text("Must be \(range.lowerBound)–\(range.upperBound) mm.")
                        .foregroundStyle(.red)
                } else if let status = spintx.commandStatus {
                    Text(status)
                }
                Text("Stored on SpinTX, not on this phone. Distance covered in one wheel turn, e.g. 700×25C 2105 mm, 700×28C 2136 mm, 29×2.2\" 2326 mm.")
            }
        }
    }

    private var recordedDataSection: some View {
        Section {
            Button("Clear recorded data", role: .destructive) {
                confirmClear = true
            }
            .disabled(!spintx.isConnected || spintx.trackClear == .clearing)
            .confirmationDialog("Clear the data recorded on SpinTX?", isPresented: $confirmClear,
                                titleVisibility: .visible) {
                Button("Clear", role: .destructive) { spintx.clearTrack() }
            } message: {
                Text("Rides not downloaded yet are lost. Rides already on this phone stay.")
            }
        } header: {
            Text("Recorded data")
        } footer: {
            switch spintx.trackClear {
            case .idle:
                Text("Deletes the track stored on SpinTX. Download it first from the Rides tab.")
            case .clearing:
                Text("Clearing…")
            case .cleared:
                Text("Cleared. SpinTX keeps recording into an empty track.")
            case .failed:
                Text("Clearing failed.").foregroundStyle(.red)
            }
        }
    }

    private func ledButton(_ title: String, _ tint: Color, _ color: SpinTXCommand.LedColor) -> some View {
        Button(title) { spintx.setLed(color) }
            .buttonStyle(.bordered)
            .tint(tint)
            .frame(maxWidth: .infinity)
    }
}

#Preview {
    NavigationStack {
        DeviceSettingsView()
    }
    .environment(SpinTXConnection())
}
