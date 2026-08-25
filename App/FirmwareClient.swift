import Foundation
import IOKit

enum AlfaFirmwareKind: UInt32 {
  case romPatch = 0
  case wmRam = 1
}

enum AlfaFirmwareStagingState: UInt32 {
  case empty = 0
  case receivingPatch = 1
  case patchReady = 2
  case receivingRam = 3
  case readyToInitialize = 4
  case initializing = 5
  case initialized = 6
  case failed = 7
  case canceled = 8
}

enum AlfaFirmwareInitializationPhase: UInt32 {
  case idle = 0
  case firmwareValidation = 1
  case chipProbe = 2
  case firmwareStateProbe = 3
  case wfsysReset = 4
  case safetyAssessment = 5
  case mcuPowerOn = 6
  case dmaConfiguration = 7
  case softwareDefinition = 8
  case firmwareDownloadEnable = 9
  case nicRestartCommand = 10
  case firmwarePowerOnWait = 11
  case romPatchLoad = 12
  case wmRamLoad = 13
  case firmwareDownloadDisable = 14
  case firmwareReadyWait = 15
  case complete = 16
}

struct AlfaFirmwareStatus: Equatable {
  let state: AlfaFirmwareStagingState
  let expectedPatchBytes: UInt64
  let receivedPatchBytes: UInt64
  let expectedRamBytes: UInt64
  let receivedRamBytes: UInt64
  let initializationPhase: AlfaFirmwareInitializationPhase
  let initializationError: Int32
}

protocol AlfaFirmwareControlTransport {
  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data
}

enum AlfaFirmwareClientError: Error, Equatable {
  case invalidFirmwareSize(Int)
  case invalidStatusLength(Int)
  case unsupportedStatusVersion(UInt32)
  case invalidStagingState(UInt32)
  case invalidInitializationPhase(UInt32)
  case initializationDidNotComplete(AlfaFirmwareStagingState)
}

struct AlfaFirmwareClient {
  static let maximumFirmwareSize = 16 * 1024 * 1024
  static let maximumInBandInputSize = 4096
  static let appendHeaderSize = 16
  static let chunkSize = maximumInBandInputSize - appendHeaderSize

  private enum Selector {
    static let begin: UInt32 = 1
    static let append: UInt32 = 2
    static let commit: UInt32 = 3
    static let status: UInt32 = 4
    static let adopt: UInt32 = 5
  }

  private let transport: any AlfaFirmwareControlTransport

  init(transport: any AlfaFirmwareControlTransport) {
    self.transport = transport
  }

  func load(romPatch: Data, wmRam: Data) throws {
    try stage(kind: .romPatch, data: romPatch)
    try stage(kind: .wmRam, data: wmRam)
    _ = try transport.call(selector: Selector.commit, input: Data(), outputSize: 0)
    let currentStatus = try status()
    guard currentStatus.state == .initialized else {
      throw AlfaFirmwareClientError.initializationDidNotComplete(currentStatus.state)
    }
  }

  func adoptRunningFirmware() throws {
    _ = try transport.call(selector: Selector.adopt, input: Data(), outputSize: 0)
    let currentStatus = try status()
    guard currentStatus.state == .initialized else {
      throw AlfaFirmwareClientError.initializationDidNotComplete(currentStatus.state)
    }
  }

  func status() throws -> AlfaFirmwareStatus {
    let data = try transport.call(selector: Selector.status, input: Data(), outputSize: 48)
    return try Self.decodeStatus(data)
  }

  private func stage(kind: AlfaFirmwareKind, data: Data) throws {
    guard !data.isEmpty, data.count <= Self.maximumFirmwareSize else {
      throw AlfaFirmwareClientError.invalidFirmwareSize(data.count)
    }
    _ = try transport.call(
      selector: Selector.begin,
      input: Self.beginRequest(kind: kind, size: data.count),
      outputSize: 0
    )

    var offset = 0
    while offset < data.count {
      let end = min(offset + Self.chunkSize, data.count)
      let chunk = data.subdata(in: offset..<end)
      _ = try transport.call(
        selector: Selector.append,
        input: Self.appendRequest(kind: kind, offset: offset, bytes: chunk),
        outputSize: 0
      )
      offset = end
    }
  }

  private static func beginRequest(kind: AlfaFirmwareKind, size: Int) -> Data {
    var data = Data()
    data.appendLittleEndian(UInt32(1))
    data.appendLittleEndian(kind.rawValue)
    data.appendLittleEndian(UInt64(size))
    return data
  }

  private static func appendRequest(
    kind: AlfaFirmwareKind,
    offset: Int,
    bytes: Data
  ) -> Data {
    var data = Data()
    data.appendLittleEndian(UInt32(1))
    data.appendLittleEndian(kind.rawValue)
    data.appendLittleEndian(UInt64(offset))
    data.append(bytes)
    return data
  }

