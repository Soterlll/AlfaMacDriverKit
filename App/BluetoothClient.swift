import Foundation
import IOKit
import OSLog
import Security

private let alfaBluetoothHCIEventMonitorLogger = Logger(
  subsystem: "com.MohallabKanan.AlfaMacDriver",
  category: "BluetoothHCIEventMonitor"
)

enum AlfaBluetoothFirmwareState: UInt32, Sendable {
  case empty = 0
  case receiving = 1
  case ready = 2
  case initializing = 3
  case initialized = 4
  case failed = 5
  case canceled = 6
}

struct AlfaBluetoothFirmwareStatus: Equatable, Sendable {
  let state: AlfaBluetoothFirmwareState
  let expectedBytes: UInt64
  let receivedBytes: UInt64
  let deviceIdentifier: UInt32
  let firmwareVersion: UInt32
  let firmwareFlavor: UInt32
  let initializationError: UInt32
}

struct AlfaBluetoothControllerInfo: Equatable, Sendable {
  let address: String
  let hciVersion: UInt8
  let hciRevision: UInt16
  let manufacturer: UInt16
  let lmpVersion: UInt8
  let lmpSubversion: UInt16
}

struct AlfaBluetoothBufferInfo: Equatable, Sendable {
  let aclDataPacketLength: UInt16
  let totalACLDataPackets: UInt16
}

enum AlfaBluetoothCommandEventKind: Equatable, Sendable {
  case complete
  case status
}

struct AlfaBluetoothCommandResult: Equatable, Sendable {
  let kind: AlfaBluetoothCommandEventKind
  let opcode: UInt16
  let status: UInt8
  let parameters: Data
}

enum AlfaBluetoothLinkTransport: Equatable, Sendable {
  case classic
  case lowEnergy
}

struct AlfaBluetoothConnectionComplete: Equatable, Sendable {
  let status: UInt8
  let handle: UInt16
  let address: String
  let addressType: UInt8
  let transport: AlfaBluetoothLinkTransport
}

enum AlfaBluetoothSecurityEvent: Equatable, Sendable {
  case ioCapabilityRequest(address: String)
  case userConfirmationRequest(address: String, numericValue: UInt32)
  case pinCodeRequest(address: String)
  case linkKeyRequest(address: String)
  case linkKeyNotification(address: String, key: Data, keyType: UInt8)
  case authenticationComplete(status: UInt8, handle: UInt16)
  case encryptionChanged(status: UInt8, handle: UInt16, enabled: Bool)
  case encryptionKeyRefreshed(status: UInt8, handle: UInt16)
  case disconnectionComplete(status: UInt8, handle: UInt16, reason: UInt8)
  case simplePairingComplete(status: UInt8, address: String)
}

struct AlfaBluetoothLinkDisconnection: Error, Equatable, LocalizedError,
  Sendable
{
  let status: UInt8
  let handle: UInt16
  let reason: UInt8

  var errorDescription: String? {
    if status != 0 {
      return
        "The controller reported a failed Bluetooth disconnection event with HCI status 0x\(String(status, radix: 16))."
    }
    return "The Bluetooth link disconnected with HCI reason 0x\(String(reason, radix: 16))."
  }
}

struct AlfaBluetoothHCIConnectionEventSnapshot: Equatable, Sendable {
  let completedPacketEvents: Int
  let connectionUpdateEvents: Int
  let otherEvents: Int
  let disconnection: AlfaBluetoothLinkDisconnection?
}

struct AlfaBluetoothHCIConnectionEventTracker: Sendable {
  let handle: UInt16

  private(set) var completedPacketEvents = 0
  private(set) var connectionUpdateEvents = 0
  private(set) var otherEvents = 0
  private(set) var disconnection: AlfaBluetoothLinkDisconnection?

  mutating func consume(_ event: Data) {
    if case .disconnectionComplete(let status, let eventHandle, let reason) =
      AlfaBluetoothClient.parseSecurityEvent(event),
      eventHandle == handle
    {
      disconnection = AlfaBluetoothLinkDisconnection(
        status: status,
        handle: eventHandle,
        reason: reason
      )
      return
    }
    let bytes = [UInt8](event)
    if bytes.first == 0x13 {
      completedPacketEvents += 1
    } else if bytes.count >= 6, bytes[0] == 0x3e, bytes[2] == 0x03,
      bytes.readBluetoothUInt16(at: 4) & 0x0fff == handle
    {
      connectionUpdateEvents += 1
    } else {
      otherEvents += 1
    }
  }

  var snapshot: AlfaBluetoothHCIConnectionEventSnapshot {
    AlfaBluetoothHCIConnectionEventSnapshot(
      completedPacketEvents: completedPacketEvents,
      connectionUpdateEvents: connectionUpdateEvents,
      otherEvents: otherEvents,
      disconnection: disconnection
    )
  }
}

final class AlfaBluetoothHCIConnectionEventMonitor: @unchecked Sendable {
  private enum State {
    case idle
    case running
    case stopping
    case stopped
  }

  private let readEvent: () throws -> Data
  private let cancelEventRead: () -> Void
  private let cancelACLRead: () -> Void
  private let lock = NSLock()
  private let workerGroup = DispatchGroup()
  private let workerQueue = DispatchQueue(
    label: "com.MohallabKanan.AlfaMacDriver.BluetoothHCIEventMonitor",
    qos: .userInitiated
  )
  private var state = State.idle
  private var tracker: AlfaBluetoothHCIConnectionEventTracker
  private var eventReadFailure: String?

  convenience init(handle: UInt16) {
    let eventClient = AlfaBluetoothClient(
      transport: IOKitBluetoothControlTransport()
    )
    self.init(
      handle: handle,
      readEvent: { try eventClient.nextEvent() },
      cancelEventRead: {
        try? AlfaBluetoothClient(
          transport: IOKitBluetoothControlTransport()
        ).cancelPendingEventRead()
      },
      cancelACLRead: {
        try? AlfaBluetoothClient(
          transport: IOKitBluetoothControlTransport()
        ).cancelPendingAclRead()
      }
    )
  }

  init(
    handle: UInt16,
    readEvent: @escaping () throws -> Data,
    cancelEventRead: @escaping () -> Void,
    cancelACLRead: @escaping () -> Void
  ) {
    tracker = AlfaBluetoothHCIConnectionEventTracker(handle: handle)
    self.readEvent = readEvent
    self.cancelEventRead = cancelEventRead
    self.cancelACLRead = cancelACLRead
  }

