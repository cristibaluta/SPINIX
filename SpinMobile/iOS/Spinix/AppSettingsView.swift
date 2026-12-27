//
//  AppSettingsView.swift
//  Spinix
//

import AuthenticationServices
import SwiftUI

/// Settings of this app (not of SpinTX; those are under Dashboard → Device settings).
struct AppSettingsView: View {
    @Environment(StravaClient.self) private var strava
    @Environment(RideStore.self) private var rides
    @Environment(\.webAuthenticationSession) private var webAuthenticationSession
    @State private var busy = false
    @State private var error: String?

    var body: some View {
        NavigationStack {
            Form {
                stravaSection
            }
            .navigationTitle("Settings")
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
        .environment(StravaClient())
        .environment(RideStore())
}
