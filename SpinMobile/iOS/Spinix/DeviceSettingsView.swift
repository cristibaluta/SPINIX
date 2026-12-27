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
    @State private var newCircumferenceMm: Int?

    private var range: ClosedRange<Int> { Wheel.circumferenceRangeMm }

    private var canSave: Bool {
        guard spintx.isConnected, let mm = newCircumferenceMm else { return false }
        return range.contains(mm) && mm != spintx.wheelCircumferenceMm
    }

    var body: some View {
        Form {
            Section {
                LabeledContent("On SpinTX") {
                    if let mm = spintx.wheelCircumferenceMm {
                        Text("\(mm) mm").monospacedDigit()
                    } else if spintx.isConnected {
                        ProgressView()
                    } else {
                        Text("Not connected")
                    }
                }
                HStack {
                    Text("New value")
                    Spacer()
                    TextField("mm", value: $newCircumferenceMm, format: .number.grouping(.never))
                        .keyboardType(.numberPad)
                        .multilineTextAlignment(.trailing)
                        .monospacedDigit()
                        .frame(width: 90)
                    Text("mm")
                        .foregroundStyle(.secondary)
                }
                .disabled(spintx.wheelCircumferenceMm == nil)
                Button("Save to SpinTX") {
                    if let mm = newCircumferenceMm {
                        spintx.setWheel(circumferenceMm: mm)
                    }
                }
                .disabled(!canSave)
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
                    Text("Stored on SpinTX, not on this phone: read from the device each time it connects. Distance covered in one wheel turn, e.g. 700×25C 2105 mm, 700×28C 2136 mm, 29×2.2\" 2326 mm.")
                }
            }

            Section("Status LED") {
                HStack {
                    ledButton("Red", .red, .red)
                    ledButton("Green", .green, .green)
                    ledButton("Blue", .blue, .blue)
                }
                .disabled(!spintx.isConnected)
            }
        }
        .navigationTitle(spintx.deviceName ?? "SpinTX")
        .onChange(of: spintx.wheelCircumferenceMm, initial: true) { _, mm in
            newCircumferenceMm = mm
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
