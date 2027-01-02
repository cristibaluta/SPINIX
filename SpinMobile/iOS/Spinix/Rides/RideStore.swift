//
//  RideStore.swift
//  Spinix
//

import Foundation
import Observation
import SpinixSDK

/// One day of riding, saved on the phone as a FIT file.
struct Ride: Codable, Identifiable, Hashable {
    var day: CalendarDay
    var stats: RideStats
    /// Downloaded after the day ended, so SpinTX has nothing more for it.
    var isFinished: Bool
    var stravaActivityID: Int64?

    var id: CalendarDay { day }

    /// Local midnight of `day`.
    var date: Date {
        Calendar.current.date(from: DateComponents(year: day.year, month: day.month, day: day.day)) ?? .now
    }

    var stravaURL: URL? {
        stravaActivityID.map { URL(string: "https://www.strava.com/activities/\($0)")! }
    }
}

/// The saved rides: Application Support/Rides/<day>.fit plus an index (rides.json) with
/// the totals and Strava state, so the list opens without reading every ride file.
@MainActor
@Observable
final class RideStore {
    /// Newest first.
    private(set) var rides: [Ride] = []
    private(set) var isImporting = false
    private(set) var uploading: Set<CalendarDay> = []
    private(set) var uploadErrors: [CalendarDay: String] = [:]

    /// Send finished rides (days before the latest download) to Strava without asking.
    var autoUpload: Bool {
        didSet { UserDefaults.standard.set(autoUpload, forKey: Self.autoUploadKey) }
    }

    /// Rides auto upload already tried since launch, so a failing one isn't retried in a loop.
    @ObservationIgnored private var autoUploadTried: Set<CalendarDay> = []

    private static let autoUploadKey = "stravaAutoUpload"
    private static let folder = URL.applicationSupportDirectory.appending(path: "Rides", directoryHint: .isDirectory)
    private static let indexURL = folder.appending(path: "rides.json")

    init() {
        autoUpload = UserDefaults.standard.bool(forKey: Self.autoUploadKey)
        if let data = try? Data(contentsOf: Self.indexURL),
           let saved = try? JSONDecoder().decode([Ride].self, from: data) {
            rides = saved.sorted { $0.day > $1.day }
        }
    }

    func ride(_ day: CalendarDay) -> Ride? {
        rides.first { $0.day == day }
    }

    func fitURL(_ day: CalendarDay) -> URL {
        Self.folder.appending(path: "\(day).fit")
    }

    /// Reads a saved ride back.
    func track(_ day: CalendarDay) async -> Track? {
        let url = fitURL(day)
        return await Task.detached {
            (try? Data(contentsOf: url)).flatMap { FIT.track(from: [UInt8]($0), day: day) }
        }.value
    }

    /// Writes a GPX copy of a ride to share, in the temporary folder.
    func exportGPX(_ track: Track) async -> URL? {
        await Task.detached {
            let url = URL.temporaryDirectory.appending(path: "\(track.day).gpx")
            let gpx = GPX.document([track], creator: "SpinTX")
            return (try? Data(gpx.utf8).write(to: url, options: .atomic)) == nil ? nil : url
        }.value
    }

    /// Rides used to be saved as GPX: saves those as FIT too.
    func convertGPXRides() async {
        let folder = Self.folder
        let days = rides.map(\.day)
        await Task.detached {
            for day in days {
                let fit = folder.appending(path: "\(day).fit")
                guard !FileManager.default.fileExists(atPath: fit.path),
                      let text = try? String(contentsOf: folder.appending(path: "\(day).gpx"), encoding: .utf8),
                      let track = GPX.tracks(from: text).first else { continue }
                try? Data(FIT.activity(track)).write(to: fit, options: .atomic)
            }
        }.value
    }

    // MARK: Import

    /// Splits the SpinTX track file into days and saves each as FIT. Finished rides and
    /// rides already on Strava are kept as they are.
    func importTrackFile(_ text: String) async {
        isImporting = true
        defer { isImporting = false }

        let keep = Set(rides.filter { $0.isFinished || $0.stravaActivityID != nil }.map(\.day))
        let offset = TimeZone.current.secondsFromGMT()
        let folder = Self.folder
        let imported = await Task.detached {
            try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
            var imported: [(CalendarDay, RideStats)] = []
            for track in TrackFile.tracksByDay(text, utcOffsetSeconds: offset) where !keep.contains(track.day) {
                do {
                    try Data(FIT.activity(track)).write(to: folder.appending(path: "\(track.day).fit"), options: .atomic)
                    imported.append((track.day, RideStats(track)))
                } catch {
                    continue
                }
            }
            return imported
        }.value

        let today = Self.today
        for (day, stats) in imported {
            let ride = Ride(day: day, stats: stats, isFinished: day < today)
            if let index = rides.firstIndex(where: { $0.day == day }) {
                rides[index] = ride
            } else {
                rides.append(ride)
            }
        }
        rides.sort { $0.day > $1.day }
        save()
    }

