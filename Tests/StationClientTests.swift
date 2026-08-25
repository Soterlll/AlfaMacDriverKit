import Foundation

private final class StubStationTransport: AlfaFirmwareControlTransport {
  var response: Data
  private(set) var selector: UInt32?
  private(set) var input: Data?
  private(set) var outputSize: Int?

  init(response: Data? = nil) {
    self.response = response ?? Self.validResponse()
  }

  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    self.selector = selector
    self.input = input
    self.outputSize = outputSize
    return response
  }

  static func validResponse() -> Data {
    var bytes = [UInt8](
      repeating: 0,
      count: AlfaStationClient.capabilitiesWireSize
    )
    bytes.writeStation(UInt32(1), at: 0)
    bytes.writeStation(
      UInt32(AlfaStationClient.capabilitiesWireSize),
      at: 4
    )
    bytes.writeStation(
      AlfaStationCapabilities.passiveScan.rawValue
        | AlfaStationCapabilities.monitorMode.rawValue
        | AlfaStationCapabilities.rawInjection.rawValue
        | AlfaStationCapabilities.stationManagement.rawValue
        | AlfaStationCapabilities.wpa2Personal.rawValue
        | AlfaStationCapabilities.ccmp.rawValue
        | AlfaStationCapabilities.ethernetDataPlane.rawValue
        | AlfaStationCapabilities.nativeNetworkInterface.rawValue,
      at: 8
    )
    bytes.writeStation(
      AlfaStationCapabilities.activeScan.rawValue,
      at: 16
    )
    bytes.writeStation(AlfaConnectionState.idle.rawValue, at: 24)
    bytes.writeStation(UInt16(1), at: 28)
    bytes.writeStation(UInt16(1), at: 30)
    return Data(bytes)
  }
}

extension Array where Element == UInt8 {
  fileprivate mutating func writeStation<T: FixedWidthInteger>(
    _ value: T,
    at offset: Int
  ) {
    var littleEndian = value.littleEndian
    Swift.withUnsafeBytes(of: &littleEndian) { valueBytes in
      replaceSubrange(
        offset..<(offset + valueBytes.count),
        with: valueBytes
      )
    }
  }
}

@main
private enum StationClientTests {
  static func main() throws {
    try testCapabilities()
    try testConnectionWireContract()
    try testSecurityProfile()
    try testDataPathDiagnostics()
    try testRejectsMalformedResponses()
  }

  private static func testCapabilities() throws {
    let transport = StubStationTransport()
    let snapshot = try AlfaStationClient(transport: transport).capabilities()

    precondition(transport.selector == 28)
    precondition(transport.input?.isEmpty == true)
    precondition(
      transport.outputSize == AlfaStationClient.capabilitiesWireSize
    )
    precondition(snapshot.implemented.contains(.passiveScan))
    precondition(snapshot.implemented.contains(.monitorMode))
    precondition(snapshot.implemented.contains(.rawInjection))
    precondition(snapshot.implemented.contains(.stationManagement))
    precondition(!snapshot.planned.contains(.stationManagement))
    precondition(snapshot.connectionState == .idle)
    precondition(snapshot.minimumStationProtocolVersion == 1)
    precondition(snapshot.maximumStationProtocolVersion == 1)
    precondition(snapshot.supportsManagedConnection)
  }

  private static func testDataPathDiagnostics() throws {
    var bytes = [UInt8](
      repeating: 0,
      count: AlfaStationClient.dataPathDiagnosticsWireSize
    )
    bytes.writeStation(UInt32(2), at: 0)
    bytes.writeStation(
      UInt32(AlfaStationClient.dataPathDiagnosticsWireSize),
      at: 4
    )
    bytes.writeStation(UInt64(101), at: 8)
    bytes.writeStation(UInt64(99), at: 16)
    bytes.writeStation(UInt64(2), at: 24)
    bytes.writeStation(UInt32(7), at: 60)
    bytes.writeStation(UInt32(128), at: 64)
    bytes.writeStation(UInt32(112), at: 68)
    bytes.writeStation(UInt32(3), at: 72)
    bytes.writeStation(UInt32(128), at: 76)

    let transport = StubStationTransport(response: Data(bytes))
    let diagnostics = try AlfaStationClient(transport: transport)
      .dataPathDiagnostics()

    precondition(transport.selector == 38)
    precondition(
      transport.outputSize == AlfaStationClient.dataPathDiagnosticsWireSize
    )
    precondition(diagnostics.submittedTransfers == 101)
    precondition(diagnostics.completedTransfers == 99)
    precondition(diagnostics.failedTransfers == 2)
    precondition(diagnostics.activeTransferCount == 7)
    precondition(diagnostics.peakActiveTransferCount == 128)
    precondition(diagnostics.peakPendingCount == 112)
    precondition(diagnostics.noBufferRejections == 3)
    precondition(diagnostics.maximumConcurrentTransfers == 128)
  }

