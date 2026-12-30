//
//  ContentView.swift
//  Spinix
//

import SwiftUI

struct ContentView: View {
    var body: some View {
        TabView {
            DashboardView()
                .tabItem { Label("Dashboard", systemImage: "gauge.with.needle") }
            NavigationStack {
                RidesView()
            }
            .tabItem { Label("Rides", systemImage: "map") }
            AppSettingsView()
                .tabItem { Label("Settings", systemImage: "gearshape") }
            #if DEBUG
            DebugView()
                .tabItem { Label("Debug", systemImage: "ladybug") }
            #endif
        }
    }
}

#Preview {
    ContentView()
        .environment(SpinTXConnection())
        .environment(SpinRXConnection())
        .environment(StravaClient())
        .environment(RideStore())
}
