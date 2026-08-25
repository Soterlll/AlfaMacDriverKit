import Foundation

enum AlfaConnectionState: UInt32, CaseIterable, Sendable {
  case idle = 0
  case scanning = 1
  case selectingNetwork = 2
  case authenticating = 3
  case associating = 4
  case performingWPA2Handshake = 5
  case connected = 6
  case disconnecting = 7
  case failed = 8
  case recoveryRequired = 9
}

struct AlfaStationCapabilities: OptionSet, Equatable, Sendable {
  let rawValue: UInt64

  static let passiveScan = Self(rawValue: 1 << 0)
  static let activeScan = Self(rawValue: 1 << 1)
  static let monitorMode = Self(rawValue: 1 << 2)
  static let rawInjection = Self(rawValue: 1 << 3)
  static let stationManagement = Self(rawValue: 1 << 8)
  static let wpa2Personal = Self(rawValue: 1 << 9)
  static let ccmp = Self(rawValue: 1 << 10)
  static let ethernetDataPlane = Self(rawValue: 1 << 11)
  static let nativeNetworkInterface = Self(rawValue: 1 << 12)
}

struct AlfaStationCapabilitySnapshot: Equatable, Sendable {
  let implemented: AlfaStationCapabilities
  let planned: AlfaStationCapabilities
  let connectionState: AlfaConnectionState
  let minimumStationProtocolVersion: UInt16
  let maximumStationProtocolVersion: UInt16

  var supportsManagedConnection: Bool {
    minimumStationProtocolVersion <= 1
      && maximumStationProtocolVersion >= 1
      && implemented.contains([
        .stationManagement,
        .wpa2Personal,
        .ccmp,
        .ethernetDataPlane,
        .nativeNetworkInterface,
      ])
  }
}

enum AlfaStationManagementPhase: UInt8, Equatable, Sendable {
  case idle = 0
  case probing = 1
  case authenticating = 2
  case associating = 3
  case associated = 4
  case disconnecting = 5
  case failed = 6
  case recoveryRequired = 7
}

enum AlfaStationManagementOutcome: UInt8, Equatable, Sendable {
  case noAction = 0
  case transmitFrame = 1
  case associationSucceeded = 2
  case disconnected = 3
  case canceled = 4
  case ignoredFrame = 5
  case rejectedFrame = 6
  case failed = 7
  case invalidTransition = 8
}

enum AlfaStationManagementFailure: UInt8, Equatable, Sendable {
  case none = 0
  case invalidConfiguration = 1
  case frameConstructionFailed = 2
  case authenticationRejected = 3
  case associationRejected = 4
  case responseMalformed = 5
  case attemptLimitReached = 6
  case remoteDisconnect = 7
  case beaconLost = 8
  case transportFailure = 9
}

enum AlfaStationManagementFrameKind: UInt8, Equatable, Sendable {
  case none = 0
  case probeRequest = 1
  case authenticationRequest = 2
  case associationRequest = 3
  case disassociation = 4
  case blockAckAction = 5
}

struct AlfaStationConnectionStatus: Equatable, Sendable {
  let connectionState: AlfaConnectionState
  let phase: AlfaStationManagementPhase
  let lastOutcome: AlfaStationManagementOutcome
  let lastFailure: AlfaStationManagementFailure
  let lastFrameKind: AlfaStationManagementFrameKind
  let currentAttempt: UInt8
  let isActive: Bool
  let isShuttingDown: Bool
  let statusCode: UInt16
  let associationIdentifier: UInt16
  let reasonCode: UInt16
  let channel: UInt16
  let band: UInt8
  let bssid: Data
  let stationAddress: Data
  let operationSequence: UInt64
  let transmittedFrames: UInt32
  let timeoutEvents: UInt32
}

struct AlfaStationEAPOLFrame: Equatable, Sendable {
  let sequence: UInt64
  let ethernetFrame: Data
}

struct AlfaStationSecurityProfile: Equatable, Sendable {
  let authenticationSuiteType: UInt8
  let pairwiseCipherSuiteType: UInt8
  let groupCipherSuiteType: UInt8
  let rsnInformationElement: Data
  let authenticatorRsnInformationElement: Data
}

