//
//  AppLog.swift
//  Spinix
//

import CoreBluetooth
import Foundation
import Observation
import UIKit

/// Debug log of app lifecycle and Bluetooth events with timestamps, saved to a file
/// with the newest line first. Does nothing in release builds.
@Observable
final class AppLog {
    static let shared = AppLog()

    /// Newest first.
    private(set) var lines: [String] = []

    @ObservationIgnored private let fileURL = URL.documentsDirectory.appending(path: "app.log")
    @ObservationIgnored private let fileQueue = DispatchQueue(label: "AppLog.file")

    private static let timestampFormatter: DateFormatter = {
        let formatter = DateFormatter()
        formatter.locale = Locale(identifier: "en_US_POSIX")
        formatter.dateFormat = "yyyy-MM-dd HH:mm:ss.SSS"
        return formatter
    }()

    private init() {
        #if DEBUG
        if let text = try? String(contentsOf: fileURL, encoding: .utf8) {
            lines = text.split(separator: "\n").map(String.init)
        }
        observeLifecycle()
        #endif
    }

    func log(_ message: String, error: Error? = nil) {
        #if DEBUG
        var line = "\(Self.timestampFormatter.string(from: Date()))  \(message)"
        if let error {
            line += " (error: \(error.localizedDescription))"
        }
        if Thread.isMainThread {
            add(line)
        } else {
            DispatchQueue.main.async { self.add(line) }
        }
        #endif
    }

    /// Deletes the log file.
    func clear() {
        lines = []
        let url = fileURL
        fileQueue.async { try? FileManager.default.removeItem(at: url) }
    }

    private func add(_ line: String) {
        lines.insert(line, at: 0)
        let text = lines.joined(separator: "\n") + "\n"
        let url = fileURL
        fileQueue.async { try? Data(text.utf8).write(to: url, options: .atomic) }
    }

    private func observeLifecycle() {
        let center = NotificationCenter.default
        _ = center.addObserver(forName: UIApplication.didFinishLaunchingNotification, object: nil, queue: .main) { [weak self] note in
            var message = "App: did finish launching"
            if UIApplication.shared.applicationState == .background {
                message += " in background"
            }
            if let centrals = note.userInfo?[UIApplication.LaunchOptionsKey.bluetoothCentrals] as? [String] {
                message += ", relaunched by iOS for Bluetooth: \(centrals.joined(separator: ", "))"
            }
            self?.log(message)
        }
        let events: [(Notification.Name, String)] = [
            (UIApplication.didBecomeActiveNotification, "did become active"),
            (UIApplication.willResignActiveNotification, "will resign active"),
            (UIApplication.didEnterBackgroundNotification, "did enter background"),
            (UIApplication.willEnterForegroundNotification, "will enter foreground"),
            (UIApplication.willTerminateNotification, "will terminate"),
            (UIApplication.didReceiveMemoryWarningNotification, "memory warning"),
        ]
        for (name, text) in events {
            _ = center.addObserver(forName: name, object: nil, queue: .main) { [weak self] _ in
                self?.log("App: \(text)")
            }
        }
    }
}

extension CBManagerState {
    var logName: String {
        switch self {
        case .unknown: "unknown"
        case .resetting: "resetting"
        case .unsupported: "unsupported"
        case .unauthorized: "unauthorized"
        case .poweredOff: "powered off"
        case .poweredOn: "powered on"
        @unknown default: "state \(rawValue)"
        }
    }
}

extension CBPeripheral {
    var logName: String { "\(name ?? "unnamed") [\(identifier.uuidString.prefix(8))]" }
}
