//
//  LogView.swift
//  Spinix
//

#if DEBUG
import SwiftUI

/// Debug builds only: the app log, newest first.
struct LogView: View {
    private let log = AppLog.shared
    @State private var confirmingDelete = false

    var body: some View {
        NavigationStack {
            Group {
                if log.lines.isEmpty {
                    ContentUnavailableView("No logs", systemImage: "doc.text")
                } else {
                    List(log.lines.indices, id: \.self) { index in
                        Text(log.lines[index])
                            .font(.caption.monospaced())
                            .textSelection(.enabled)
                    }
                    .listStyle(.plain)
                }
            }
            .navigationTitle("Log")
            .toolbar {
                Button("Delete", systemImage: "trash", role: .destructive) {
                    confirmingDelete = true
                }
                .disabled(log.lines.isEmpty)
            }
            .confirmationDialog("Delete the log file?", isPresented: $confirmingDelete, titleVisibility: .visible) {
                Button("Delete", role: .destructive) { log.clear() }
            }
        }
    }
}

#Preview {
    LogView()
}
#endif
