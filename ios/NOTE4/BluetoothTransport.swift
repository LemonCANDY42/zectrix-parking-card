import Foundation
@preconcurrency import CoreBluetooth

enum TransportError: LocalizedError {
    case message(String)
    var errorDescription: String? { if case let .message(text) = self { return text }; return nil }
}

@MainActor
final class BluetoothTransport: NSObject, @preconcurrency CBCentralManagerDelegate, @preconcurrency CBPeripheralDelegate {
    private let serviceID = CBUUID(string: "F4280001-A6FE-4CF1-9CD4-67BABE014000")
    private let rxID = CBUUID(string: "F4280002-A6FE-4CF1-9CD4-67BABE014000")
    private let txID = CBUUID(string: "F4280003-A6FE-4CF1-9CD4-67BABE014000")
    private var central: CBCentralManager!
    private var discovered: [UUID: CBPeripheral] = [:]
    private var peripheral: CBPeripheral?
    private var rx: CBCharacteristic?
    private var tx: CBCharacteristic?
    private var connectWait: CheckedContinuation<Void, Error>?
    private var writeWait: CheckedContinuation<Void, Error>?
    private var readWait: CheckedContinuation<Data, Error>?
    private var timer: Task<Void, Never>?
    private var scanning = false
    private var inFlight = false
    private var authenticated = false
    var isReady: Bool { central.state == .poweredOn && peripheral?.state == .connected && rx != nil && tx != nil && authenticated }
    var connectionState: String { isReady ? "ready" : connectWait != nil ? "connecting" : "disconnected" }
    var deviceID: String? { isReady ? peripheral?.identifier.uuidString : nil }

