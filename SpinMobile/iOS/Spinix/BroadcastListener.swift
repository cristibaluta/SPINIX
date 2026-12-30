//
//  BroadcastListener.swift
//  Spinix
//

#if DEBUG
import CoreBluetooth
import Foundation
import Observation
import SpinixSDK

/// Debug builds only: listens for the values SpinTX broadcasts for SpinRX, without
/// connecting. Only works with the app in the foreground.
@Observable
final class BroadcastListener: NSObject {

    /// Latest broadcast of one SpinTX.
    struct Device: Identifiable {
        let id: UUID
        var name: String?
        var rssi: Int
        var lastSeen: Date
        var values: SpinTXBroadcast
        var bytes: [UInt8]
    }

    private(set) var bluetoothState = CBManagerState.unknown
    /// In the order they were first heard.
    private(set) var devices: [Device] = []

    @ObservationIgnored private var central: CBCentralManager?
    @ObservationIgnored private var listening = false

    func start() {
        listening = true
        if central == nil {
            central = CBCentralManager(delegate: self, queue: .main)  // scans once powered on
        } else {
            scan()
        }
    }

    func stop() {
        listening = false
        if central?.state == .poweredOn {
            central?.stopScan()
        }
    }

    private func scan() {
        guard listening, let central, central.state == .poweredOn else { return }
        // The broadcast has no service UUID to filter on. Duplicates: the values change
        // while the device stays the same.
        central.scanForPeripherals(withServices: nil,
                                   options: [CBCentralManagerScanOptionAllowDuplicatesKey: true])
    }
}

extension BroadcastListener: CBCentralManagerDelegate {
    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        bluetoothState = central.state
        scan()
    }

    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                        advertisementData: [String: Any], rssi RSSI: NSNumber) {
        guard let data = advertisementData[CBAdvertisementDataManufacturerDataKey] as? Data,
              let values = SpinTXBroadcast(manufacturerData: data) else { return }
        let name = advertisementData[CBAdvertisementDataLocalNameKey] as? String ?? peripheral.name
        var device = Device(id: peripheral.identifier, name: name, rssi: RSSI.intValue,
                            lastSeen: Date(), values: values, bytes: Array(data))
        if let index = devices.firstIndex(where: { $0.id == device.id }) {
            // The name is in the scan response: not every report has it.
            device.name = name ?? devices[index].name
            devices[index] = device
        } else {
            devices.append(device)
        }
    }
}
#endif