  func start() {
    lock.lock()
    guard state == .idle else {
      lock.unlock()
      return
    }
    state = .running
    lock.unlock()

    workerGroup.enter()
    workerQueue.async { [weak self] in
      defer { self?.workerGroup.leave() }
      self?.run()
    }
  }

  func stop() {
    lock.lock()
    let shouldCancel = state == .running
    if shouldCancel {
      state = .stopping
    }
    lock.unlock()
    if shouldCancel {
      cancelEventRead()
    }
    workerGroup.wait()
  }

  var snapshot: AlfaBluetoothHCIConnectionEventSnapshot {
    lock.lock()
    defer { lock.unlock() }
    return tracker.snapshot
  }

  var failureDescription: String? {
    lock.lock()
    defer { lock.unlock() }
    return eventReadFailure
  }

  private func run() {
    defer {
      lock.lock()
      state = .stopped
      let snapshot = tracker.snapshot
      let handle = tracker.handle
      lock.unlock()
      alfaBluetoothHCIEventMonitorLogger.notice(
        "HCI event monitor stopped handle=\(handle, privacy: .public) completed-events=\(snapshot.completedPacketEvents, privacy: .public) connection-updates=\(snapshot.connectionUpdateEvents, privacy: .public) other-events=\(snapshot.otherEvents, privacy: .public) disconnected=\(snapshot.disconnection != nil, privacy: .public)"
      )
    }

    while isRunning {
      do {
        let event = try readEvent()
        lock.lock()
        tracker.consume(event)
        let disconnection = tracker.disconnection
        lock.unlock()
        if let disconnection {
          alfaBluetoothHCIEventMonitorLogger.error(
            "Bluetooth link disconnected handle=\(disconnection.handle, privacy: .public) status=0x\(String(disconnection.status, radix: 16), privacy: .public) reason=0x\(String(disconnection.reason, radix: 16), privacy: .public)"
          )
          cancelACLRead()
          return
        }
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      } catch {
        guard isRunning else {
          return
        }
        lock.lock()
        eventReadFailure = String(reflecting: error)
        lock.unlock()
        alfaBluetoothHCIEventMonitorLogger.error(
          "HCI event monitor failed error=\(String(reflecting: error), privacy: .public)"
        )
        cancelACLRead()
        return
      }
    }
  }

  private var isRunning: Bool {
    lock.lock()
    defer { lock.unlock() }
    return state == .running
  }
}

struct AlfaBluetoothPairingResult: Equatable, Sendable {
  let handle: UInt16
  let encrypted: Bool
}

protocol AlfaBluetoothControlTransport {
  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data
}

enum AlfaBluetoothClientError: Error, Equatable {
  case invalidFirmwareSize(Int)
  case invalidStatusLength(Int)
  case unsupportedStatusVersion(UInt32)
  case invalidFirmwareState(UInt32)
  case initializationDidNotComplete(AlfaBluetoothFirmwareState, UInt32)
  case malformedHciEvent
  case hciCommandFailed(UInt16, UInt8)
  case invalidHciParameterLength(Int)
  case malformedAclPacket
  case invalidLinkKey
  case pairingTimedOut
  case lowEnergyConnectionCancellationTimedOut
}

struct AlfaBluetoothClient {
  static let maximumFirmwareSize = 16 * 1024 * 1024
  static let maximumInBandInputSize = 4096
  static let appendHeaderSize = 16
  static let chunkSize = maximumInBandInputSize - appendHeaderSize

  private enum Selector {
    static let begin: UInt32 = 1
    static let append: UInt32 = 2
    static let initialize: UInt32 = 3
    static let status: UInt32 = 4
    static let hciReset: UInt32 = 5
    static let hciReadLocalVersion: UInt32 = 6
    static let hciReadAddress: UInt32 = 7
    static let hciSetScanParameters: UInt32 = 8
    static let hciStartScan: UInt32 = 9
    static let hciStopScan: UInt32 = 10
    static let hciNextEvent: UInt32 = 11
    static let hciCancelEventRead: UInt32 = 12
    static let hciSetEventMask: UInt32 = 13
    static let hciSetLeEventMask: UInt32 = 14
    static let hciCommand: UInt32 = 15
    static let hciReadAcl: UInt32 = 16
    static let hciWriteAcl: UInt32 = 17
    static let hciCancelAclRead: UInt32 = 18
  }

  private let transport: any AlfaBluetoothControlTransport

  init(transport: any AlfaBluetoothControlTransport) {
    self.transport = transport
  }

  func load(firmware: Data) throws -> AlfaBluetoothFirmwareStatus {
    guard !firmware.isEmpty, firmware.count <= Self.maximumFirmwareSize else {
      throw AlfaBluetoothClientError.invalidFirmwareSize(firmware.count)
    }
    _ = try transport.call(
      selector: Selector.begin,
      input: Self.beginRequest(size: firmware.count),
      outputSize: 0
    )

    var offset = 0
    while offset < firmware.count {
      let end = min(offset + Self.chunkSize, firmware.count)
      _ = try transport.call(
        selector: Selector.append,
        input: Self.appendRequest(
          offset: offset,
          bytes: firmware.subdata(in: offset..<end)
        ),
        outputSize: 0
      )
      offset = end
    }

    _ = try transport.call(
      selector: Selector.initialize,
      input: Data(),
      outputSize: 0
    )
    let currentStatus = try status()
    guard currentStatus.state == .initialized else {
      throw AlfaBluetoothClientError.initializationDidNotComplete(
        currentStatus.state,
        currentStatus.initializationError
      )
    }
    return currentStatus
  }

  func status() throws -> AlfaBluetoothFirmwareStatus {
    let data = try transport.call(
      selector: Selector.status,
      input: Data(),
      outputSize: 40
    )
    return try Self.decodeStatus(data)
  }