  private static func decodeStatus(_ data: Data) throws -> AlfaFirmwareStatus {
    guard data.count == 48 else {
      throw AlfaFirmwareClientError.invalidStatusLength(data.count)
    }
    let bytes = [UInt8](data)
    let version = bytes.readUInt32(at: 0)
    guard version == 1 else {
      throw AlfaFirmwareClientError.unsupportedStatusVersion(version)
    }
    let rawState = bytes.readUInt32(at: 4)
    guard let state = AlfaFirmwareStagingState(rawValue: rawState) else {
      throw AlfaFirmwareClientError.invalidStagingState(rawState)
    }
    let rawPhase = bytes.readUInt32(at: 40)
    guard let phase = AlfaFirmwareInitializationPhase(rawValue: rawPhase) else {
      throw AlfaFirmwareClientError.invalidInitializationPhase(rawPhase)
    }
    return AlfaFirmwareStatus(
      state: state,
      expectedPatchBytes: bytes.readUInt64(at: 8),
      receivedPatchBytes: bytes.readUInt64(at: 16),
      expectedRamBytes: bytes.readUInt64(at: 24),
      receivedRamBytes: bytes.readUInt64(at: 32),
      initializationPhase: phase,
      initializationError: Int32(bitPattern: bytes.readUInt32(at: 44))
    )
  }
}

enum IOKitFirmwareControlTransportError: Error, Equatable {
  case serviceNotFound
  case openFailed(kern_return_t)
  case requestFailed(kern_return_t)
  case invalidOutputSize(Int)
}

final class IOKitFirmwareControlTransport: AlfaFirmwareControlTransport {
  private static let serviceName =
    "com.MohallabKanan.AlfaMacDriver.AlfaUsbDriver"
  private static let connectionType: UInt32 = 0
  private let lock = NSLock()
  private var connection: io_connect_t = IO_OBJECT_NULL

  deinit {
    if connection != IO_OBJECT_NULL {
      IOServiceClose(connection)
    }
  }

  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    guard outputSize >= 0 else {
      throw IOKitFirmwareControlTransportError.invalidOutputSize(outputSize)
    }
    lock.lock()
    defer { lock.unlock() }
    var activeConnection = try openConnectionIfNeeded()

    var output = [UInt8](repeating: 0, count: outputSize)
    var actualOutputSize = outputSize
    func performCall() -> kern_return_t {
      actualOutputSize = outputSize
      return input.withUnsafeBytes { inputBuffer in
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
    }

    var result = performCall()
    if result == MACH_SEND_INVALID_DEST {
      discardConnection(activeConnection)
      activeConnection = try openConnectionIfNeeded()
      output = [UInt8](repeating: 0, count: outputSize)
      result = performCall()
    }
    guard result == kIOReturnSuccess else {
      if Self.invalidatesConnection(result) {
        discardConnection(activeConnection)
      }
      throw IOKitFirmwareControlTransportError.requestFailed(result)
    }
    guard actualOutputSize <= outputSize else {
      throw IOKitFirmwareControlTransportError.invalidOutputSize(actualOutputSize)
    }
    return Data(output.prefix(actualOutputSize))
  }

  static func invalidatesConnection(_ result: kern_return_t) -> Bool {
    result == MACH_SEND_INVALID_DEST
      || result == kIOReturnNoDevice
      || result == kIOReturnNotOpen
  }

  private func discardConnection(_ activeConnection: io_connect_t) {
    IOServiceClose(activeConnection)
    connection = IO_OBJECT_NULL
  }

  private func openConnectionIfNeeded() throws -> io_connect_t {
    if connection != IO_OBJECT_NULL {
      return connection
    }
    guard let matching = IOServiceNameMatching(Self.serviceName) else {
      throw IOKitFirmwareControlTransportError.serviceNotFound
    }
    let service = IOServiceGetMatchingService(kIOMainPortDefault, matching)
    guard service != IO_OBJECT_NULL else {
      throw IOKitFirmwareControlTransportError.serviceNotFound
    }
    defer { IOObjectRelease(service) }

    var openedConnection = io_connect_t()
    let openResult = IOServiceOpen(
      service,
      mach_task_self_,
      Self.connectionType,
      &openedConnection
    )
    guard openResult == kIOReturnSuccess else {
      throw IOKitFirmwareControlTransportError.openFailed(openResult)
    }
    connection = openedConnection
    return openedConnection
  }
}

extension Data {
  fileprivate mutating func appendLittleEndian<T: FixedWidthInteger>(_ value: T) {
    var littleEndian = value.littleEndian
    Swift.withUnsafeBytes(of: &littleEndian) { append(contentsOf: $0) }
  }
}

extension [UInt8] {
  fileprivate func readUInt32(at offset: Int) -> UInt32 {
    UInt32(self[offset])
      | (UInt32(self[offset + 1]) << 8)
      | (UInt32(self[offset + 2]) << 16)
      | (UInt32(self[offset + 3]) << 24)
  }

  fileprivate func readUInt64(at offset: Int) -> UInt64 {
    var value: UInt64 = 0
    for index in 0..<8 {
      value |= UInt64(self[offset + index]) << UInt64(index * 8)
    }
    return value
  }
}
