//
//  SettingsView.swift
//  Spinix
//

import SwiftUI

struct SettingsView: View {
    @Environment(SpinTXConnection.self) private var spintx
    @AppStorage("wheelCircumferenceMm") private var circumferenceMm = 2105  // 700x25C

    private var isValid: Bool { SpinTXConnection.circumferenceRangeMm.contains(circumferenceMm) }

    var body: some View {
        Form {
            Section {
                HStack {
                    Text("Circumference")
                    Spacer()
                    TextField("2105", value: $circumferenceMm, format: .number.grouping(.never))
                        .keyboardType(.numberPad)
                        .multilineTextAlignment(.trailing)
                        .monospacedDigit()
                        .frame(width: 90)
                    Text("mm")
                        .foregroundStyle(.secondary)
                }
                Button("Save to SpinTX") {
                    spintx.setWheel(circumferenceMm: circumferenceMm)
                }
                .disabled(!spintx.isConnected || !isValid)
            } header: {
                Text("Wheel")
            } footer: {
                VStack(alignment: .leading, spacing: 4) {
                    if !isValid {
                        Text("Must be \(range.lowerBound)–\(range.upperBound) mm.")
                            .foregroundStyle(.red)
                    } else if !spintx.isConnected {
                        Text("Connect to SpinTX to save.")
                    } else if let status = spintx.commandStatus {
                        Text(status)
                    }
                    Text("Distance covered in one wheel turn. Common values: 700×25C 2105 mm, 700×28C 2136 mm, 29×2.2\" 2326 mm.")
                }
            }

            Section("Status LED") {
                HStack {
                    ledButton("Red", .red, command: "SET_RED")
                    ledButton("Green", .green, command: "SET_GREEN")
                    ledButton("Blue", .blue, command: "SET_BLUE")
                }
                .disabled(!spintx.isConnected)
            }
        }
        .navigationTitle("Settings")
    }

    private var range: ClosedRange<Int> { SpinTXConnection.circumferenceRangeMm }

    private func ledButton(_ title: String, _ color: Color, command: String) -> some View {
        Button(title) { spintx.setLed(command) }
            .buttonStyle(.bordered)
            .tint(color)
            .frame(maxWidth: .infinity)
    }
}

#Preview {
    NavigationStack {
        SettingsView()
    }
    .environment(SpinTXConnection())
}
