//
//  AppSettingsView.swift
//  Spinix
//

import AuthenticationServices
import SwiftUI

/// Settings of this app (not of SpinTX; those are under Dashboard → Device settings).
struct AppSettingsView: View {
    @Environment(SpinRXConnection.self) private var spinrx
    @Environment(StravaClient.self) private var strava
    @Environment(RideStore.self) private var rides
    @Environment(\.webAuthenticationSession) private var webAuthenticationSession
    @State private var busy = false
    @State private var error: String?

    var body: some View {
        NavigationStack {
            Form {
                spinrxSection
                stravaSection
            }
            .navigationTitle("Settings")
        }
    }

    private var spinrxSection: some View {
        Section {
            switch spinrx.state {
            case .bluetoothOff:
                Text("Bluetooth is off.").foregroundStyle(.secondary)
            case .unauthorized:
                Text("Allow Bluetooth for SPINIX in the Settings app.").foregroundStyle(.secondary)
            case .notSetUp:
                Button("Set up SpinRX") { spinrx.setUp() }
            case .searching, .pairing:
                HStack {
                    ProgressView()
                    Text(spinrx.state == .searching ? "Looking for SpinRX…" : "Pairing…")
                        .padding(.leading, 8)
                }
                Button("Cancel") { spinrx.cancelSetUp() }
            case .waiting:
                LabeledContent("Status", value: "Not in range")
            case .connected:
                LabeledContent("Status", value: "Connected")
            }
            if spinrx.isSetUp {
                LabeledContent("Firmware", value: spinrx.firmwareVersion ?? "–")
                Button("Forget SpinRX", role: .destructive) { spinrx.forget() }
            }
        } header: {
            Text("SpinRX display")
        } footer: {
            if let problem = spinrx.problem {
                Text(problem).foregroundStyle(.red)
            } else if spinrx.isSetUp {
                Text("SpinRX shows your iPhone's notifications while it's connected. After Forget, also remove spn-r under Settings → Bluetooth.")
            } else {
                Text("Shows your iPhone's notifications on SpinRX. Keep SpinRX close, tap Set up, type the code SpinRX shows and allow it to show notifications.")
            }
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
                    busy = true
                    Task {
                        await strava.disconnect()
                        busy = false
                    }
                }
                .disabled(busy)
            } else {
                Button("Connect Strava") {
                    error = nil
                    busy = true
                    Task {
                        do {
                            try await strava.connect(using: webAuthenticationSession)
                        } catch ASWebAuthenticationSessionError.canceledLogin {
                            // User closed the login page.
                        } catch {
                            self.error = error.localizedDescription
                        }
                        busy = false
                    }
                }
                .disabled(busy)
            }
        } header: {
            Text("Strava")
        } footer: {
            if let error {
                Text(error).foregroundStyle(.red)
            } else {
                Text("Rides are sent from the Rides tab. Automatic sending waits until a ride's day is over and it was downloaded again on a later day, so the ride is complete. Only upload permission is requested.")
            }
        }
    }
}

#Preview {
    AppSettingsView()
        .environment(SpinRXConnection())
        .environment(StravaClient())
        .environment(RideStore())
}