  func initializeHci() throws -> AlfaBluetoothControllerInfo {
    _ = try commandComplete(selector: Selector.hciReset, opcode: 0x0c03)
    _ = try commandComplete(
      selector: Selector.hciSetEventMask,
      opcode: 0x0c01
    )
    _ = try commandComplete(
      selector: Selector.hciSetLeEventMask,
      opcode: 0x2001
    )
    let version = try commandComplete(
      selector: Selector.hciReadLocalVersion,
      opcode: 0x1001
    )
    guard version.count == 14 else {
      throw AlfaBluetoothClientError.malformedHciEvent
    }
    let address = try commandComplete(
      selector: Selector.hciReadAddress,
      opcode: 0x1009
    )
    guard address.count == 12 else {
      throw AlfaBluetoothClientError.malformedHciEvent
    }

    let versionBytes = [UInt8](version)
    let addressBytes = [UInt8](address[6..<12]).reversed()
    return AlfaBluetoothControllerInfo(
      address: addressBytes.map { String(format: "%02X", $0) }
        .joined(separator: ":"),
      hciVersion: versionBytes[6],
      hciRevision: versionBytes.readBluetoothUInt16(at: 7),
      manufacturer: versionBytes.readBluetoothUInt16(at: 10),
      lmpVersion: versionBytes[9],
      lmpSubversion: versionBytes.readBluetoothUInt16(at: 12)
    )
  }

  func readBufferSize() throws -> AlfaBluetoothBufferInfo {
    let result = try sendCommand(opcode: 0x1005)
    let bytes = [UInt8](result.parameters)
    guard result.kind == .complete, bytes.count == 7 else {
      throw AlfaBluetoothClientError.malformedHciEvent
    }
    let information = AlfaBluetoothBufferInfo(
      aclDataPacketLength: bytes.readBluetoothUInt16(at: 0),
      totalACLDataPackets: bytes.readBluetoothUInt16(at: 3)
    )
    guard information.aclDataPacketLength > 0,
      information.totalACLDataPackets > 0
    else {
      throw AlfaBluetoothClientError.malformedHciEvent
    }
    return information
  }

  func startDiscovery() throws {
    _ = try commandComplete(
      selector: Selector.hciSetScanParameters,
      opcode: 0x200b
    )
    _ = try commandComplete(selector: Selector.hciStartScan, opcode: 0x200c)
  }

  func stopDiscovery() throws {
    _ = try commandComplete(selector: Selector.hciStopScan, opcode: 0x200c)
  }

  func configureClassicDiscovery() throws {
    for inquiryMode: UInt8 in [2, 1] {
      do {
        _ = try sendCommand(
          opcode: 0x0c45,
          parameters: Data([inquiryMode])
        )
        return
      } catch AlfaBluetoothClientError.hciCommandFailed(_, let status)
        where Self.isUnsupportedCommandStatus(status)
      {
        continue
      }
    }
  }

  func startPreferredDiscovery() throws -> UInt8? {
    for scanningPhys: UInt8 in [0x05, 0x01] {
      do {
        try startExtendedDiscovery(scanningPhys: scanningPhys)
        return scanningPhys
      } catch AlfaBluetoothClientError.hciCommandFailed(_, let status)
        where Self.isUnsupportedCommandStatus(status)
      {
        continue
      }
    }
    try startDiscovery()
    return nil
  }

  func startDiscovery(extendedScanningPhys: UInt8?) throws {
    if let extendedScanningPhys {
      try startExtendedDiscovery(scanningPhys: extendedScanningPhys)
    } else {
      try startDiscovery()
    }
  }

  func stopDiscovery(extendedScanningPhys: UInt8?) throws {
    if extendedScanningPhys != nil {
      _ = try sendCommand(
        opcode: 0x2042,
        parameters: Data([0, 0, 0, 0, 0, 0])
      )
    } else {
      try stopDiscovery()
    }
  }

  private func startExtendedDiscovery(scanningPhys: UInt8) throws {
    guard scanningPhys == 0x01 || scanningPhys == 0x05 else {
      throw AlfaBluetoothClientError.invalidHciParameterLength(0)
    }
    var parameters = Data([0, 0, scanningPhys])
    for phyMask: UInt8 in [0x01, 0x04]
    where scanningPhys & phyMask != 0 {
      parameters.append(1)
      parameters.appendBluetoothLittleEndian(UInt16(0x0060))
      parameters.appendBluetoothLittleEndian(UInt16(0x0030))
    }
    _ = try sendCommand(opcode: 0x2041, parameters: parameters)
    _ = try sendCommand(
      opcode: 0x2042,
      parameters: Data([1, 0, 0, 0, 0, 0])
    )
  }

  func startClassicInquiry() throws {
    _ = try sendCommand(
      opcode: 0x0401,
      parameters: Data([0x33, 0x8b, 0x9e, 0x08, 0x00])
    )
  }

  func cancelClassicInquiry() throws {
    _ = try sendCommand(opcode: 0x0402)
  }

  func requestRemoteName(
    address: String,
    pageScanRepetitionMode: UInt8,
    clockOffset: UInt16
  ) throws {
    guard let addressBytes = Self.addressBytes(address) else {
      throw AlfaBluetoothClientError.malformedHciEvent
    }
    var parameters = Data(addressBytes.reversed())
    parameters.append(pageScanRepetitionMode)
    parameters.append(0)
    parameters.appendBluetoothLittleEndian(clockOffset | 0x8000)
    _ = try sendCommand(opcode: 0x0419, parameters: parameters)
  }

  func createClassicConnection(
    address: String,
    pageScanRepetitionMode: UInt8,
    clockOffset: UInt16
  ) throws {
    guard let addressBytes = Self.addressBytes(address) else {
      throw AlfaBluetoothClientError.malformedHciEvent
    }
    var parameters = Data(addressBytes.reversed())
    parameters.appendBluetoothLittleEndian(UInt16(0xcc18))
    parameters.append(pageScanRepetitionMode)
    parameters.append(0)
    parameters.appendBluetoothLittleEndian(clockOffset | 0x8000)
    parameters.append(1)
    _ = try sendCommand(opcode: 0x0405, parameters: parameters)
  }

  func prepareClassicPairing() throws {
    _ = try sendCommand(opcode: 0x0c56, parameters: Data([1]))
    _ = try sendCommand(opcode: 0x0c20, parameters: Data([1]))
  }