  private static func testConnectionWireContract() throws {
    let request = try AlfaStationClient.connectRequest(
      AlfaStationNetworkSelection(
        ssid: Data("Test".utf8),
        bssid: Data([0x10, 0x20, 0x30, 0x40, 0x50, 0x60]),
        channel: 6,
        band: 0,
        activeProbeRequired: false
      )
    )
    let requestBytes = [UInt8](request)
    precondition(request.count == 28)
    precondition(requestBytes.readStationUInt32(at: 0) == 1)
    precondition(requestBytes.readStationUInt32(at: 4) == 28)
    precondition(requestBytes[8] == 6)
    precondition(requestBytes[18] == 4)
    precondition(Data(requestBytes[24..<28]) == Data("Test".utf8))

    let request5GHz = try AlfaStationClient.connectRequest(
      AlfaStationNetworkSelection(
        ssid: Data("Test".utf8),
        bssid: Data([0x10, 0x20, 0x30, 0x40, 0x50, 0x60]),
        channel: 149,
        band: 1,
        activeProbeRequired: false
      )
    )
    let request5GHzBytes = [UInt8](request5GHz)
    precondition(request5GHzBytes[8] == 149)
    precondition(request5GHzBytes[9] == 0)
    precondition(request5GHzBytes[10] == 1)

    do {
      _ = try AlfaStationClient.connectRequest(
        AlfaStationNetworkSelection(
          ssid: Data("Test".utf8),
          bssid: Data([0x10, 0x20, 0x30, 0x40, 0x50, 0x60]),
          channel: 35,
          band: 1,
          activeProbeRequired: false
        )
      )
      assertionFailure("Expected an unsupported 5 GHz channel to fail")
    } catch let error as AlfaStationClientError {
      precondition(error == .invalidSelection)
    }

    var statusBytes = [UInt8](
      repeating: 0,
      count: AlfaStationClient.connectionStatusWireSize
    )
    statusBytes.writeStation(UInt32(1), at: 0)
    statusBytes.writeStation(
      UInt32(AlfaStationClient.connectionStatusWireSize),
      at: 4
    )
    statusBytes.writeStation(
      AlfaConnectionState.performingWPA2Handshake.rawValue,
      at: 8
    )
    statusBytes[12] = AlfaStationManagementPhase.associated.rawValue
    statusBytes[13] = AlfaStationManagementOutcome.associationSucceeded.rawValue
    statusBytes[14] = AlfaStationManagementFailure.none.rawValue
    statusBytes[15] = AlfaStationManagementFrameKind.associationRequest.rawValue
    statusBytes[16] = 2
    statusBytes[17] = 1
    statusBytes.writeStation(UInt16(0x1234), at: 22)
    statusBytes.writeStation(UInt16(6), at: 26)
    statusBytes.replaceSubrange(
      32..<38,
      with: [0x10, 0x20, 0x30, 0x40, 0x50, 0x60]
    )
    statusBytes.replaceSubrange(
      38..<44,
      with: [0x02, 0x41, 0x4c, 0x46, 0x41, 0x35]
    )
    let status = try AlfaStationClient.decodeConnectionStatus(
      Data(statusBytes)
    )
    precondition(status.connectionState == .performingWPA2Handshake)
    precondition(status.phase == .associated)
    precondition(status.lastOutcome == .associationSucceeded)
    precondition(status.lastFailure == .none)
    precondition(status.lastFrameKind == .associationRequest)
    precondition(status.currentAttempt == 2)
    precondition(status.isActive)
    precondition(!status.isShuttingDown)
    precondition(status.associationIdentifier == 0x1234)
    precondition(status.channel == 6)

    var invalidStatus = statusBytes
    invalidStatus[13] = 0xff
    try expectStatusError(
      Data(invalidStatus),
      .invalidManagementOutcome(0xff)
    )
    invalidStatus = statusBytes
    invalidStatus[14] = 0xff
    try expectStatusError(
      Data(invalidStatus),
      .invalidManagementFailure(0xff)
    )
    invalidStatus = statusBytes
    invalidStatus[15] = 0xff
    try expectStatusError(
      Data(invalidStatus),
      .invalidManagementFrameKind(0xff)
    )
    invalidStatus = statusBytes
    invalidStatus[17] = 2
    try expectStatusError(
      Data(invalidStatus),
      .invalidManagementFlags(active: 2, shuttingDown: 0)
    )

    let groupKey = Data(repeating: 0x5a, count: 16)
    let receiveSequenceCounter = Data([1, 2, 3, 4, 5, 6, 0, 0])
    let transport = StubStationTransport(response: Data())
    try AlfaStationClient(transport: transport).replaceGroupKey(
      temporalKey: groupKey,
      keyIndex: 3,
      receiveSequenceCounter: receiveSequenceCounter
    )
    precondition(transport.selector == 37)
    precondition(transport.outputSize == 0)
    precondition(transport.input?.count == 40)
    let groupKeyRequest = try require(transport.input)
    precondition(groupKeyRequest[8] == 3)
    precondition(groupKeyRequest[9..<16].allSatisfy { $0 == 0 })
    precondition(groupKeyRequest.subdata(in: 16..<32) == groupKey)
    precondition(
      groupKeyRequest.subdata(in: 32..<40) == receiveSequenceCounter
    )
  }