    /// Speed given to planned routes (GPX without times) on import.
    static let plannedSpeedKmh = 18.0

    /// Saves the rides in a GPX file as if they came from SpinTX, one per local day.
    /// Days that already have a ride are left alone. Returns the days added.
    @discardableResult
    func importGPX(_ url: URL) async -> [CalendarDay] {
        let existing = Set(rides.map(\.day))
        let offset = TimeZone.current.secondsFromGMT()
        let folder = Self.folder
        let imported = await Task.detached {
            guard let text = try? String(contentsOf: url, encoding: .utf8) else { return [(CalendarDay, RideStats)]() }
            try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
            var imported: [(CalendarDay, RideStats)] = []
            for var track in GPX.tracks(from: text, plannedSpeedKmh: Self.plannedSpeedKmh) {
                guard let first = track.segments.first?.first else { continue }
                track.day = CalendarDay(unixTime: first.unixTime, utcOffsetSeconds: offset)
                guard !existing.contains(track.day), !imported.contains(where: { $0.0 == track.day }) else { continue }
                guard (try? Data(FIT.activity(track)).write(to: folder.appending(path: "\(track.day).fit"), options: .atomic)) != nil else {
                    continue
                }
                imported.append((track.day, RideStats(track)))
            }
            return imported
        }.value

        let today = Self.today
        for (day, stats) in imported {
            rides.append(Ride(day: day, stats: stats, isFinished: day < today))
        }
        rides.sort { $0.day > $1.day }
        save()
        return imported.map(\.0)
    }

    #if DEBUG
    /// Debug builds: imports the .gpx files added to the app target, once each.
    func importBundledGPX() async {
        let key = "importedBundledGPX"
        var done = Set(UserDefaults.standard.stringArray(forKey: key) ?? [])
        for url in Bundle.main.urls(forResourcesWithExtension: "gpx", subdirectory: nil) ?? []
        where !done.contains(url.lastPathComponent) {
            await importGPX(url)
            done.insert(url.lastPathComponent)
        }
        UserDefaults.standard.set(Array(done), forKey: key)
    }
    #endif

    func upload(_ day: CalendarDay, using strava: StravaClient) async {
        guard !uploading.contains(day), ride(day)?.stravaActivityID == nil else { return }
        uploading.insert(day)
        uploadErrors[day] = nil
        defer { uploading.remove(day) }

        do {
            let fit = try Data(contentsOf: fitURL(day))
            let activityID = try await strava.uploadRide(fit: fit, externalID: "spintx-\(day)")
            setStravaActivity(activityID, for: day)
        } catch StravaClient.StravaError.processing(let message) where Self.duplicateActivityID(message) != nil {
            // Sent before (e.g. from another phone): link to the existing activity.
            setStravaActivity(Self.duplicateActivityID(message), for: day)
        } catch {
            uploadErrors[day] = error.localizedDescription
        }
    }

    /// With `autoUpload` on, sends every finished ride that isn't on Strava yet, oldest first.
    func uploadFinishedRides(using strava: StravaClient) async {
        guard autoUpload, strava.isConnected else { return }
        for ride in rides.reversed() where ride.isFinished && ride.stravaActivityID == nil
            && !autoUploadTried.contains(ride.day) {
            autoUploadTried.insert(ride.day)
            await upload(ride.day, using: strava)
            guard autoUpload, strava.isConnected else { return }
        }
    }

    private func setStravaActivity(_ activityID: Int64?, for day: CalendarDay) {
        guard let index = rides.firstIndex(where: { $0.day == day }) else { return }
        rides[index].stravaActivityID = activityID
        save()
    }

    /// Strava's error for a repeated upload: "… duplicate of activity 1234567890".
    private static func duplicateActivityID(_ message: String) -> Int64? {
        guard let range = message.range(of: "duplicate of") else { return nil }
        let digits = message[range.upperBound...].drop { !$0.isNumber }.prefix { $0.isNumber }
        return Int64(digits)
    }

    // MARK: Files

    private func save() {
        do {
            try FileManager.default.createDirectory(at: Self.folder, withIntermediateDirectories: true)
            try JSONEncoder().encode(rides).write(to: Self.indexURL, options: .atomic)
        } catch {
            assertionFailure("Saving rides failed: \(error)")
        }
    }

    private static var today: CalendarDay {
        let now = Calendar.current.dateComponents([.year, .month, .day], from: .now)
        return CalendarDay(year: now.year!, month: now.month!, day: now.day!)
    }
}
