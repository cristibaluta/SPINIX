//
//  SpinRXConnection.swift
//  Spinix
//

import CoreBluetooth
import Foundation
import Observation

/// Keeps the iPhone connected to the SpinRX display so SpinRX can show the phone's
/// notifications. SpinRX reads them itself through Apple's Notification Center Service
/// (ANCS); the app only has to hold the connection, also in the background
/// (background mode bluetooth-central + state restoration).
/// Protocol: SpinRX hal/hal_ble.h.
@Observable
final class SpinRXConnection: NSObject {

    enum State {
        case bluetoothOff
        case unauthorized
        /// No SpinRX chosen.
        case notSetUp
        /// Setting up: looking for a SpinRX nearby.
        case searching
        /// Setting up: connected, pairing and asking to share notifications.
        case pairing
        /// Set up, SpinRX off or out of range: iOS connects as soon as it shows up.
        case waiting
        case connected
    }

    private(set) var state = State.bluetoothOff
    /// Something the user has to fix, for the UI.
    private(set) var problem: String?
    /// Firmware version of SpinRX, e.g. "1.0"; nil until read after connecting.
    private(set) var firmwareVersion: String?

    var isSetUp: Bool { savedID != nil }

    private static let serviceUUID = CBUUID(string: "25AE1451-05D3-4C5B-8281-93D4E07420CF")
    /// Readable only on a paired link: reading it confirms pairing worked.
    private static let pairedUUID = CBUUID(string: "25AE1452-05D3-4C5B-8281-93D4E07420CF")
    /// Firmware version, text.
    private static let versionUUID = CBUUID(string: "25AE1453-05D3-4C5B-8281-93D4E07420CF")
    /// Notifies a line per notification SpinRX got from ANCS, for the log.
    private static let eventUUID = CBUUID(string: "25AE1454-05D3-4C5B-8281-93D4E07420CF")
    private static let restoreID = "SpinRX"
    private static let savedIDKey = "spinrx.peripheral"

    @ObservationIgnored private var central: CBCentralManager!
    @ObservationIgnored private var peripheral: CBPeripheral?
    private var savedID: UUID? = UserDefaults.standard.string(forKey: SpinRXConnection.savedIDKey)
        .flatMap(UUID.init(uuidString:)) {
        didSet { UserDefaults.standard.set(savedID?.uuidString, forKey: Self.savedIDKey) }
    }

    override init() {
        super.init()
        central = CBCentralManager(delegate: self, queue: .main,
                                   options: [CBCentralManagerOptionRestoreIdentifierKey: Self.restoreID])
    }

    // MARK: Actions

    /// Looks for a SpinRX nearby and pairs with the first one found.
    func setUp() {
        guard central.state == .poweredOn, !isSetUp else { return }
        log("Set up: scanning")
        problem = nil
        state = .searching
        central.scanForPeripherals(withServices: [Self.serviceUUID])
    }

    func cancelSetUp() {
        log("Cancel set up")
        central.stopScan()
        if let peripheral { central.cancelPeripheralConnection(peripheral) }
        peripheral = nil
        state = .notSetUp
    }

    /// Stops connecting to SpinRX. The pairing stays in iOS until the user removes it
    /// under Settings → Bluetooth.
    func forget() {
        log("Forget")
        cancelSetUp()
        savedID = nil
        problem = nil
        firmwareVersion = nil
    }

    // MARK: Connection

    private func reconnect() {
        guard central.state == .poweredOn, let savedID else { return }
        if let peripheral, peripheral.identifier == savedID, peripheral.state == .connected {
            log("Still connected to \(peripheral.logName)")
            state = .connected
            discover(peripheral)
            return
        }
        guard let known = central.retrievePeripherals(withIdentifiers: [savedID]).first else {
            // iOS no longer knows it (e.g. its Bluetooth settings were reset)
            log("Saved SpinRX unknown to iOS")
            forget()
            return
        }
        connect(known, state: .waiting)
    }

    private func connect(_ peripheral: CBPeripheral, state: State) {
        log("Connect to \(peripheral.logName) (\(state))")
        self.peripheral = peripheral
        self.state = state
        // Never times out: iOS completes it whenever SpinRX is in range, even with the app
        // in the background. RequiresANCS makes iOS ask to share notifications on pairing.
        central.connect(peripheral, options: [CBConnectPeripheralOptionRequiresANCS: true])
    }

    /// Reads the firmware version and, while pairing, the characteristic that needs it.
    private func discover(_ peripheral: CBPeripheral) {
        peripheral.delegate = self
        log("Discover services")
        peripheral.discoverServices([Self.serviceUUID])
    }

