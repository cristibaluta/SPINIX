//
//  SpinixApp.swift
//  Spinix
//
//  Created by Cristian Baluta on 22.02.2026.
//

import SwiftUI

@main
struct SpinixApp: App {
    init() {
        AppLog.shared.log("App: launched")
    }

    @State private var spintx = SpinTXConnection()
    @State private var spinrx = SpinRXConnection()
    @State private var strava = StravaClient()
    @State private var rides = RideStore()

    var body: some Scene {
        WindowGroup {
            ContentView()
                .environment(spintx)
                .environment(spinrx)
                .environment(strava)
                .environment(rides)
                .onChange(of: spintx.trackDownload) { _, download in
                    guard case .done(let text) = download else {
                        return
                    }
                    Task {
                        await rides.importTrackFile(text)
                        await rides.uploadFinishedRides(using: strava)
                    }
                }
                .task(id: strava.isConnected) {
                    await rides.convertGPXRides()
                    #if DEBUG
                    await rides.importBundledGPX()
                    #endif
                    await rides.uploadFinishedRides(using: strava)
                }
                .onChange(of: rides.autoUpload) {
                    Task {
                        await rides.uploadFinishedRides(using: strava)
                    }
                }
        }
    }
}
