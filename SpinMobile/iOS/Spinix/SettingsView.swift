//
//  SettingsView.swift
//  Spinix
//

import AuthenticationServices
import SpinixSDK
import SwiftUI

struct SettingsView: View {
    @Environment(SpinTXConnection.self) private var spintx
    @Environment(StravaClient.self) private var strava
    @Environment(RideStore.self) private var rides
    @Environment(\.webAuthenticationSession) private var webAuthenticationSession
    /// What the user typed; starts as the value read from SpinTX. Not persisted.
    @State private var newCircumferenceMm: Int?
    @State private var stravaBusy = false
    @State private var stravaError: String?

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

            stravaSection
        }
        .navigationTitle("Settings")
        .onChange(of: spintx.wheelCircumferenceMm, initial: true) { _, mm in
            newCircumferenceMm = mm
        }
    }

    private var stravaSection: some View {
        Section {
            if !strava.isConfigured {
                Text("Add the client ID and secret to StravaSecrets.plist and rebuild the app.")
                    .foregroundStyle(.secondary)
            } else if strava.isConnected {
                LabeledContent("Connected as", value: strava.athleteName ?? "Strava athlete")
                Toggle("Send finished rides automatically", isOn: Bindable(rides).autoUpload)
                Button("Disconnect", role: .destructive) {
                    stravaBusy = true
                    Task {
                        await strava.disconnect()
                        stravaBusy = false
                    }
                }
                .disabled(stravaBusy)
            } else {
                Button("Connect Strava") {
                    stravaError = nil
                    stravaBusy = true
                    Task {
                        do {
                            try await strava.connect(using: webAuthenticationSession)
                        } catch ASWebAuthenticationSessionError.canceledLogin {
                            // User closed the login page.
                        } catch {
                            stravaError = error.localizedDescription
                        }
                        stravaBusy = false
                    }
                }
                .disabled(stravaBusy)
            }
        } header: {
            Text("Strava")
        } footer: {
            if let stravaError {
                Text(stravaError).foregroundStyle(.red)
            } else {
                Text("Rides are sent from the Rides screen. Automatic sending waits until a ride's day is over and it was downloaded again on a later day, so the ride is complete. Only upload permission is requested.")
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
        SettingsView()
    }
    .environment(SpinTXConnection())
    .environment(StravaClient())
    .environment(RideStore())
}
