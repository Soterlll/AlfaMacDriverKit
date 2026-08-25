import Foundation
import IOKit

private final class ScriptedManagedConnectionTransport:
  AlfaFirmwareControlTransport
{
  private static let bssid = Data([0x10, 0x20, 0x30, 0x40, 0x50, 0x60])
  private static let station = Data([0x02, 0x41, 0x4c, 0x46, 0x41, 0x35])
  private static let authenticatorNonce = Data((1...32).map(UInt8.init))
  private static let rsnInformation: [UInt8] = [
    0x01, 0x00, 0x00, 0x0f, 0xac, 0x04,
    0x01, 0x00, 0x00, 0x0f, 0xac, 0x04,
    0x01, 0x00, 0x00, 0x0f, 0xac, 0x02,
    0x0c, 0x00,
  ]

  private let corruptMessage3MIC: Bool
  private let pmk: Data
  private var pendingMessage3: Data?
  private var transientKey: WPA2PairwiseTransientKey?
  private var groupMessageDelivered = false
  private(set) var selectors: [UInt32] = []
  private(set) var installedKeyRequest: Data?
  private(set) var replacedGroupKeyRequest: Data?
  private(set) var transmittedEAPOLFrames: [Data] = []
  private var eapolSequence: UInt64 = 0
  private var secured = false

  init(corruptMessage3MIC: Bool = false) throws {
    self.corruptMessage3MIC = corruptMessage3MIC
    pmk = try WPA2Crypto.derivePMK(
      passphrase: Data("correct horse battery staple".utf8),
      ssid: Data("TestNetwork".utf8)
    )
  }

  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    selectors.append(selector)
    switch selector {
    case 29:
      precondition(!input.isEmpty)
      precondition(outputSize == 0)
      let bytes = [UInt8](input)
      precondition(bytes[8] == 36)
      precondition(bytes[9] == 0)
      precondition(bytes[10] == 1)
      return Data()
    case 30:
      return connectionStatus(connected: secured)
    case 31:
      secured = false
      return Data()
    case 32:
      let payload: Data
      if secured {
        if groupMessageDelivered {
          throw IOKitFirmwareControlTransportError.requestFailed(
            kIOReturnNotReady
          )
        }
        groupMessageDelivered = true
        payload = try groupMessage1()
      } else if transmittedEAPOLFrames.count <= 1 {
        payload = try message1()
      } else {
        payload = try requireMessage3()
      }
      eapolSequence += 1
      return eapolWire(payload: payload, sequence: eapolSequence)
    case 33:
      let ethernet = input.subdata(in: 8..<input.count)
      transmittedEAPOLFrames.append(ethernet)
      if transmittedEAPOLFrames.count == 1 {
        let message2 = try WPA2EAPOLKeyFrame(
          data: ethernet.subdata(in: 14..<ethernet.count)
        )
        precondition(
          message2.keyData
            == Data(
              [0x30, UInt8(Self.rsnInformation.count)]
                + Self.rsnInformation)
        )
        pendingMessage3 = try message3(from: ethernet)
      } else if transmittedEAPOLFrames.count == 2 {
        precondition(
          transmittedEAPOLFrames[1] == transmittedEAPOLFrames[0]
        )
      } else if transmittedEAPOLFrames.count == 4 {
        precondition(replacedGroupKeyRequest != nil)
        let message2 = try WPA2EAPOLKeyFrame(
          data: ethernet.subdata(in: 14..<ethernet.count)
        )
        precondition(message2.replayCounter == 3)
        precondition(message2.keyLength == 0)
        precondition(message2.keyData.isEmpty)
        precondition(!message2.keyInformation.contains(.pairwise))
      }
      return Data()
    case 34:
      precondition(input.count == 56)
      installedKeyRequest = input
      return Data()
    case 35:
      precondition(installedKeyRequest != nil)
      precondition(transmittedEAPOLFrames.count == 3)
      secured = true
      return Data()
    case 36:
      return securityProfile()
    case 37:
      precondition(secured)
      precondition(input.count == 40)
      replacedGroupKeyRequest = input
      return Data()
    case 38:
      return dataPathDiagnostics()
    default:
      preconditionFailure("Unexpected selector \(selector)")
    }
  }

  private func securityProfile() -> Data {
    var bytes = [UInt8](repeating: 0, count: 80)
    bytes.writeManaged(UInt32(1), at: 0)
    bytes.writeManaged(UInt32(80), at: 4)
    bytes.writeManaged(UInt16(Self.rsnInformation.count), at: 8)
    bytes[10] = 2
    bytes[11] = 4
    bytes[12] = 4
    bytes.replaceSubrange(
      16..<(16 + Self.rsnInformation.count),
      with: Self.rsnInformation
    )
    return Data(bytes)
  }

  private func dataPathDiagnostics() -> Data {
    var bytes = [UInt8](
      repeating: 0,
      count: AlfaStationClient.dataPathDiagnosticsWireSize
    )
    bytes.writeManaged(UInt32(2), at: 0)
    bytes.writeManaged(
      UInt32(AlfaStationClient.dataPathDiagnosticsWireSize),
      at: 4
    )
    bytes.writeManaged(UInt64(4), at: 8)
    bytes.writeManaged(UInt64(4), at: 16)
    bytes.writeManaged(UInt32(128), at: 76)
    return Data(bytes)
  }

  private func connectionStatus(connected: Bool) -> Data {
    var bytes = [UInt8](
      repeating: 0,
      count: AlfaStationClient.connectionStatusWireSize
    )
    bytes.writeManaged(UInt32(1), at: 0)
    bytes.writeManaged(
      UInt32(AlfaStationClient.connectionStatusWireSize),
      at: 4
    )
    bytes.writeManaged(
      connected
        ? AlfaConnectionState.connected.rawValue
        : AlfaConnectionState.performingWPA2Handshake.rawValue,
      at: 8
    )
    bytes[12] = AlfaStationManagementPhase.associated.rawValue
    bytes.writeManaged(UInt16(1), at: 22)
    bytes.writeManaged(UInt16(36), at: 26)
    bytes[28] = 1
    bytes.replaceSubrange(32..<38, with: Self.bssid)
    bytes.replaceSubrange(38..<44, with: Self.station)
    return Data(bytes)
  }

  private func message1() throws -> Data {
    try WPA2EAPOLKeyFrame(
      keyInformation: WPA2EAPOLKeyInformation(rawValue: 2).union([
        .pairwise, .acknowledgement,
      ]),
      replayCounter: 1,
      nonce: Self.authenticatorNonce
    ).encoded()
  }

  private func message3(from message2Ethernet: Data) throws -> Data {
    let message2 = try WPA2EAPOLKeyFrame(
      data: message2Ethernet.subdata(in: 14..<message2Ethernet.count)
    )
    let transientKey = try WPA2Crypto.derivePTK(
      pmk: pmk,
      authenticatorAddress: Self.bssid,
      stationAddress: Self.station,
      authenticatorNonce: Self.authenticatorNonce,
      stationNonce: message2.nonce
    )
    self.transientKey = transientKey
    var keyData = Data(
      [0x30, UInt8(Self.rsnInformation.count)] + Self.rsnInformation
    )
    keyData.append(contentsOf: [
      0xdd, 0x16, 0x00, 0x0f, 0xac, 0x01, 0x02, 0x00,
    ])
    keyData.append(
      Data([
        0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
        0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff,
      ])
    )
    keyData.append(contentsOf: [0x00, 0x00])
    let encryptedKeyData = try WPA2Crypto.wrapKeyData(
      kek: transientKey.keyEncryptionKey,
      plaintext: keyData
    )
    var frame = try WPA2EAPOLKeyFrame(
      keyInformation: WPA2EAPOLKeyInformation(rawValue: 2).union([
        .pairwise, .install, .acknowledgement, .messageIntegrityCode,
        .secure, .encryptedKeyData,
      ]),
      replayCounter: 2,
      nonce: Self.authenticatorNonce,
      keyData: encryptedKeyData
    )
    var mic = try WPA2Crypto.messageIntegrityCode(
      key: transientKey.keyConfirmationKey,
      eapolFrame: frame.encoded(zeroMIC: true)
    )
    if corruptMessage3MIC {
      mic[0] ^= 0xff
    }
    frame = try frame.replacingMIC(mic)
    return frame.encoded()
  }

  private func groupMessage1() throws -> Data {
    guard let transientKey else {
      throw AlfaManagedConnectionError.handshakeDidNotComplete
    }
    var keyData = Data([
      0xdd, 0x16, 0x00, 0x0f, 0xac, 0x01, 0x03, 0x00,
    ])
    keyData.append(
      Data([
        0xff, 0xee, 0xdd, 0xcc, 0xbb, 0xaa, 0x99, 0x88,
        0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0x00,
      ])
    )
    let encryptedKeyData = try WPA2Crypto.wrapKeyData(
      kek: transientKey.keyEncryptionKey,
      plaintext: keyData
    )
    var frame = try WPA2EAPOLKeyFrame(
      keyInformation: WPA2EAPOLKeyInformation(rawValue: 2).union([
        .acknowledgement, .messageIntegrityCode, .secure, .encryptedKeyData,
      ]),
      keyLength: 0,
      replayCounter: 3,
      nonce: Data(repeating: 0, count: 32),
      keyData: encryptedKeyData
    )
    frame = try frame.replacingMIC(
      WPA2Crypto.messageIntegrityCode(
        key: transientKey.keyConfirmationKey,
        eapolFrame: frame.encoded(zeroMIC: true)
      )
    )
    return frame.encoded()
  }

  private func requireMessage3() throws -> Data {
    guard let pendingMessage3 else {
      throw AlfaManagedConnectionError.handshakeDidNotComplete
    }
    return pendingMessage3
  }

  private func eapolWire(payload: Data, sequence: UInt64) -> Data {
    var ethernet = Data()
    ethernet.append(Self.station)
    ethernet.append(Self.bssid)
    ethernet.append(contentsOf: [0x88, 0x8e])
    ethernet.append(payload)

    var wire = Data()
    wire.appendManaged(UInt32(1))
    wire.appendManaged(UInt32(ethernet.count))
    wire.appendManaged(sequence)
    wire.append(ethernet)
    return wire
  }
}