    override init() { super.init(); central = CBCentralManager(delegate: self, queue: .main) }
    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        if central.state != .poweredOn { fail(TransportError.message("请打开蓝牙，并允许 NOTE4 使用蓝牙")) }
    }
    func scan() async throws -> [[String: String]] {
        guard !scanning, !inFlight else { throw TransportError.message("蓝牙操作正在进行") }
        for _ in 0..<20 where central.state == .unknown {
            try await Task.sleep(nanoseconds: 100_000_000)
        }
        guard central.state == .poweredOn else { throw TransportError.message("请打开蓝牙，并允许 NOTE4 使用蓝牙") }
        scanning = true
        discovered.removeAll()
        // A system-connected peripheral may no longer advertise. Attach locally before using it.
        for device in central.retrieveConnectedPeripherals(withServices: [serviceID]) {
            discovered[device.identifier] = device
        }
        if let peripheral, peripheral.state == .connected { discovered[peripheral.identifier] = peripheral }
        central.scanForPeripherals(withServices: [serviceID])
        defer { central.stopScan(); scanning = false }
        try await Task.sleep(nanoseconds: 4_000_000_000)
        return discovered.values.sorted { $0.identifier.uuidString < $1.identifier.uuidString }.map {
            ["id": $0.identifier.uuidString, "name": $0.name ?? "NOTE4 Manager"]
        }
    }
    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral, advertisementData: [String: Any], rssi RSSI: NSNumber) {
        discovered[peripheral.identifier] = peripheral
    }
    func connect(id: String) async throws {
        guard !inFlight, connectWait == nil, let uuid = UUID(uuidString: id), let target = discovered[uuid] else {
            throw TransportError.message("请重新搜索设备")
        }
        if peripheral?.identifier == uuid, isReady { return }
        let alreadyAttached = peripheral === target && target.state == .connected
        if let old = peripheral, old !== target { central.cancelPeripheralConnection(old) }
        authenticated = false
        rx = nil; tx = nil; peripheral = target; target.delegate = self
        try await withCheckedThrowingContinuation { continuation in
            connectWait = continuation
            armTimeout(seconds: 40)
            if alreadyAttached { target.discoverServices([serviceID]) }
            else { central.connect(target) }
        }
    }
    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        guard peripheral === self.peripheral else { return }
        peripheral.discoverServices([serviceID])
    }
    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        guard peripheral === self.peripheral else { return }
        fail(error ?? TransportError.message("蓝牙连接失败"))
    }
    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        guard peripheral === self.peripheral else { return }
        rx = nil; tx = nil
        fail(error ?? TransportError.message("设备已断开，请唤醒并重新连接"))
    }
    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard peripheral === self.peripheral, connectWait != nil else { return }
        if let error { fail(error); return }
        guard let service = peripheral.services?.first(where: { $0.uuid == serviceID }) else {
            fail(TransportError.message("设备不支持 NOTE4 管理协议")); return
        }
        peripheral.discoverCharacteristics([rxID, txID], for: service)
    }
    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        guard peripheral === self.peripheral, connectWait != nil else { return }
        if let error { fail(error); return }
        rx = service.characteristics?.first { $0.uuid == rxID }
        tx = service.characteristics?.first { $0.uuid == txID }
        guard rx != nil, let tx else { fail(TransportError.message("蓝牙服务不完整")); return }
        // Reading an authenticated characteristic invokes iOS secure pairing.
        peripheral.readValue(for: tx)
    }
    func peripheral(_ peripheral: CBPeripheral, didModifyServices invalidatedServices: [CBService]) {
        guard peripheral === self.peripheral, invalidatedServices.contains(where: { $0.uuid == serviceID }) else { return }
        rx = nil; tx = nil
        fail(TransportError.message("设备服务已更新，请重新连接"))
    }
    private func armTimeout(seconds: UInt64 = 30) {
        timer?.cancel()
        timer = Task { [weak self] in
            do { try await Task.sleep(nanoseconds: seconds * 1_000_000_000) } catch { return }
            guard let self else { return }
            self.fail(TransportError.message("蓝牙操作超时，请重新连接"))
            if let peripheral = self.peripheral { self.central.cancelPeripheralConnection(peripheral) }
        }
    }
    private func fail(_ error: Error) {
        authenticated = false
        timer?.cancel(); timer = nil
        let c = connectWait; connectWait = nil; c?.resume(throwing: error)
        let w = writeWait; writeWait = nil; w?.resume(throwing: error)
        let r = readWait; readWait = nil; r?.resume(throwing: error)
    }
    private func write(_ data: Data) async throws {
        guard isReady, let peripheral, let rx else { throw TransportError.message("蓝牙未连接") }
        try await withCheckedThrowingContinuation { continuation in
            writeWait = continuation; armTimeout()
            peripheral.writeValue(data, for: rx, type: .withResponse)
        }
    }
    private func read() async throws -> Data {
        guard isReady, let peripheral, let tx else { throw TransportError.message("蓝牙未连接") }
        return try await withCheckedThrowingContinuation { continuation in
            readWait = continuation; armTimeout(); peripheral.readValue(for: tx)
        }
    }
    func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        guard peripheral === self.peripheral, characteristic === rx else { return }
        if let error { fail(error); return }
        timer?.cancel(); let wait = writeWait; writeWait = nil; wait?.resume()
    }
    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        guard peripheral === self.peripheral, characteristic === tx else { return }
        if let error { fail(error); return }
        timer?.cancel()
        if let wait = connectWait {
            guard characteristic.value != nil else { fail(TransportError.message("设备返回空数据")); return }
            authenticated = true; connectWait = nil; wait.resume(); return
        }
        let wait = readWait; readWait = nil
        if let value = characteristic.value { wait?.resume(returning: value) }
        else { wait?.resume(throwing: TransportError.message("设备返回空数据")) }
    }
    static func crc32(_ data: Data) -> UInt32 {
        var crc: UInt32 = 0xffffffff
        for byte in data { crc ^= UInt32(byte); for _ in 0..<8 { crc = (crc >> 1) ^ ((crc & 1) == 1 ? 0xedb88320 : 0) } }
        return ~crc
    }
    private func little(_ value: UInt32) -> Data { Data((0..<4).map { UInt8(truncatingIfNeeded: value >> ($0 * 8)) }) }
    private func uint32(_ data: Data, at index: Int) -> UInt32 {
        (0..<4).reduce(0) { $0 | (UInt32(data[index + $1]) << ($1 * 8)) }
    }
    func rpc(_ request: [String: Any]) async throws -> Any {
        guard !inFlight else { throw TransportError.message("请等待当前传输完成") }
        inFlight = true; defer { inFlight = false }
        let body = try JSONSerialization.data(withJSONObject: request, options: [.sortedKeys])
        guard body.count <= 800 * 1024, let peripheral else { throw TransportError.message("请求过大或蓝牙未连接") }
        try await write(Data([1]) + little(UInt32(body.count)) + little(Self.crc32(body)))
        let chunkSize = min(180, peripheral.maximumWriteValueLength(for: .withResponse) - 5)
        guard chunkSize > 0 else { throw TransportError.message("蓝牙数据包大小不支持") }
        for offset in stride(from: 0, to: body.count, by: chunkSize) {
            try Task.checkCancellation()
            try await write(Data([2]) + little(UInt32(offset)) + body.subdata(in: offset..<min(offset + chunkSize, body.count)))
        }
        try await write(Data([3]))
        let deadline = Date().addingTimeInterval(60)
        var control = Data()
        repeat {
            control = try await read()
            guard control.count == 9 else { throw TransportError.message("蓝牙响应格式错误") }
            if control[0] == 3 { break }
            guard control[0] == 2 else { throw TransportError.message("设备传输校验失败") }
            try await Task.sleep(nanoseconds: 150_000_000)
        } while Date() < deadline
        guard control[0] == 3 else { throw TransportError.message("设备处理超时，请重新读取状态") }
        let count = Int(uint32(control, at: 1)), crc = uint32(control, at: 5)
        guard count <= 800 * 1024 else { throw TransportError.message("设备响应过大") }
        var response = Data(); response.reserveCapacity(count)
        while response.count < count {
            try await write(Data([4]) + little(UInt32(response.count)))
            let chunk = try await read()
            guard chunk.count > 5, chunk[0] == 5, uint32(chunk, at: 1) == response.count,
                  response.count + chunk.count - 5 <= count else { throw TransportError.message("蓝牙分块顺序错误") }
            response.append(chunk.dropFirst(5))
        }
        guard Self.crc32(response) == crc else { throw TransportError.message("蓝牙响应完整性校验失败") }
        let result = try JSONSerialization.jsonObject(with: response)
        try await write(Data([6]))
        return result
    }
}