  func prepareClassicAudioLink(handle: UInt16) throws {
    var policyParameters = Data()
    policyParameters.appendBluetoothLittleEndian(handle & 0x0fff)
    policyParameters.appendBluetoothLittleEndian(UInt16(0x0001))
    _ = try sendCommand(opcode: 0x080d, parameters: policyParameters)

    var exitSniffParameters = Data()
    exitSniffParameters.appendBluetoothLittleEndian(handle & 0x0fff)
    do {
      _ = try sendCommand(
        opcode: 0x0804,
        parameters: exitSniffParameters
      )
    } catch AlfaBluetoothClientError.hciCommandFailed(_, let status)
      where status == 0x0c
    {
      // The link is already in Active mode.
    }
  }

  func requestAuthentication(handle: UInt16) throws {
    var parameters = Data()
    parameters.appendBluetoothLittleEndian(handle)
    _ = try sendCommand(opcode: 0x0411, parameters: parameters)
  }

  func replyIoCapability(address: String) throws {
    var parameters = try addressParameters(address)
    parameters.append(0x03)
    parameters.append(0x00)
    parameters.append(0x04)
    _ = try sendCommand(opcode: 0x042b, parameters: parameters)
  }

  func confirmPairing(address: String) throws {
    _ = try sendCommand(
      opcode: 0x042c,
      parameters: try addressParameters(address)
    )
  }

  func replyPinCode(address: String, pin: String = "0000") throws {
    let pinBytes = Array(pin.utf8)
    guard (1...16).contains(pinBytes.count) else {
      throw AlfaBluetoothClientError.invalidHciParameterLength(pinBytes.count)
    }
    var parameters = try addressParameters(address)
    parameters.append(UInt8(pinBytes.count))
    parameters.append(contentsOf: pinBytes)
    parameters.append(
      Data(repeating: 0, count: 16 - pinBytes.count)
    )
    _ = try sendCommand(opcode: 0x040d, parameters: parameters)
  }

  func replyLinkKey(address: String, key: Data?) throws {
    var parameters = try addressParameters(address)
    if let key {
      guard key.count == 16 else {
        throw AlfaBluetoothClientError.invalidLinkKey
      }
      parameters.append(key)
      _ = try sendCommand(opcode: 0x040b, parameters: parameters)
    } else {
      _ = try sendCommand(opcode: 0x040c, parameters: parameters)
    }
  }

  func enableEncryption(handle: UInt16) throws {
    var parameters = Data()
    parameters.appendBluetoothLittleEndian(handle)
    parameters.append(1)
    _ = try sendCommand(opcode: 0x0413, parameters: parameters)
  }

  func readLocalP256PublicKey() throws -> Data {
    _ = try sendCommand(opcode: 0x2025)
    return try waitForLowEnergyMetaEvent(
      subevent: 0x08,
      payloadLength: 64
    )
  }

  func generateDHKey(peerPublicKey: Data) throws -> Data {
    guard peerPublicKey.count == 64 else {
      throw AlfaBluetoothClientError.invalidHciParameterLength(
        peerPublicKey.count
      )
    }
    _ = try sendCommand(opcode: 0x2026, parameters: peerPublicKey)
    return try waitForLowEnergyMetaEvent(
      subevent: 0x09,
      payloadLength: 32
    )
  }

  func enableLowEnergyEncryption(
    handle: UInt16,
    random: UInt64 = 0,
    encryptedDiversifier: UInt16 = 0,
    longTermKey: Data
  ) throws {
    guard longTermKey.count == 16 else {
      throw AlfaBluetoothClientError.invalidLinkKey
    }
    var parameters = Data()
    parameters.appendBluetoothLittleEndian(handle)
    parameters.appendBluetoothLittleEndian(random)
    parameters.appendBluetoothLittleEndian(encryptedDiversifier)
    parameters.append(longTermKey)
    _ = try sendCommand(opcode: 0x2019, parameters: parameters)
  }

  func updateLowEnergyConnection(
    handle: UInt16,
    parameters: AlfaBluetoothLEConnectionParameters
  ) throws {
    var commandParameters = Data()
    commandParameters.appendBluetoothLittleEndian(handle)
    commandParameters.appendBluetoothLittleEndian(parameters.minimumInterval)
    commandParameters.appendBluetoothLittleEndian(parameters.maximumInterval)
    commandParameters.appendBluetoothLittleEndian(parameters.latency)
    commandParameters.appendBluetoothLittleEndian(parameters.supervisionTimeout)
    commandParameters.appendBluetoothLittleEndian(UInt16(0))
    commandParameters.appendBluetoothLittleEndian(UInt16(0))
    _ = try sendCommand(opcode: 0x2013, parameters: commandParameters)
  }

  func createLowEnergyConnection(
    address: String,
    addressType: UInt8,
    initiatingPhys: UInt8? = nil
  ) throws {
    guard addressType <= 3,
      let addressBytes = Self.addressBytes(address)
    else {
      throw AlfaBluetoothClientError.malformedHciEvent
    }
    if let initiatingPhys {
      try createExtendedLowEnergyConnection(
        addressBytes: addressBytes,
        addressType: addressType,
        initiatingPhys: initiatingPhys
      )
      return
    }
    var parameters = Data()
    parameters.appendBluetoothLittleEndian(UInt16(0x0060))
    parameters.appendBluetoothLittleEndian(UInt16(0x0030))
    parameters.append(0)
    parameters.append(addressType & 0x01)
    parameters.append(contentsOf: addressBytes.reversed())
    parameters.append(0)
    parameters.appendBluetoothLittleEndian(UInt16(0x0018))
    parameters.appendBluetoothLittleEndian(UInt16(0x0028))
    parameters.appendBluetoothLittleEndian(UInt16(0))
    parameters.appendBluetoothLittleEndian(UInt16(0x01f4))
    parameters.appendBluetoothLittleEndian(UInt16(0))
    parameters.appendBluetoothLittleEndian(UInt16(0))
    do {
      _ = try sendCommand(opcode: 0x200d, parameters: parameters)
    } catch AlfaBluetoothClientError.hciCommandFailed(_, let status)
      where status == 0x0c
    {
      do {
        try createExtendedLowEnergyConnection(
          addressBytes: addressBytes,
          addressType: addressType,
          initiatingPhys: 0x05
        )
      } catch AlfaBluetoothClientError.hciCommandFailed(0x2043, 0x0c) {
        try cancelLowEnergyConnectionAndWait()
        try createExtendedLowEnergyConnection(
          addressBytes: addressBytes,
          addressType: addressType,
          initiatingPhys: 0x05
        )
      }
    }
  }