struct AlfaDataPathDiagnostics: Equatable, Sendable {
  let submittedTransfers: UInt64
  let completedTransfers: UInt64
  let failedTransfers: UInt64
  let lastCompletionError: UInt32
  let lastExpectedBytes: UInt32
  let lastActualBytes: UInt32
  let lastFailedSlot: UInt32
  let activeSlot: UInt32
  let pendingCount: UInt32
  let flags: UInt32
  let activeTransferCount: UInt32
  let peakActiveTransferCount: UInt32
  let peakPendingCount: UInt32
  let noBufferRejections: UInt32
  let maximumConcurrentTransfers: UInt32
}

struct AlfaStationNetworkSelection: Equatable, Sendable {
  let ssid: Data
  let bssid: Data
  let channel: UInt16
  let band: UInt8
  let activeProbeRequired: Bool
}

enum AlfaStationClientError: Error, Equatable {
  case invalidCapabilitiesLength(Int)
  case unsupportedCapabilitiesVersion(UInt32)
  case invalidDeclaredSize(UInt32)
  case invalidConnectionState(UInt32)
  case invalidProtocolRange(minimum: UInt16, maximum: UInt16)
  case overlappingCapabilities(UInt64)
  case unknownCapabilities(UInt64)
  case malformedReservedBytes
  case invalidSelection
  case invalidStatusLength(Int)
  case invalidEAPOLLength(Int)
  case invalidSecurityProfileLength(Int)
  case invalidStatusVersion(UInt32)
  case invalidManagementPhase(UInt8)
  case invalidManagementOutcome(UInt8)
  case invalidManagementFailure(UInt8)
  case invalidManagementFrameKind(UInt8)
  case invalidManagementFlags(active: UInt8, shuttingDown: UInt8)
  case invalidEAPOLFrame
  case invalidKeyMaterial
  case invalidSecurityProfile
  case invalidDataPathDiagnosticsLength(Int)
  case invalidDataPathDiagnosticsFlags(UInt32)
}

struct AlfaStationClient {
  static let capabilitiesWireSize = 40
  static let connectionStatusWireSize = 64
  static let maximumEAPOLWireSize = 1_534
  static let legacySecurityProfileWireSize = 80
  static let securityProfileWireSize = 144
  static let dataPathDiagnosticsWireSize = 80

  private enum Selector {
    static let capabilities: UInt32 = 28
    static let connect: UInt32 = 29
    static let status: UInt32 = 30
    static let disconnect: UInt32 = 31
    static let nextEAPOL: UInt32 = 32
    static let transmitEAPOL: UInt32 = 33
    static let installKeys: UInt32 = 34
    static let securePort: UInt32 = 35
    static let securityProfile: UInt32 = 36
    static let replaceGroupKey: UInt32 = 37
    static let dataPathDiagnostics: UInt32 = 38
  }

  private static let knownCapabilities: UInt64 =
    AlfaStationCapabilities.passiveScan.rawValue
    | AlfaStationCapabilities.activeScan.rawValue
    | AlfaStationCapabilities.monitorMode.rawValue
    | AlfaStationCapabilities.rawInjection.rawValue
    | AlfaStationCapabilities.stationManagement.rawValue
    | AlfaStationCapabilities.wpa2Personal.rawValue
    | AlfaStationCapabilities.ccmp.rawValue
    | AlfaStationCapabilities.ethernetDataPlane.rawValue
    | AlfaStationCapabilities.nativeNetworkInterface.rawValue

  private let transport: any AlfaFirmwareControlTransport

  init(transport: any AlfaFirmwareControlTransport) {
    self.transport = transport
  }

