//
//  BikeValues.swift
//  Spinix
//

import Foundation

/// Latest values sent by SpinTX, read from its track lines (SpinTX core/track_line.h):
///
///     T1798365600 X21.22571 Y45.75372 Z92.4 V18.3 S18.1 C82 E21.4 H48 P1013.2
///     T1798365601 X21.22590 Y45.75380 V18.6 S18.4
///     T1798365602 X- Y- Z- V-
///
/// A line lists only the values that changed; "<letter>-" means the value became
/// unavailable. nil: unavailable (no GPS fix, sensor missing) or not received yet.
struct BikeValues {
    var time: Date?
    var longitudeDeg: Double?
    var latitudeDeg: Double?
    var altitudeM: Double?
    var gpsSpeedKmh: Double?
    var wheelSpeedKmh: Double?
    var cadenceRpm: Int?
    var temperatureC: Double?
    var humidityPct: Int?
    var pressureHpa: Double?

    mutating func apply(line: String) {
        for word in line.split(separator: " ") {
            guard let letter = word.first else { continue }
            let number = Double(word.dropFirst())  // nil for "-"
            switch letter {
            case "T": time = number.map { Date(timeIntervalSince1970: $0) }
            case "X": longitudeDeg = number
            case "Y": latitudeDeg = number
            case "Z": altitudeM = number
            case "V": gpsSpeedKmh = number
            case "S": wheelSpeedKmh = number
            case "C": cadenceRpm = number.map { Int($0) }
            case "E": temperatureC = number
            case "H": humidityPct = number.map { Int($0) }
            case "P": pressureHpa = number
            default: break
            }
        }
    }
}