  private func createExtendedLowEnergyConnection(
    addressBytes: [UInt8],
    addressType: UInt8,
    initiatingPhys: UInt8
  ) throws {
    guard initiatingPhys == 0x01 || initiatingPhys == 0x05 else {
      throw AlfaBluetoothClientError.invalidHciParameterLength(0)
    }
    var parameters = Data([0, 0, addressType & 0x01])
    parameters.append(contentsOf: addressBytes.reversed())
    parameters.append(initiatingPhys)
    for phyMask: UInt8 in [0x01, 0x04]
    where initiatingPhys & phyMask != 0 {
      parameters.appendBluetoothLittleEndian(UInt16(0x0060))
      parameters.appendBluetoothLittleEndian(UInt16(0x0030))
      parameters.appendBluetoothLittleEndian(UInt16(0x0018))
      parameters.appendBluetoothLittleEndian(UInt16(0x0028))
      parameters.appendBluetoothLittleEndian(UInt16(0))
      parameters.appendBluetoothLittleEndian(UInt16(0x01f4))
      parameters.appendBluetoothLittleEndian(UInt16(0))
      parameters.appendBluetoothLittleEndian(UInt16(0))
    }
    _ = try sendCommand(opcode: 0x2043, parameters: parameters)
  }

  func cancelLowEnergyConnection() throws {
    _ = try sendCommand(opcode: 0x200e)
  }

  func cancelLowEnergyConnectionAndWait() throws {
    do {
      try cancelLowEnergyConnection()
    } catch AlfaBluetoothClientError.hciCommandFailed(0x200e, 0x0c) {
      // The terminal connection event may already be queued.
    }

    let deadline = ContinuousClock.now + .seconds(3)
    while ContinuousClock.now < deadline {
      do {
        let event = try nextEvent()
        guard
          let completed = Self.parseConnectionComplete(event),
          completed.transport == .lowEnergy
        else {
          continue
        }
        if completed.status == 0 {
          try? disconnect(handle: completed.handle)
        }
        return
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      }
    }
    throw AlfaBluetoothClientError.lowEnergyConnectionCancellationTimedOut
  }

  func disconnect(handle: UInt16) throws {
    var parameters = Data()
    parameters.appendBluetoothLittleEndian(handle)
    parameters.append(0x13)
    do {
      _ = try sendCommand(opcode: 0x0406, parameters: parameters)
    } catch AlfaBluetoothClientError.hciCommandFailed(
      0x0406,
      0x02
    ) {
      // The remote device already closed the controller handle.
    }
  }

  static func parseConnectionComplete(
    _ event: Data
  ) -> AlfaBluetoothConnectionComplete? {
    let bytes = [UInt8](event)
    guard bytes.count >= 2, Int(bytes[1]) + 2 == bytes.count else {
      return nil
    }
    if bytes[0] == 0x03, bytes.count == 13 {
      return AlfaBluetoothConnectionComplete(
        status: bytes[2],
        handle: bytes.readBluetoothUInt16(at: 3) & 0x0fff,
        address: Self.formatAddress(bytes[5..<11]),
        addressType: UInt8.max,
        transport: .classic
      )
    }
    if bytes[0] == 0x3e,
      bytes[2] == 0x01 || bytes[2] == 0x0a,
      bytes.count >= 21
    {
      return AlfaBluetoothConnectionComplete(
        status: bytes[3],
        handle: bytes.readBluetoothUInt16(at: 4) & 0x0fff,
        address: Self.formatAddress(bytes[8..<14]),
        addressType: bytes[7],
        transport: .lowEnergy
      )
    }
    return nil
  }

  static func parseSecurityEvent(
    _ event: Data
  ) -> AlfaBluetoothSecurityEvent? {
    let bytes = [UInt8](event)
    guard bytes.count >= 2, Int(bytes[1]) + 2 == bytes.count else {
      return nil
    }
    switch bytes[0] {
    case 0x31 where bytes.count == 8:
      return .ioCapabilityRequest(address: formatAddress(bytes[2..<8]))
    case 0x33 where bytes.count == 12:
      return .userConfirmationRequest(
        address: formatAddress(bytes[2..<8]),
        numericValue: bytes.readBluetoothUInt32(at: 8)
      )
    case 0x16 where bytes.count == 8:
      return .pinCodeRequest(address: formatAddress(bytes[2..<8]))
    case 0x17 where bytes.count == 8:
      return .linkKeyRequest(address: formatAddress(bytes[2..<8]))
    case 0x18 where bytes.count == 25:
      return .linkKeyNotification(
        address: formatAddress(bytes[2..<8]),
        key: Data(bytes[8..<24]),
        keyType: bytes[24]
      )
    case 0x06 where bytes.count == 5:
      return .authenticationComplete(
        status: bytes[2],
        handle: bytes.readBluetoothUInt16(at: 3) & 0x0fff
      )
    case 0x08 where bytes.count == 6:
      return .encryptionChanged(
        status: bytes[2],
        handle: bytes.readBluetoothUInt16(at: 3) & 0x0fff,
        enabled: bytes[5] != 0
      )
    case 0x30 where bytes.count == 5:
      return .encryptionKeyRefreshed(
        status: bytes[2],
        handle: bytes.readBluetoothUInt16(at: 3) & 0x0fff
      )
    case 0x05 where bytes.count == 6:
      return .disconnectionComplete(
        status: bytes[2],
        handle: bytes.readBluetoothUInt16(at: 3) & 0x0fff,
        reason: bytes[5]
      )
    case 0x36 where bytes.count == 9:
      return .simplePairingComplete(
        status: bytes[2],
        address: formatAddress(bytes[3..<9])
      )
    default:
      return nil
    }
  }

