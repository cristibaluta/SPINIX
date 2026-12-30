//
//  DebugView.swift
//  Spinix
//

#if DEBUG
import SwiftUI

/// Debug builds only: the app log and what SpinTX broadcasts.
struct DebugView: View {
    private enum Screen {
        case log, broadcast
    }

    @State private var screen = Screen.log

    var body: some View {
        NavigationStack {
            Group {
                switch screen {
                case .log: LogView()
                case .broadcast: BroadcastView()
                }
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .safeAreaInset(edge: .top) {
                Picker("Screen", selection: $screen) {
                    Text("Log").tag(Screen.log)
                    Text("Broadcast").tag(Screen.broadcast)
                }
                .pickerStyle(.segmented)
                .padding(.horizontal)
                .padding(.vertical, 8)
                .background(.bar)
            }
            .navigationTitle("Debug")
            .navigationBarTitleDisplayMode(.inline)
        }
    }
}

#Preview {
    DebugView()
}
#endif
