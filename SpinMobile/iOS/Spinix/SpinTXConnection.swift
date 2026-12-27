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

    private(set) var state = State.bluetoothOff
    private(set) var values = BikeValues()
    /// Last line received, without the trailing newline.
    private(set) var rawLine = ""
    /// Result of the last command sent, for the UI.
    private(set) var commandStatus: String?

    var isConnected: Bool { state == .connected }

    private static let serviceUUID = CBUUID(string: "25AE1441-05D3-4C5B-8281-93D4E07420CF")
    private static let characteristicUUID = CBUUID(string: "25AE1442-05D3-4C5B-8281-93D4E07420CF")

    @ObservationIgnored private var central: CBCentralManager!
    @ObservationIgnored private var peripheral: CBPeripheral?
    @ObservationIgnored private var characteristic: CBCharacteristic?
    @ObservationIgnored private var receiver = SpinTXReceiver()

    override init() {
        super.init()
        central = CBCentralManager(delegate: self, queue: .main)
    }

    // MARK: Commands

    /// Firmware stores the wheel diameter (0.3 .. 1.5 m, exclusive).
    static let circumferenceRangeMm = 950...4700

    func setWheel(circumferenceMm: Int) {
        let diameterM = Double(circumferenceMm) / 1000 / Double.pi
        send(String(format: "SET_WHEEL:%.4f", diameterM))
    }

    func setLed(_ command: String) {
        send(command)
    }

    private func send(_ command: String) {
        guard let peripheral, let characteristic else {
            commandStatus = "Not connected"
            return
        }
        commandStatus = "Sending…"
        peripheral.writeValue(Data(command.utf8), for: characteristic, type: .withResponse)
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
        state = .connecting
        central.connect(peripheral)
    }

    private func resetSession() {
        peripheral = nil
        characteristic = nil
        receiver.reset()
        values = BikeValues()
        rawLine = ""
        commandStatus = nil
    }

    // MARK: Received data

    private func receive(_ data: Data) {
        for message in receiver.receive(data) {
            if case .live(let line) = message {
                values.apply(line: line)
                rawLine = line
            }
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
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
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
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard error == nil, let data = characteristic.value else { return }
        receive(data)
    }

    func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        commandStatus = error.map { "Failed: \($0.localizedDescription)" } ?? "Sent"
    }

    func peripheral(_ peripheral: CBPeripheral, didModifyServices invalidatedServices: [CBService]) {
        if invalidatedServices.contains(where: { $0.uuid == Self.serviceUUID }) {
            central.cancelPeripheralConnection(peripheral)
        }
    }
}
