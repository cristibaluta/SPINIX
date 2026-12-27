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

    var body: some Scene {
        WindowGroup {
            ContentView()
                .environment(spintx)
        }
    }
}