  func pairClassic(
    connection: AlfaBluetoothConnectionComplete,
    keyStore: AlfaBluetoothLinkKeyStore
  ) throws -> AlfaBluetoothPairingResult {
    try requestAuthentication(handle: connection.handle)
    let deadline = ContinuousClock.now + .seconds(30)
    var encryptionRequested = false
    while ContinuousClock.now < deadline {
      do {
        let event = try nextEvent()
        guard let securityEvent = Self.parseSecurityEvent(event) else {
          continue
        }
        switch securityEvent {
        case .ioCapabilityRequest(let address):
          try replyIoCapability(address: address)
        case .userConfirmationRequest(let address, _):
          try confirmPairing(address: address)
        case .pinCodeRequest(let address):
          try replyPinCode(address: address)
        case .linkKeyRequest(let address):
          try replyLinkKey(
            address: address,
            key: try keyStore.load(address: address)
          )
        case .linkKeyNotification(let address, let key, _):
          try keyStore.save(key, address: address)
        case .authenticationComplete(let status, let handle):
          guard handle == connection.handle else {
            continue
          }
          guard status == 0 else {
            throw AlfaBluetoothClientError.hciCommandFailed(0x0411, status)
          }
          try enableEncryption(handle: handle)
          encryptionRequested = true
        case .encryptionChanged(let status, let handle, let enabled):
          guard handle == connection.handle else {
            continue
          }
          guard status == 0, enabled else {
            throw AlfaBluetoothClientError.hciCommandFailed(0x0413, status)
          }
          return AlfaBluetoothPairingResult(
            handle: handle,
            encrypted: true
          )
        case .encryptionKeyRefreshed(let status, let handle):
          guard handle == connection.handle else {
            continue
          }
          guard status == 0 else {
            throw AlfaBluetoothClientError.hciCommandFailed(0x0413, status)
          }
          return AlfaBluetoothPairingResult(
            handle: handle,
            encrypted: true
          )
        case .disconnectionComplete(let status, let handle, let reason):
          guard handle == connection.handle else {
            continue
          }
          throw AlfaBluetoothClientError.hciCommandFailed(
            0x0406,
            status == 0 ? reason : status
          )
        case .simplePairingComplete(let status, _):
          guard status == 0 else {
            throw AlfaBluetoothClientError.hciCommandFailed(0x042c, status)
          }
        }
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      }
    }
    if encryptionRequested {
      try? disconnect(handle: connection.handle)
    }
    throw AlfaBluetoothClientError.pairingTimedOut
  }

  func nextEvent() throws -> Data {
    try transport.call(
      selector: Selector.hciNextEvent,
      input: Data(),
      outputSize: 257
    )
  }

  func cancelPendingEventRead() throws {
    _ = try transport.call(
      selector: Selector.hciCancelEventRead,
      input: Data(),
      outputSize: 0
    )
  }

  func sendCommand(
    opcode: UInt16,
    parameters: Data = Data()
  ) throws -> AlfaBluetoothCommandResult {
    guard parameters.count <= Int(UInt8.max) else {
      throw AlfaBluetoothClientError.invalidHciParameterLength(
        parameters.count
      )
    }
    var command = Data()
    command.appendBluetoothLittleEndian(opcode)
    command.append(UInt8(parameters.count))
    command.append(parameters)
    let event = try transport.call(
      selector: Selector.hciCommand,
      input: command,
      outputSize: 257
    )
    let result = try Self.decodeCommandResult(event, expectedOpcode: opcode)
    guard result.status == 0 else {
      throw AlfaBluetoothClientError.hciCommandFailed(opcode, result.status)
    }
    return result
  }

  func readAclData() throws -> Data {
    try transport.call(
      selector: Selector.hciReadAcl,
      input: Data(),
      outputSize: 4096
    )
  }

  func writeAclPacket(_ packet: Data) throws {
    guard Self.isAclPacket(packet) else {
      throw AlfaBluetoothClientError.malformedAclPacket
    }
    _ = try transport.call(
      selector: Selector.hciWriteAcl,
      input: packet,
      outputSize: 0
    )
  }

  func cancelPendingAclRead() throws {
    _ = try transport.call(
      selector: Selector.hciCancelAclRead,
      input: Data(),
      outputSize: 0
    )
  }

  func readLowEnergyDeviceName(
    connection: AlfaBluetoothConnectionComplete
  ) throws -> String? {
    guard connection.status == 0, connection.transport == .lowEnergy else {
      return nil
    }
    try writeAclPacket(
      Self.makeGapDeviceNameRequest(handle: connection.handle)
    )

    let deadline = ContinuousClock.now + .seconds(5)
    while ContinuousClock.now < deadline {
      do {
        let packet = try readAclData()
        if let name = Self.parseGapDeviceName(
          packet,
          handle: connection.handle
        ) {
          return name
        }
        if Self.isGapDeviceNameError(
          packet,
          handle: connection.handle
        ) {
          return nil
        }
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      }
    }
    return nil
  }

  static func makeGapDeviceNameRequest(handle: UInt16) -> Data {
    var attributeRequest = Data([0x08])
    attributeRequest.appendBluetoothLittleEndian(UInt16(0x0001))
    attributeRequest.appendBluetoothLittleEndian(UInt16(0xffff))
    attributeRequest.appendBluetoothLittleEndian(UInt16(0x2a00))

    var l2capPacket = Data()
    l2capPacket.appendBluetoothLittleEndian(UInt16(attributeRequest.count))
    l2capPacket.appendBluetoothLittleEndian(UInt16(0x0004))
    l2capPacket.append(attributeRequest)

    var aclPacket = Data()
    aclPacket.appendBluetoothLittleEndian(handle & 0x0fff)
    aclPacket.appendBluetoothLittleEndian(UInt16(l2capPacket.count))
    aclPacket.append(l2capPacket)
    return aclPacket
  }

  static func parseGapDeviceName(
    _ packet: Data,
    handle: UInt16
  ) -> String? {
    guard
      let attributePacket = attributePacket(
        packet,
        handle: handle
      ),
      attributePacket.count >= 5,
      attributePacket[0] == 0x09
    else {
      return nil
    }
    let recordLength = Int(attributePacket[1])
    guard recordLength >= 3, attributePacket.count >= 2 + recordLength else {
      return nil
    }
    let nameBytes = attributePacket[4..<(2 + recordLength)].prefix {
      $0 != 0
    }
    guard let name = String(bytes: nameBytes, encoding: .utf8) else {
      return nil
    }
    let trimmed = name.trimmingCharacters(
      in: .whitespacesAndNewlines.union(.controlCharacters)
    )
    return trimmed.isEmpty ? nil : trimmed
  }

  private static func isGapDeviceNameError(
    _ packet: Data,
    handle: UInt16
  ) -> Bool {
    guard
      let attributePacket = attributePacket(
        packet,
        handle: handle
      )
    else {
      return false
    }
    return attributePacket.count == 5 && attributePacket[0] == 0x01
      && attributePacket[1] == 0x08
  }