  func capabilities() throws -> AlfaStationCapabilitySnapshot {
    let data = try transport.call(
      selector: Selector.capabilities,
      input: Data(),
      outputSize: Self.capabilitiesWireSize
    )
    guard data.count == Self.capabilitiesWireSize else {
      throw AlfaStationClientError.invalidCapabilitiesLength(data.count)
    }

    let bytes = [UInt8](data)
    let version = bytes.readUInt32Station(at: 0)
    guard version == 1 else {
      throw AlfaStationClientError.unsupportedCapabilitiesVersion(version)
    }
    let declaredSize = bytes.readUInt32Station(at: 4)
    guard declaredSize == UInt32(Self.capabilitiesWireSize) else {
      throw AlfaStationClientError.invalidDeclaredSize(declaredSize)
    }

    let implementedRaw = bytes.readUInt64Station(at: 8)
    let plannedRaw = bytes.readUInt64Station(at: 16)
    guard implementedRaw & plannedRaw == 0 else {
      throw AlfaStationClientError.overlappingCapabilities(
        implementedRaw & plannedRaw
      )
    }
    let unknown = (implementedRaw | plannedRaw) & ~Self.knownCapabilities
    guard unknown == 0 else {
      throw AlfaStationClientError.unknownCapabilities(unknown)
    }

    let rawState = bytes.readUInt32Station(at: 24)
    guard let state = AlfaConnectionState(rawValue: rawState) else {
      throw AlfaStationClientError.invalidConnectionState(rawState)
    }
    let minimumVersion = bytes.readUInt16Station(at: 28)
    let maximumVersion = bytes.readUInt16Station(at: 30)
    guard minimumVersion <= maximumVersion else {
      throw AlfaStationClientError.invalidProtocolRange(
        minimum: minimumVersion,
        maximum: maximumVersion
      )
    }
    guard bytes[32...39].allSatisfy({ $0 == 0 }) else {
      throw AlfaStationClientError.malformedReservedBytes
    }

    return AlfaStationCapabilitySnapshot(
      implemented: AlfaStationCapabilities(rawValue: implementedRaw),
      planned: AlfaStationCapabilities(rawValue: plannedRaw),
      connectionState: state,
      minimumStationProtocolVersion: minimumVersion,
      maximumStationProtocolVersion: maximumVersion
    )
  }

  func connect(to selection: AlfaStationNetworkSelection) throws {
    _ = try transport.call(
      selector: Selector.connect,
      input: try Self.connectRequest(selection),
      outputSize: 0
    )
  }

  func connectionStatus() throws -> AlfaStationConnectionStatus {
    let data = try transport.call(
      selector: Selector.status,
      input: Data(),
      outputSize: Self.connectionStatusWireSize
    )
    return try Self.decodeConnectionStatus(data)
  }

  func disconnect() throws {
    _ = try transport.call(
      selector: Selector.disconnect,
      input: Data(),
      outputSize: 0
    )
  }

  func nextEAPOLFrame() throws -> AlfaStationEAPOLFrame {
    let data = try transport.call(
      selector: Selector.nextEAPOL,
      input: Data(),
      outputSize: Self.maximumEAPOLWireSize
    )
    guard data.count >= 30, data.count <= Self.maximumEAPOLWireSize else {
      throw AlfaStationClientError.invalidEAPOLLength(data.count)
    }
    let bytes = [UInt8](data)
    guard bytes.readUInt32Station(at: 0) == 1 else {
      throw AlfaStationClientError.invalidStatusVersion(
        bytes.readUInt32Station(at: 0)
      )
    }
    let frameLength = Int(bytes.readUInt32Station(at: 4))
    guard frameLength == data.count - 16 else {
      throw AlfaStationClientError.invalidEAPOLLength(data.count)
    }
    let ethernetFrame = data.subdata(in: 16..<data.count)
    guard ethernetFrame.count >= 14,
      ethernetFrame[12] == 0x88,
      ethernetFrame[13] == 0x8e
    else {
      throw AlfaStationClientError.invalidEAPOLFrame
    }
    return AlfaStationEAPOLFrame(
      sequence: bytes.readUInt64Station(at: 8),
      ethernetFrame: ethernetFrame
    )
  }

  func transmitEAPOLFrame(_ ethernetFrame: Data) throws {
    guard ethernetFrame.count >= 14, ethernetFrame.count <= 1_518,
      ethernetFrame[12] == 0x88,
      ethernetFrame[13] == 0x8e
    else {
      throw AlfaStationClientError.invalidEAPOLFrame
    }
    var request = Data()
    request.appendLittleEndianStation(UInt32(1))
    request.appendLittleEndianStation(UInt32(ethernetFrame.count))
    request.append(ethernetFrame)
    _ = try transport.call(
      selector: Selector.transmitEAPOL,
      input: request,
      outputSize: 0
    )
  }