extension Data {
  fileprivate mutating func appendManaged<T: FixedWidthInteger>(_ value: T) {
    var littleEndian = value.littleEndian
    Swift.withUnsafeBytes(of: &littleEndian) { append(contentsOf: $0) }
  }
}

extension Array where Element == UInt8 {
  fileprivate mutating func writeManaged<T: FixedWidthInteger>(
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
@MainActor
private enum ManagedConnectionServiceTests {
  static func main() async throws {
    let transport = try ScriptedManagedConnectionTransport()
    let service = AlfaManagedConnectionService(transport: transport)
    let network = AlfaNetworkDisplayItem(
      id: "10:20:30:40:50:60",
      ssid: "TestNetwork",
      bssid: "10:20:30:40:50:60",
      ssidBytes: Data("TestNetwork".utf8),
      bssidBytes: [0x10, 0x20, 0x30, 0x40, 0x50, 0x60],
      security: .mixed,
      securityCapabilities: 1 << 3 | 1 << 5,
      channel: 36,
      band: .band5GHz,
      signalDbm: -42,
      observationCount: 4,
      probeResponse: false,
      beaconInterval: 100,
      observedAt: Date(timeIntervalSince1970: 0)
    )
    var states: [AlfaConnectionState] = []
    var diagnostics: [AlfaConnectionDiagnosticEvent] = []

    try await service.connect(
      network: network,
      credential: Data("correct horse battery staple".utf8),
      diagnosticEvent: { diagnostics.append($0) },
      stateChanged: { states.append($0) }
    )

    precondition(states.contains(.performingWPA2Handshake))
    precondition(states.last == .connected)
    precondition(diagnostics.first?.stage == .attempt)
    precondition(diagnostics.first?.outcome == .started)
    precondition(
      diagnostics.contains {
        $0.stage == .driverStatus
          && $0.detail.contains("phase=associated")
      }
    )
    precondition(
      diagnostics.contains {
        $0.stage == .eapolReceive
          && $0.detail.contains("kind=pairwise-message-1")
          && $0.detail.contains("replay=1")
      }
    )
    precondition(
      diagnostics.contains {
        $0.stage == .eapolReceive
          && $0.detail.contains("kind=pairwise-message-3")
          && $0.detail.contains("replay=2")
      }
    )
    precondition(
      diagnostics.contains {
        $0.stage == .keyInstallation && $0.outcome == .succeeded
      }
    )
    precondition(
      diagnostics.contains {
        $0.stage == .portSecurity && $0.outcome == .succeeded
      }
    )
    precondition(
      diagnostics.contains {
        $0.stage == .attempt && $0.outcome == .succeeded
      }
    )
    precondition(
      diagnostics.allSatisfy {
        !$0.detail.contains("correct horse battery staple")
          && !$0.detail.contains("00112233445566778899aabbccddeeff")
      }
    )
    precondition(transport.transmittedEAPOLFrames.count == 3)
    precondition(transport.installedKeyRequest?.count == 56)
    precondition(
      transport.selectors.filter { $0 == 32 || $0 == 33 }
        == [32, 33, 32, 33, 32, 33]
    )
    guard let installIndex = transport.selectors.firstIndex(of: 34) else {
      preconditionFailure("Missing initial key installation.")
    }
    precondition(
      Array(transport.selectors[(installIndex - 1)...(installIndex + 2)])
        == [33, 34, 35, 30]
    )
    let finalStatus = try service.connectionStatus()
    precondition(finalStatus.connectionState == .connected)

    let rekeyDeadline = Date().addingTimeInterval(2)
    while transport.replacedGroupKeyRequest == nil,
      Date() < rekeyDeadline
    {
      try await Task.sleep(for: .milliseconds(10))
    }
    precondition(transport.replacedGroupKeyRequest?.count == 40)
    precondition(transport.transmittedEAPOLFrames.count == 4)
    guard let replaceIndex = transport.selectors.firstIndex(of: 37) else {
      preconditionFailure("Missing group key replacement.")
    }
    precondition(transport.selectors[replaceIndex + 1] == 33)
    try service.disconnect()
    try await testMICFailureDiagnostics(network: network)
  }

  private static func testMICFailureDiagnostics(
    network: AlfaNetworkDisplayItem
  ) async throws {
    let transport = try ScriptedManagedConnectionTransport(
      corruptMessage3MIC: true
    )
    let service = AlfaManagedConnectionService(transport: transport)
    var diagnostics: [AlfaConnectionDiagnosticEvent] = []
    do {
      try await service.connect(
        network: network,
        credential: Data("correct horse battery staple".utf8),
        diagnosticEvent: { diagnostics.append($0) },
        stateChanged: { _ in }
      )
      preconditionFailure("Expected Message 3 MIC validation failure.")
    } catch WPA2SecurityError.invalidMessageIntegrityCode {
    }

    precondition(
      diagnostics.contains {
        $0.stage == .eapolReceive
          && $0.detail.contains("kind=pairwise-message-3")
          && $0.detail.contains("replay=2")
      }
    )
    precondition(
      diagnostics.contains {
        $0.stage == .attempt && $0.outcome == .failed
          && $0.detail.contains("invalidMessageIntegrityCode")
      }
    )
    precondition(
      !diagnostics.contains {
        $0.stage == .keyInstallation || $0.stage == .portSecurity
      }
    )
    precondition(
      diagnostics.allSatisfy {
        !$0.detail.contains("correct horse battery staple")
          && !$0.detail.contains("00112233445566778899aabbccddeeff")
      }
    )
  }
}
