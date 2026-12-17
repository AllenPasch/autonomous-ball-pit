import CoreBluetooth
import Foundation

/// Bluetooth LE link to the ESP32 (esp32/src/ble_link.h). Commands go to CMD, status JSON arrives on STATUS.
/// The first read of STATUS needs an encrypted link, so iOS/macOS asks for the pit's 6-digit PIN once.
@MainActor
final class BLELink: NSObject {
    static let service = CBUUID(string: "6b1d0001-5f1a-4d2e-9c55-ba11b17b0a11")
    static let command = CBUUID(string: "6b1d0002-5f1a-4d2e-9c55-ba11b17b0a11")
    static let status = CBUUID(string: "6b1d0003-5f1a-4d2e-9c55-ba11b17b0a11")

    private let onStatus: (String) -> Void
    private let onState: (Bool) -> Void
    private var central: CBCentralManager?
    private var peripheral: CBPeripheral?
    private var commandChar: CBCharacteristic?
    private var running = false
    private var queue = BLESendQueue()
    private var readingStatus = false

    init(onStatus: @escaping (String) -> Void, onState: @escaping (Bool) -> Void) {
        self.onStatus = onStatus
        self.onState = onState
    }

    func start() {
        running = true
        if central == nil {
            central = CBCentralManager(delegate: self, queue: .main)
        } else {
            scan()
        }
    }

    func stop() {
        running = false
        central?.stopScan()
        if let p = peripheral { central?.cancelPeripheralConnection(p) }
        peripheral = nil
        commandChar = nil
        queue = BLESendQueue()
        readingStatus = false
        onState(false)
    }

    func send(_ text: String) {
        guard commandChar != nil else { return }
        queue.push(text)
        sendNext()
    }

    private func sendNext() {
        guard let p = peripheral, let c = commandChar else { return }
        queue.writeNext { p.writeValue(Data($0.utf8), for: c, type: .withResponse) }
    }

    private func scan() {
        guard running, let central, central.state == .poweredOn, peripheral == nil else { return }
        // Reuse a bonded, already-connected pit first (e.g. after an app restart).
        if let known = central.retrieveConnectedPeripherals(withServices: [Self.service]).first {
            connect(known)
            return
        }
        central.scanForPeripherals(withServices: [Self.service])
    }

    private func connect(_ p: CBPeripheral) {
        central?.stopScan()
        peripheral = p
        p.delegate = self
        central?.connect(p)
    }

    private func lost() {
        peripheral = nil
        commandChar = nil
        queue = BLESendQueue()
        readingStatus = false
        onState(false)
        Task { @MainActor in
            try? await Task.sleep(nanoseconds: 1_000_000_000)
            self.scan()
        }
    }
}

extension BLELink: CBCentralManagerDelegate {
    nonisolated func centralManagerDidUpdateState(_ central: CBCentralManager) {
        MainActor.assumeIsolated { self.scan() }
    }

    nonisolated func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                                    advertisementData: [String: Any], rssi RSSI: NSNumber) {
        MainActor.assumeIsolated { if self.running && self.peripheral == nil { self.connect(peripheral) } }
    }

    nonisolated func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        MainActor.assumeIsolated {
            guard self.running && peripheral === self.peripheral else { return }
            peripheral.discoverServices([Self.service])
        }
    }

    nonisolated func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        MainActor.assumeIsolated { if self.running && peripheral === self.peripheral { self.lost() } }
    }

    nonisolated func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        MainActor.assumeIsolated { if self.running && peripheral === self.peripheral { self.lost() } }
    }
}

extension BLELink: CBPeripheralDelegate {
    nonisolated func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        MainActor.assumeIsolated {
            guard self.running, peripheral === self.peripheral,
                  let s = peripheral.services?.first(where: { $0.uuid == Self.service }) else { return }
            peripheral.discoverCharacteristics([Self.command, Self.status], for: s)
        }
    }

    nonisolated func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        MainActor.assumeIsolated {
            guard self.running, peripheral === self.peripheral, let chars = service.characteristics else { return }
            self.commandChar = chars.first { $0.uuid == Self.command }
            if let status = chars.first(where: { $0.uuid == Self.status }) {
                peripheral.readValue(for: status)  // triggers pairing (PIN) on the first connection
                peripheral.setNotifyValue(true, for: status)
            }
        }
    }

    nonisolated func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        MainActor.assumeIsolated {
            guard peripheral === self.peripheral, characteristic === self.commandChar else { return }
            queue.complete(error == nil)
            if error != nil {
                central?.cancelPeripheralConnection(peripheral)
                lost()
            } else {
                sendNext()
            }
        }
    }

    nonisolated func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        MainActor.assumeIsolated {
            guard self.running, peripheral === self.peripheral, characteristic.uuid == Self.status else { return }
            guard error == nil, let data = characteristic.value,
                  let json = String(data: data, encoding: .utf8) else { self.readingStatus = false; return }
            if json == "!" {
                if !self.readingStatus {
                    self.readingStatus = true
                    peripheral.readValue(for: characteristic)
                }
                return
            }
            self.readingStatus = false
            guard json.hasPrefix("{"), json.hasSuffix("}") else { return }
            self.onState(true)
            self.onStatus(json)
        }
    }
}
