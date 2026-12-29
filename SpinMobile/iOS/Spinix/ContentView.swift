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
            LogView()
                .tabItem { Label("Log", systemImage: "list.bullet.rectangle") }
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