  func installKeys(
    pairwiseTemporalKey: Data,
    groupTemporalKey: Data,
    groupKeyIndex: UInt8,
    groupReceiveSequenceCounter: Data
  ) throws {
    guard pairwiseTemporalKey.count == 16,
      groupTemporalKey.count == 16,
      groupKeyIndex <= 3,
      groupReceiveSequenceCounter.count == 8,
      groupReceiveSequenceCounter.suffix(2).allSatisfy({ $0 == 0 })
    else {
      throw AlfaStationClientError.invalidKeyMaterial
    }
    var request = Data()
    request.appendLittleEndianStation(UInt32(1))
    request.appendLittleEndianStation(UInt32(56))
    request.append(groupKeyIndex)
    request.append(Data(repeating: 0, count: 7))
    request.append(pairwiseTemporalKey)
    request.append(groupTemporalKey)
    request.append(groupReceiveSequenceCounter)
    defer {
      request.resetBytes(in: request.startIndex..<request.endIndex)
    }
    _ = try transport.call(
      selector: Selector.installKeys,
      input: request,
      outputSize: 0
    )
  }

  func securePort() throws {
    _ = try transport.call(
      selector: Selector.securePort,
      input: Data(),
      outputSize: 0
    )
  }

  func replaceGroupKey(
    temporalKey: Data,
    keyIndex: UInt8,
    receiveSequenceCounter: Data
  ) throws {
    guard temporalKey.count == 16, keyIndex <= 3,
      receiveSequenceCounter.count == 8,
      receiveSequenceCounter.suffix(2).allSatisfy({ $0 == 0 })
    else {
      throw AlfaStationClientError.invalidKeyMaterial
    }
    var request = Data()
    request.appendLittleEndianStation(UInt32(1))
    request.appendLittleEndianStation(UInt32(40))
    request.append(keyIndex)
    request.append(Data(repeating: 0, count: 7))
    request.append(temporalKey)
    request.append(receiveSequenceCounter)
    defer {
      request.resetBytes(in: request.startIndex..<request.endIndex)
    }
    _ = try transport.call(
      selector: Selector.replaceGroupKey,
      input: request,
      outputSize: 0
    )
  }

  func securityProfile() throws -> AlfaStationSecurityProfile {
    let data = try transport.call(
      selector: Selector.securityProfile,
      input: Data(),
      outputSize: Self.securityProfileWireSize
    )
    return try Self.decodeSecurityProfile(data)
  }

  func dataPathDiagnostics() throws -> AlfaDataPathDiagnostics {
    let data = try transport.call(
      selector: Selector.dataPathDiagnostics,
      input: Data(),
      outputSize: Self.dataPathDiagnosticsWireSize
    )
    guard data.count == Self.dataPathDiagnosticsWireSize else {
      throw AlfaStationClientError.invalidDataPathDiagnosticsLength(data.count)
    }
    let bytes = [UInt8](data)
    guard bytes.readUInt32Station(at: 0) == 2 else {
      throw AlfaStationClientError.invalidStatusVersion(
        bytes.readUInt32Station(at: 0)
      )
    }
    guard bytes.readUInt32Station(at: 4) == UInt32(Self.dataPathDiagnosticsWireSize)
    else {
      throw AlfaStationClientError.invalidDeclaredSize(
        bytes.readUInt32Station(at: 4)
      )
    }
    let flags = bytes.readUInt32Station(at: 56)
    guard flags & ~UInt32(0x7) == 0 else {
      throw AlfaStationClientError.invalidDataPathDiagnosticsFlags(flags)
    }
    return AlfaDataPathDiagnostics(
      submittedTransfers: bytes.readUInt64Station(at: 8),
      completedTransfers: bytes.readUInt64Station(at: 16),
      failedTransfers: bytes.readUInt64Station(at: 24),
      lastCompletionError: bytes.readUInt32Station(at: 32),
      lastExpectedBytes: bytes.readUInt32Station(at: 36),
      lastActualBytes: bytes.readUInt32Station(at: 40),
      lastFailedSlot: bytes.readUInt32Station(at: 44),
      activeSlot: bytes.readUInt32Station(at: 48),
      pendingCount: bytes.readUInt32Station(at: 52),
      flags: flags,
      activeTransferCount: bytes.readUInt32Station(at: 60),
      peakActiveTransferCount: bytes.readUInt32Station(at: 64),
      peakPendingCount: bytes.readUInt32Station(at: 68),
      noBufferRejections: bytes.readUInt32Station(at: 72),
      maximumConcurrentTransfers: bytes.readUInt32Station(at: 76)
    )
  }

