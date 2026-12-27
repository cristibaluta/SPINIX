//
//  SpinTXConnection.swift
//  Spinix
//

import CoreBluetooth
import Foundation
import Observation
import SpinixSDK

/// Finds the SpinTX bike computer, stays connected and keeps its latest values.
/// Protocol: SpinTX core/ble_protocol.h.
@Observable
final class SpinTXConnection: NSObject {

    enum State {
        case bluetoothOff
        case unauthorized
        case scanning
        case connecting
        case connected
    }

    enum TrackDownload: Equatable {
        case idle
        case receiving(bytes: Int)
        /// The whole track file (see `TrackFile`).
        case done(String)
    }

    enum TrackClear: Equatable {
        case idle
        case clearing
        case cleared
        case failed
    }

    private(set) var state = State.bluetoothOff
    /// Name of the SpinTX in use (e.g. "spn-t"); nil while none is.
    private(set) var deviceName: String?
    private(set) var values = BikeValues()
    /// Last line received, without the trailing newline.
    private(set) var rawLine = ""
    /// Wheel circumference stored on SpinTX; nil until it has been read after connecting.
    private(set) var wheelCircumferenceMm: Int?
    /// Result of the last command sent, for the UI.
    private(set) var commandStatus: String?
    private(set) var trackDownload = TrackDownload.idle
    private(set) var trackClear = TrackClear.idle
    /// Firmware version of the SpinTX in use, e.g. "1.0"; nil until read after connecting.
    private(set) var firmwareVersion: String?

    var isConnected: Bool { state == .connected }

    private static let serviceUUID = CBUUID(string: "25AE1441-05D3-4C5B-8281-93D4E07420CF")
    private static let characteristicUUID = CBUUID(string: "25AE1442-05D3-4C5B-8281-93D4E07420CF")

    @ObservationIgnored private var central: CBCentralManager!
    @ObservationIgnored private var peripheral: CBPeripheral?
    @ObservationIgnored private var characteristic: CBCharacteristic?
    @ObservationIgnored private var receiver = SpinTXReceiver()
    @ObservationIgnored private var reportWriteResult = false

    override init() {
        super.init()
        central = CBCentralManager(delegate: self, queue: .main)
    }

    // MARK: Commands

    func setWheel(circumferenceMm: Int) {
        send(.setWheel(circumferenceMm: circumferenceMm))
    }

    func setLed(_ color: SpinTXCommand.LedColor) {
        send(.setLed(color))
    }

    /// Copies the whole track file from SpinTX; follow `trackDownload`.
    func downloadTrack() {
        guard isConnected else { return }
        trackDownload = .receiving(bytes: 0)
        send(.getTrack, reportStatus: false)
    }

    /// Deletes the track recorded on SpinTX; follow `trackClear`.
    func clearTrack() {
        guard isConnected else { return }
        trackClear = .clearing
        send(.clearTrack, reportStatus: false)
    }

    private func send(_ command: SpinTXCommand, reportStatus: Bool = true) {
        guard let peripheral, let characteristic else {
            commandStatus = "Not connected"
            return
        }
        reportWriteResult = reportStatus
        if reportStatus {
            commandStatus = "Sending…"
        }
        peripheral.writeValue(Data(command.bytes), for: characteristic, type: .withResponse)
    }

    // MARK: Lifecycle

    private func scan() {
        guard central.state == .poweredOn else { return }
        resetSession()
        // SpinTX takes one connection and stops advertising while it has one, and iOS
        // leaves peripherals already connected to the phone (e.g. by another app) out
        // of scan results. Share that connection instead.
        if let connected = central.retrieveConnectedPeripherals(withServices: [Self.serviceUUID]).first {
            connect(connected)
            return
        }
        state = .scanning
        central.scanForPeripherals(withServices: [Self.serviceUUID])
    }

    private func connect(_ peripheral: CBPeripheral) {
        self.peripheral = peripheral
        deviceName = peripheral.name
        state = .connecting
        central.connect(peripheral)
    }

    private func resetSession() {
        peripheral = nil
        deviceName = nil
        characteristic = nil
        receiver.reset()
        values = BikeValues()
        rawLine = ""
        wheelCircumferenceMm = nil
        commandStatus = nil
        firmwareVersion = nil
        if trackClear == .clearing {
            trackClear = .idle
        }
        if case .receiving = trackDownload {
            trackDownload = .idle
        }
    }

    // MARK: Received data

    private func receive(_ data: Data) {
        for message in receiver.receive(data) {
            switch message {
            case .live(let line):
                values.apply(line: line)
                rawLine = line
            case .wheel(let mm):
                wheelCircumferenceMm = mm
            case .trackStarted:
                trackDownload = .receiving(bytes: 0)
            case .track(let text):
                trackDownload = .done(text)
            case .trackCleared(let ok):
                trackClear = ok ? .cleared : .failed
            case .version(let version):
                firmwareVersion = version
            }
        }
        if case .receiving = trackDownload {
            trackDownload = .receiving(bytes: receiver.trackBytesReceived)
        }
    }
}

extension SpinTXConnection: CBCentralManagerDelegate {
    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        switch central.state {
        case .poweredOn:
            scan()
        case .unauthorized:
            resetSession()
            state = .unauthorized
        default:
            resetSession()
            state = .bluetoothOff
        }
    }

    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                        advertisementData: [String: Any], rssi RSSI: NSNumber) {
        guard self.peripheral == nil else { return }
        central.stopScan()
        connect(peripheral)
        // The name is in the scan response; peripheral.name may still be nil here.
        deviceName = advertisementData[CBAdvertisementDataLocalNameKey] as? String ?? deviceName
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        deviceName = peripheral.name ?? deviceName
        peripheral.delegate = self
        peripheral.discoverServices([Self.serviceUUID])
    }

    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        scan()
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        scan()
    }
}

extension SpinTXConnection: CBPeripheralDelegate {
    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard let service = peripheral.services?.first(where: { $0.uuid == Self.serviceUUID }) else {
            central.cancelPeripheralConnection(peripheral)
            return
        }
        peripheral.discoverCharacteristics([Self.characteristicUUID], for: service)
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        guard let characteristic = service.characteristics?.first(where: { $0.uuid == Self.characteristicUUID }) else {
            central.cancelPeripheralConnection(peripheral)
            return
        }
        self.characteristic = characteristic
        peripheral.setNotifyValue(true, for: characteristic)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateNotificationStateFor characteristic: CBCharacteristic, error: Error?) {
        guard error == nil, characteristic.isNotifying else {
            central.cancelPeripheralConnection(peripheral)
            return
        }
        state = .connected
        // SpinTX replies once subscribed
        send(.getWheel, reportStatus: false)
        send(.getVersion, reportStatus: false)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard error == nil, let data = characteristic.value else { return }
        receive(data)
    }

    func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        if error != nil, trackClear == .clearing {
            trackClear = .failed
        }
        guard reportWriteResult else { return }
        commandStatus = error.map { "Failed: \($0.localizedDescription)" } ?? "Sent"
    }

    func peripheral(_ peripheral: CBPeripheral, didModifyServices invalidatedServices: [CBService]) {
        if invalidatedServices.contains(where: { $0.uuid == Self.serviceUUID }) {
            central.cancelPeripheralConnection(peripheral)
        }
    }
}