  private static func attributePacket(
    _ packet: Data,
    handle: UInt16
  ) -> Data? {
    let bytes = [UInt8](packet)
    guard bytes.count >= 9 else {
      return nil
    }
    let handleAndFlags = bytes.readBluetoothUInt16(at: 0)
    let packetBoundaryFlag = handleAndFlags & 0x3000
    let dataLength = Int(bytes.readBluetoothUInt16(at: 2))
    let l2capLength = Int(bytes.readBluetoothUInt16(at: 4))
    guard handleAndFlags & 0x0fff == handle & 0x0fff,
      packetBoundaryFlag == 0 || packetBoundaryFlag == 0x2000,
      dataLength == bytes.count - 4,
      bytes.readBluetoothUInt16(at: 6) == 0x0004,
      l2capLength == bytes.count - 8
    else {
      return nil
    }
    return Data(bytes[8...])
  }

  private func commandComplete(selector: UInt32, opcode: UInt16) throws -> Data {
    let event = try transport.call(
      selector: selector,
      input: Data(),
      outputSize: 257
    )
    let bytes = [UInt8](event)
    guard bytes.count >= 6,
      bytes[0] == 0x0e,
      Int(bytes[1]) + 2 == bytes.count,
      bytes.readBluetoothUInt16(at: 3) == opcode
    else {
      throw AlfaBluetoothClientError.malformedHciEvent
    }
    guard bytes[5] == 0 else {
      throw AlfaBluetoothClientError.hciCommandFailed(opcode, bytes[5])
    }
    return event
  }

  private func waitForLowEnergyMetaEvent(
    subevent: UInt8,
    payloadLength: Int
  ) throws -> Data {
    let deadline = ContinuousClock.now + .seconds(20)
    while ContinuousClock.now < deadline {
      do {
        let event = try nextEvent()
        let bytes = [UInt8](event)
        guard bytes.count >= 4, bytes[0] == 0x3e,
          Int(bytes[1]) + 2 == bytes.count,
          bytes[2] == subevent
        else {
          continue
        }
        guard bytes[3] == 0 else {
          throw AlfaBluetoothClientError.hciCommandFailed(
            subevent == 0x08 ? 0x2025 : 0x2026,
            bytes[3]
          )
        }
        guard bytes.count == payloadLength + 4 else {
          throw AlfaBluetoothClientError.malformedHciEvent
        }
        return Data(bytes.dropFirst(4))
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      }
    }
    throw AlfaBluetoothClientError.pairingTimedOut
  }

  private static func decodeCommandResult(
    _ event: Data,
    expectedOpcode: UInt16
  ) throws -> AlfaBluetoothCommandResult {
    let bytes = [UInt8](event)
    guard bytes.count >= 6,
      Int(bytes[1]) + 2 == bytes.count
    else {
      throw AlfaBluetoothClientError.malformedHciEvent
    }
    if bytes[0] == 0x0e,
      bytes.readBluetoothUInt16(at: 3) == expectedOpcode
    {
      return AlfaBluetoothCommandResult(
        kind: .complete,
        opcode: expectedOpcode,
        status: bytes[5],
        parameters: Data(bytes.dropFirst(6))
      )
    }
    if bytes[0] == 0x0f,
      bytes.count == 6,
      bytes.readBluetoothUInt16(at: 4) == expectedOpcode
    {
      return AlfaBluetoothCommandResult(
        kind: .status,
        opcode: expectedOpcode,
        status: bytes[2],
        parameters: Data()
      )
    }
    throw AlfaBluetoothClientError.malformedHciEvent
  }

  private static func isUnsupportedCommandStatus(_ status: UInt8) -> Bool {
    status == 0x01 || status == 0x11 || status == 0x12
  }

  private static func isAclPacket(_ packet: Data) -> Bool {
    let bytes = [UInt8](packet)
    guard bytes.count >= 4 else {
      return false
    }
    return bytes.count == 4 + Int(bytes.readBluetoothUInt16(at: 2))
  }

  private static func addressBytes(_ address: String) -> [UInt8]? {
    let components = address.split(separator: ":")
    guard components.count == 6 else {
      return nil
    }
    let bytes = components.compactMap { UInt8($0, radix: 16) }
    return bytes.count == 6 ? bytes : nil
  }

  private func addressParameters(_ address: String) throws -> Data {
    guard let addressBytes = Self.addressBytes(address) else {
      throw AlfaBluetoothClientError.malformedHciEvent
    }
    return Data(addressBytes.reversed())
  }

  private static func formatAddress(
    _ littleEndianBytes: ArraySlice<UInt8>
  ) -> String {
    littleEndianBytes.reversed().map { String(format: "%02X", $0) }
      .joined(separator: ":")
  }

  private static func beginRequest(size: Int) -> Data {
    var data = Data()
    data.appendBluetoothLittleEndian(UInt32(1))
    data.appendBluetoothLittleEndian(UInt32(0))
    data.appendBluetoothLittleEndian(UInt64(size))
    return data
  }

  private static func appendRequest(offset: Int, bytes: Data) -> Data {
    var data = Data()
    data.appendBluetoothLittleEndian(UInt32(1))
    data.appendBluetoothLittleEndian(UInt32(0))
    data.appendBluetoothLittleEndian(UInt64(offset))
    data.append(bytes)
    return data
  }

  private static func decodeStatus(
    _ data: Data
  ) throws -> AlfaBluetoothFirmwareStatus {
    guard data.count == 40 else {
      throw AlfaBluetoothClientError.invalidStatusLength(data.count)
    }
    let bytes = [UInt8](data)
    let version = bytes.readBluetoothUInt32(at: 0)
    guard version == 1 else {
      throw AlfaBluetoothClientError.unsupportedStatusVersion(version)
    }
    let rawState = bytes.readBluetoothUInt32(at: 4)
    guard let state = AlfaBluetoothFirmwareState(rawValue: rawState) else {
      throw AlfaBluetoothClientError.invalidFirmwareState(rawState)
    }
    return AlfaBluetoothFirmwareStatus(
      state: state,
      expectedBytes: bytes.readBluetoothUInt64(at: 8),
      receivedBytes: bytes.readBluetoothUInt64(at: 16),
      deviceIdentifier: bytes.readBluetoothUInt32(at: 24),
      firmwareVersion: bytes.readBluetoothUInt32(at: 28),
      firmwareFlavor: bytes.readBluetoothUInt32(at: 32),
      initializationError: bytes.readBluetoothUInt32(at: 36)
    )
  }
}