  static func connectRequest(
    _ selection: AlfaStationNetworkSelection
  ) throws -> Data {
    let supportedChannel =
      (selection.band == 0 && (1...14).contains(selection.channel))
      || (selection.band == 1
        && [
          36, 40, 44, 48,
          52, 56, 60, 64,
          100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140,
          144, 149, 153, 157, 161, 165, 169, 173, 177,
        ].contains(selection.channel))
    guard (1...32).contains(selection.ssid.count),
      selection.bssid.count == 6,
      supportedChannel,
      selection.bssid.first.map({ $0 & 1 == 0 }) == true,
      selection.bssid.contains(where: { $0 != 0 })
    else {
      throw AlfaStationClientError.invalidSelection
    }

    var request = Data()
    request.appendLittleEndianStation(UInt32(1))
    request.appendLittleEndianStation(UInt32(24 + selection.ssid.count))
    request.appendLittleEndianStation(selection.channel)
    request.append(selection.band)
    request.append(selection.activeProbeRequired ? 1 : 0)
    request.append(selection.bssid)
    request.append(UInt8(selection.ssid.count))
    request.append(Data(repeating: 0, count: 5))
    request.append(selection.ssid)
    return request
  }

  static func decodeConnectionStatus(
    _ data: Data
  ) throws -> AlfaStationConnectionStatus {
    guard data.count == Self.connectionStatusWireSize else {
      throw AlfaStationClientError.invalidStatusLength(data.count)
    }
    let bytes = [UInt8](data)
    let version = bytes.readUInt32Station(at: 0)
    guard version == 1 else {
      throw AlfaStationClientError.invalidStatusVersion(version)
    }
    let declaredSize = bytes.readUInt32Station(at: 4)
    guard declaredSize == UInt32(Self.connectionStatusWireSize) else {
      throw AlfaStationClientError.invalidDeclaredSize(declaredSize)
    }
    let rawState = bytes.readUInt32Station(at: 8)
    guard let state = AlfaConnectionState(rawValue: rawState) else {
      throw AlfaStationClientError.invalidConnectionState(rawState)
    }
    guard let phase = AlfaStationManagementPhase(rawValue: bytes[12]) else {
      throw AlfaStationClientError.invalidManagementPhase(bytes[12])
    }
    guard let lastOutcome = AlfaStationManagementOutcome(rawValue: bytes[13])
    else {
      throw AlfaStationClientError.invalidManagementOutcome(bytes[13])
    }
    guard let lastFailure = AlfaStationManagementFailure(rawValue: bytes[14])
    else {
      throw AlfaStationClientError.invalidManagementFailure(bytes[14])
    }
    guard let lastFrameKind = AlfaStationManagementFrameKind(rawValue: bytes[15])
    else {
      throw AlfaStationClientError.invalidManagementFrameKind(bytes[15])
    }
    guard bytes[17] <= 1, bytes[18] <= 1 else {
      throw AlfaStationClientError.invalidManagementFlags(
        active: bytes[17],
        shuttingDown: bytes[18]
      )
    }
    guard bytes[19] == 0,
      bytes[29...31].allSatisfy({ $0 == 0 }),
      bytes[60...63].allSatisfy({ $0 == 0 })
    else {
      throw AlfaStationClientError.malformedReservedBytes
    }
    return AlfaStationConnectionStatus(
      connectionState: state,
      phase: phase,
      lastOutcome: lastOutcome,
      lastFailure: lastFailure,
      lastFrameKind: lastFrameKind,
      currentAttempt: bytes[16],
      isActive: bytes[17] == 1,
      isShuttingDown: bytes[18] == 1,
      statusCode: bytes.readUInt16Station(at: 20),
      associationIdentifier: bytes.readUInt16Station(at: 22),
      reasonCode: bytes.readUInt16Station(at: 24),
      channel: bytes.readUInt16Station(at: 26),
      band: bytes[28],
      bssid: Data(bytes[32..<38]),
      stationAddress: Data(bytes[38..<44]),
      operationSequence: bytes.readUInt64Station(at: 44),
      transmittedFrames: bytes.readUInt32Station(at: 52),
      timeoutEvents: bytes.readUInt32Station(at: 56)
    )
  }

