//
//  SpinixApp.swift
//  Spinix
//
//  Created by Cristian Baluta on 22.02.2026.
//

import SwiftUI

@main
struct SpinixApp: App {
    @State private var spintx = SpinTXConnection()
    @State private var strava = StravaClient()

    var body: some Scene {
        WindowGroup {
            ContentView()
                .environment(spintx)
                .environment(strava)
        }
    }
}