  private static func testSecurityProfile() throws {
    let rsnInformation: [UInt8] = [
      0x01, 0x00, 0x00, 0x0f, 0xac, 0x04,
      0x01, 0x00, 0x00, 0x0f, 0xac, 0x04,
      0x01, 0x00, 0x00, 0x0f, 0xac, 0x02,
      0x0c, 0x00,
    ]
    var authenticatorRsnInformation = rsnInformation
    authenticatorRsnInformation[authenticatorRsnInformation.count - 1] = 0x8c
    var bytes = [UInt8](repeating: 0, count: 144)
    bytes.writeStation(UInt32(2), at: 0)
    bytes.writeStation(UInt32(144), at: 4)
    bytes.writeStation(UInt16(rsnInformation.count), at: 8)
    bytes[10] = 2
    bytes[11] = 4
    bytes[12] = 4
    bytes.writeStation(UInt16(authenticatorRsnInformation.count), at: 14)
    bytes.replaceSubrange(16..<(16 + rsnInformation.count), with: rsnInformation)
    bytes.replaceSubrange(
      80..<(80 + authenticatorRsnInformation.count),
      with: authenticatorRsnInformation
    )

    let transport = StubStationTransport(response: Data(bytes))
    let profile = try AlfaStationClient(transport: transport).securityProfile()
    precondition(transport.selector == 36)
    precondition(transport.input?.isEmpty == true)
    precondition(transport.outputSize == 144)
    precondition(profile.authenticationSuiteType == 2)
    precondition(profile.pairwiseCipherSuiteType == 4)
    precondition(profile.groupCipherSuiteType == 4)
    precondition(
      profile.rsnInformationElement
        == Data([0x30, UInt8(rsnInformation.count)] + rsnInformation)
    )
    precondition(
      profile.authenticatorRsnInformationElement
        == Data(
          [0x30, UInt8(authenticatorRsnInformation.count)]
            + authenticatorRsnInformation
        )
    )
  }

  private static func testRejectsMalformedResponses() throws {
    try expectError(
      Data(repeating: 0, count: 39),
      .invalidCapabilitiesLength(39)
    )

    var bytes = [UInt8](StubStationTransport.validResponse())
    bytes.writeStation(UInt32(2), at: 0)
    try expectError(
      Data(bytes),
      .unsupportedCapabilitiesVersion(2)
    )

    bytes = [UInt8](StubStationTransport.validResponse())
    bytes.writeStation(UInt32(39), at: 4)
    try expectError(Data(bytes), .invalidDeclaredSize(39))

    bytes = [UInt8](StubStationTransport.validResponse())
    bytes.writeStation(UInt64(1 << 1), at: 8)
    try expectError(
      Data(bytes),
      .overlappingCapabilities(1 << 1)
    )

    bytes = [UInt8](StubStationTransport.validResponse())
    let unknownCapability = UInt64(1) << 63
    bytes.writeStation(unknownCapability, at: 16)
    try expectError(
      Data(bytes),
      .unknownCapabilities(unknownCapability)
    )

    bytes = [UInt8](StubStationTransport.validResponse())
    bytes.writeStation(UInt32(99), at: 24)
    try expectError(Data(bytes), .invalidConnectionState(99))

    bytes = [UInt8](StubStationTransport.validResponse())
    bytes.writeStation(UInt16(2), at: 28)
    bytes.writeStation(UInt16(1), at: 30)
    try expectError(
      Data(bytes),
      .invalidProtocolRange(minimum: 2, maximum: 1)
    )

    bytes = [UInt8](StubStationTransport.validResponse())
    bytes[32] = 1
    try expectError(Data(bytes), .malformedReservedBytes)
  }

  private static func expectError(
    _ response: Data,
    _ expected: AlfaStationClientError
  ) throws {
    do {
      _ = try AlfaStationClient(
        transport: StubStationTransport(response: response)
      ).capabilities()
      assertionFailure("Expected station response validation failure")
    } catch let error as AlfaStationClientError {
      precondition(error == expected)
    }
  }

  private static func expectStatusError(
    _ response: Data,
    _ expected: AlfaStationClientError
  ) throws {
    do {
      _ = try AlfaStationClient.decodeConnectionStatus(response)
      assertionFailure("Expected station status validation failure")
    } catch let error as AlfaStationClientError {
      precondition(error == expected)
    }
  }

  private static func require<T>(_ value: T?) throws -> T {
    guard let value else {
      throw AlfaStationClientError.invalidKeyMaterial
    }
    return value
  }
}

extension Array where Element == UInt8 {
  fileprivate func readStationUInt32(at offset: Int) -> UInt32 {
    UInt32(self[offset])
      | (UInt32(self[offset + 1]) << 8)
      | (UInt32(self[offset + 2]) << 16)
      | (UInt32(self[offset + 3]) << 24)
  }
}