  static func decodeSecurityProfile(
    _ data: Data
  ) throws -> AlfaStationSecurityProfile {
    guard
      data.count == Self.legacySecurityProfileWireSize
        || data.count == Self.securityProfileWireSize
    else {
      throw AlfaStationClientError.invalidSecurityProfileLength(data.count)
    }
    let bytes = [UInt8](data)
    let version = bytes.readUInt32Station(at: 0)
    guard version == 1 || version == 2 else {
      throw AlfaStationClientError.invalidStatusVersion(version)
    }
    let declaredSize = bytes.readUInt32Station(at: 4)
    guard declaredSize == UInt32(data.count),
      (version == 1 && data.count == Self.legacySecurityProfileWireSize)
        || (version == 2 && data.count == Self.securityProfileWireSize)
    else {
      throw AlfaStationClientError.invalidDeclaredSize(declaredSize)
    }
    let rsnLength = Int(bytes.readUInt16Station(at: 8))
    let authenticatorRsnLength =
      version == 2
      ? Int(bytes.readUInt16Station(at: 14)) : rsnLength
    let supplicantEnd = 16 + rsnLength
    let supplicantSlotEnd = version == 2 ? 80 : data.count
    let authenticatorStart = 80
    let authenticatorEnd = authenticatorStart + authenticatorRsnLength
    guard (18...64).contains(rsnLength),
      (18...64).contains(authenticatorRsnLength),
      bytes[10] == 2,
      bytes[11] == 4,
      bytes[12] == 4,
      bytes[13] == 0,
      version == 2 || bytes[14...15].allSatisfy({ $0 == 0 }),
      bytes[supplicantEnd..<supplicantSlotEnd]
        .allSatisfy({ $0 == 0 }),
      version == 1
        || bytes[authenticatorEnd..<data.count].allSatisfy({ $0 == 0 })
    else {
      throw AlfaStationClientError.invalidSecurityProfile
    }

    var informationElement = Data([0x30, UInt8(rsnLength)])
    informationElement.append(contentsOf: bytes[16..<supplicantEnd])
    var authenticatorInformationElement = informationElement
    if version == 2 {
      authenticatorInformationElement = Data([
        0x30, UInt8(authenticatorRsnLength),
      ])
      authenticatorInformationElement.append(
        contentsOf: bytes[authenticatorStart..<authenticatorEnd]
      )
    }
    return AlfaStationSecurityProfile(
      authenticationSuiteType: bytes[10],
      pairwiseCipherSuiteType: bytes[11],
      groupCipherSuiteType: bytes[12],
      rsnInformationElement: informationElement,
      authenticatorRsnInformationElement: authenticatorInformationElement
    )
  }
}

extension Array where Element == UInt8 {
  fileprivate func readUInt16Station(at offset: Int) -> UInt16 {
    UInt16(self[offset]) | (UInt16(self[offset + 1]) << 8)
  }

  fileprivate func readUInt32Station(at offset: Int) -> UInt32 {
    UInt32(self[offset])
      | (UInt32(self[offset + 1]) << 8)
      | (UInt32(self[offset + 2]) << 16)
      | (UInt32(self[offset + 3]) << 24)
  }

  fileprivate func readUInt64Station(at offset: Int) -> UInt64 {
    var value: UInt64 = 0
    for index in 0..<8 {
      value |= UInt64(self[offset + index]) << UInt64(index * 8)
    }
    return value
  }
}

extension Data {
  fileprivate mutating func appendLittleEndianStation<T: FixedWidthInteger>(
    _ value: T
  ) {
    var littleEndian = value.littleEndian
    Swift.withUnsafeBytes(of: &littleEndian) { append(contentsOf: $0) }
  }
}