    private func handleLost(_ peripheral: CBPeripheral, error: Error?) {
        guard peripheral.identifier == self.peripheral?.identifier else { return }
        if (error as? CBError)?.code == .peerRemovedPairingInformation {
            log("SpinRX lost its pairing")
            problem = "SpinRX lost its pairing. Remove spn-r under Settings → Bluetooth, then set it up again."
            forget()
            return
        }
        if savedID == nil {
            pairingFailed()
            return
        }
        connect(peripheral, state: .waiting)
    }

    private func pairingFailed() {
        log("Pairing failed")
        problem = "Pairing didn't finish. Try again, and type the code SpinRX shows."
        cancelSetUp()
    }

    private func log(_ message: String, error: Error? = nil) {
        AppLog.shared.log("SpinRX: \(message)", error: error)
    }
}

extension SpinRXConnection: CBCentralManagerDelegate {
    func centralManager(_ central: CBCentralManager, willRestoreState dict: [String: Any]) {
        // iOS relaunched the app in the background for a connection it kept
        let restored = dict[CBCentralManagerRestoredStatePeripheralsKey] as? [CBPeripheral] ?? []
        log("Restored by iOS: \(restored.map(\.logName))")
        peripheral = restored.first { $0.identifier == savedID }
    }

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        log("Bluetooth \(central.state.logName)")
        switch central.state {
        case .poweredOn:
            if isSetUp {
                reconnect()
            } else if state != .searching {
                state = .notSetUp
            }
        case .unauthorized:
            state = .unauthorized
        default:
            // iOS drops connections when Bluetooth goes off; reconnect() when it's back
            state = .bluetoothOff
        }
    }

    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                        advertisementData: [String: Any], rssi RSSI: NSNumber) {
        guard state == .searching else { return }
        log("Discovered \(peripheral.logName), RSSI \(RSSI); stop scanning")
        central.stopScan()
        connect(peripheral, state: .pairing)
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        log("Connected to \(peripheral.logName)")
        guard peripheral.identifier == self.peripheral?.identifier else { return }
        if state != .pairing {
            state = .connected  // set up before: SpinRX encrypts with the saved bond
        }
        // While setting up, wait for pairing (SpinRX starts it right away) by reading the
        // characteristic that needs it
        discover(peripheral)
    }

    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        log("Failed to connect to \(peripheral.logName)", error: error)
        handleLost(peripheral, error: error)
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        log("Disconnected from \(peripheral.logName)", error: error)
        handleLost(peripheral, error: error)
    }
}

extension SpinRXConnection: CBPeripheralDelegate {
    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard let service = peripheral.services?.first(where: { $0.uuid == Self.serviceUUID }) else {
            log("Service not found", error: error)
            if state == .pairing { pairingFailed() }
            return
        }
        log("Discover characteristics")
        peripheral.discoverCharacteristics([Self.pairedUUID, Self.versionUUID, Self.eventUUID], for: service)
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        let characteristics = service.characteristics ?? []
        if let version = characteristics.first(where: { $0.uuid == Self.versionUUID }) {
            log("Read firmware version")
            peripheral.readValue(for: version)
        }
        if let event = characteristics.first(where: { $0.uuid == Self.eventUUID }) {
            log("Subscribe to ANCS events")
            peripheral.setNotifyValue(true, for: event)
        }
        guard state == .pairing else { return }
        guard let paired = characteristics.first(where: { $0.uuid == Self.pairedUUID }) else {
            log("Paired characteristic not found", error: error)
            pairingFailed()
            return
        }
        log("Read paired characteristic, waiting for pairing")
        peripheral.readValue(for: paired)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        if characteristic.uuid == Self.eventUUID {
            if error == nil, let data = characteristic.value {
                log("ANCS received: \(String(decoding: data, as: UTF8.self))")
            } else {
                log("ANCS event failed", error: error)
            }
            return
        }
        if characteristic.uuid == Self.versionUUID {
            if error == nil, let data = characteristic.value {
                firmwareVersion = String(decoding: data, as: UTF8.self)
                log("Received firmware version \(firmwareVersion ?? "")")
            } else {
                log("Reading firmware version failed", error: error)
            }
            return
        }
        guard state == .pairing, characteristic.uuid == Self.pairedUUID else { return }
        guard error == nil else {
            log("Reading paired characteristic failed", error: error)
            pairingFailed()
            return
        }
        log("Paired")
        savedID = peripheral.identifier
        problem = nil
        state = .connected
    }
}