struct AlfaBluetoothLinkKeyStore: Sendable {
  private static let service =
    "com.MohallabKanan.AlfaMacDriver.BluetoothLinkKey"

  func save(_ key: Data, address: String) throws {
    guard key.count == 16, !address.isEmpty else {
      throw AlfaBluetoothClientError.invalidLinkKey
    }
    let query = baseQuery(address: address)
    let attributes = [kSecValueData as String: key]
    let updateStatus = SecItemUpdate(
      query as CFDictionary,
      attributes as CFDictionary
    )
    if updateStatus == errSecItemNotFound {
      var insertion = query
      insertion[kSecValueData as String] = key
      insertion[kSecAttrAccessible as String] =
        kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly
      let status = SecItemAdd(insertion as CFDictionary, nil)
      guard status == errSecSuccess else {
        throw IOKitBluetoothControlTransportError.requestFailed(
          selector: 0,
          result: status
        )
      }
    } else if updateStatus != errSecSuccess {
      throw IOKitBluetoothControlTransportError.requestFailed(
        selector: 0,
        result: updateStatus
      )
    }
  }

  func load(address: String) throws -> Data? {
    guard !address.isEmpty else {
      throw AlfaBluetoothClientError.invalidLinkKey
    }
    var query = baseQuery(address: address)
    query[kSecReturnData as String] = true
    query[kSecMatchLimit as String] = kSecMatchLimitOne
    var result: CFTypeRef?
    let status = SecItemCopyMatching(query as CFDictionary, &result)
    if status == errSecItemNotFound {
      return nil
    }
    guard status == errSecSuccess, let key = result as? Data,
      key.count == 16
    else {
      throw AlfaBluetoothClientError.invalidLinkKey
    }
    return key
  }

  private func baseQuery(address: String) -> [String: Any] {
    [
      kSecClass as String: kSecClassGenericPassword,
      kSecAttrService as String: Self.service,
      kSecAttrAccount as String: address.uppercased(),
    ]
  }
}

enum IOKitBluetoothControlTransportError: Error, Equatable {
  case serviceNotFound
  case openFailed(kern_return_t)
  case requestFailed(selector: UInt32, result: kern_return_t)
  case invalidOutputSize(Int)
}

final class IOKitBluetoothControlTransport: AlfaBluetoothControlTransport,
  @unchecked Sendable
{
  private static let serviceName =
    "com.MohallabKanan.AlfaMacDriver.AlfaBluetoothDriver"
  private static let hciEventOperationLock = NSLock()
  private let lock = NSLock()
  private var connection: io_connect_t = IO_OBJECT_NULL

  deinit {
    if connection != IO_OBJECT_NULL {
      IOServiceClose(connection)
    }
  }

  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    guard outputSize >= 0 else {
      throw IOKitBluetoothControlTransportError.invalidOutputSize(outputSize)
    }
    let serializesHCIEventOperation =
      (5...11).contains(selector) || (13...15).contains(selector)
    if serializesHCIEventOperation {
      Self.hciEventOperationLock.lock()
    }
    defer {
      if serializesHCIEventOperation {
        Self.hciEventOperationLock.unlock()
      }
    }
    lock.lock()
    defer { lock.unlock() }
    let activeConnection = try openConnectionIfNeeded()

    var output = [UInt8](repeating: 0, count: outputSize)
    var actualOutputSize = outputSize
    let result = input.withUnsafeBytes { inputBuffer in
      output.withUnsafeMutableBytes { outputBuffer in
        IOConnectCallStructMethod(
          activeConnection,
          selector,
          inputBuffer.baseAddress,
          input.count,
          outputBuffer.baseAddress,
          &actualOutputSize
        )
      }
    }
    guard result == kIOReturnSuccess else {
      if result == kIOReturnNoDevice || result == kIOReturnNotOpen {
        IOServiceClose(activeConnection)
        connection = IO_OBJECT_NULL
      }
      throw IOKitBluetoothControlTransportError.requestFailed(
        selector: selector,
        result: result
      )
    }
    guard actualOutputSize <= outputSize else {
      throw IOKitBluetoothControlTransportError.invalidOutputSize(
        actualOutputSize
      )
    }
    return Data(output.prefix(actualOutputSize))
  }

  private func openConnectionIfNeeded() throws -> io_connect_t {
    if connection != IO_OBJECT_NULL {
      return connection
    }
    guard let matching = IOServiceNameMatching(Self.serviceName) else {
      throw IOKitBluetoothControlTransportError.serviceNotFound
    }
    let service = IOServiceGetMatchingService(kIOMainPortDefault, matching)
    guard service != IO_OBJECT_NULL else {
      throw IOKitBluetoothControlTransportError.serviceNotFound
    }
    defer { IOObjectRelease(service) }

    var openedConnection = io_connect_t()
    let result = IOServiceOpen(
      service,
      mach_task_self_,
      0,
      &openedConnection
    )
    guard result == kIOReturnSuccess else {
      throw IOKitBluetoothControlTransportError.openFailed(result)
    }
    connection = openedConnection
    return openedConnection
  }
}

extension Data {
  fileprivate mutating func appendBluetoothLittleEndian<
    T: FixedWidthInteger
  >(_ value: T) {
    var littleEndian = value.littleEndian
    Swift.withUnsafeBytes(of: &littleEndian) { append(contentsOf: $0) }
  }
}

extension [UInt8] {
  fileprivate func readBluetoothUInt16(at offset: Int) -> UInt16 {
    UInt16(self[offset]) | (UInt16(self[offset + 1]) << 8)
  }

  fileprivate func readBluetoothUInt32(at offset: Int) -> UInt32 {
    UInt32(self[offset])
      | (UInt32(self[offset + 1]) << 8)
      | (UInt32(self[offset + 2]) << 16)
      | (UInt32(self[offset + 3]) << 24)
  }

  fileprivate func readBluetoothUInt64(at offset: Int) -> UInt64 {
    var value: UInt64 = 0
    for index in 0..<8 {
      value |= UInt64(self[offset + index]) << UInt64(index * 8)
    }
    return value
  }
}
