import Foundation

private final class StubCLITransport: AlfaFirmwareControlTransport {
  struct Call {
    let selector: UInt32
    let input: Data
    let outputSize: Int
  }

  private(set) var calls: [Call] = []
  private var txStatusCallCount = 0
  private let diagnosticSafe: Bool

  init(diagnosticSafe: Bool = true) {
    self.diagnosticSafe = diagnosticSafe
  }

  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    calls.append(Call(selector: selector, input: input, outputSize: outputSize))
    switch selector {
    case 0:
      return diagnosticSnapshot()
    case 4:
      return firmwareStatus()
    case 20:
      return radioStatus()
    case 21:
      var bytes = [UInt8](repeating: 0, count: outputSize)
      bytes.writeCLI(UInt32(2), at: 0)
      bytes.writeCLI(UInt32(8), at: 4)
      bytes.writeCLI(UInt64(1), at: 8)
      bytes[16...23] = [0, 0, 8, 0, 0, 0, 0, 0]
      return Data(bytes)
    case 22:
      return scanSnapshot()
    case 23:
      return captureStatistics()
    case 24:
      return injectionReceipt()
    case 25:
      return injectionStatistics()
    case 26:
      return channelPermissions()
    case 27:
      txStatusCallCount += 1
      return txStatus(found: txStatusCallCount > 1)
    case 28:
      return stationCapabilities()
    case 30:
      return stationStatus()
    case 38:
      return dataPathDiagnostics()
    case 39:
      return rxPhyDiagnostics()
    case 40:
      return stationBssRlmDiagnostics()
    case 41:
      return stationChannelCommandDiagnostics()
    case 42:
      return blockAckDiagnostics()
    default:
      return Data()
    }
  }

  private func diagnosticSnapshot() -> Data {
    var bytes = [UInt8](repeating: 0, count: 64)
    bytes.writeCLI(UInt32(1), at: 0)
    bytes.writeCLI(UInt32(64), at: 4)
    bytes.writeCLI(UInt32(0x7961), at: 8)
    bytes.writeCLI(UInt32(0x10), at: 12)
    bytes.writeCLI(
      diagnosticSafe
        ? DiagnosticReadiness.quiescent.rawValue
        : DiagnosticReadiness.active.rawValue,
      at: 32
    )
    var flags = DiagnosticFlags.chipIdentifierValid
      .union(.hardwareRevisionValid)
      .union(.registerValuesValid)
    if diagnosticSafe {
      flags.insert(.safeForDmaConfiguration)
    } else {
      flags.insert(.txDmaBusy)
    }
    bytes.writeCLI(flags.rawValue, at: 36)
    return Data(bytes)
  }

  private func firmwareStatus() -> Data {
    var bytes = [UInt8](repeating: 0, count: 48)
    bytes.writeCLI(UInt32(1), at: 0)
    bytes.writeCLI(AlfaFirmwareStagingState.initialized.rawValue, at: 4)
    return Data(bytes)
  }

  private func radioStatus() -> Data {
    var bytes = [UInt8](repeating: 0, count: 16)
    bytes.writeCLI(UInt32(1), at: 0)
    bytes.writeCLI(AlfaRadioState.monitorReady.rawValue, at: 4)
    bytes.writeCLI(UInt16(36), at: 8)
    bytes[10] = AlfaRadioBand.band5GHz.rawValue
    return Data(bytes)
  }

  private func scanSnapshot() -> Data {
    var bytes = [UInt8](repeating: 0, count: 96)
    bytes.writeCLI(UInt32(1), at: 0)
    bytes.writeCLI(UInt32(1), at: 4)
    bytes.writeCLI(UInt32(80), at: 8)
    bytes[16] = 65
    bytes[17] = 80
    bytes[48] = 2
    bytes[49] = 6
    bytes[50] = AlfaRadioBand.band5GHz.rawValue
    bytes[51] = 1
    bytes[52...57] = [0, 1, 2, 3, 4, 5]
    bytes[58] = UInt8(bitPattern: -42)
    bytes.writeCLI(UInt16(36), at: 60)
    bytes.writeCLI(UInt16(100), at: 62)
    bytes.writeCLI(UInt64(11), at: 68)
    bytes.writeCLI(UInt64(7), at: 76)
    return Data(bytes)
  }

  private func captureStatistics() -> Data {
    var bytes = [UInt8](repeating: 0, count: 128)
    bytes.writeCLI(UInt32(1), at: 0)
    bytes.writeCLI(UInt32(15), at: 4)
    bytes.writeCLI(UInt64(9), at: 16)
    bytes.writeCLI(UInt64(3), at: 88)
    return Data(bytes)
  }

  private func rxPhyDiagnostics() -> Data {
    var bytes = [UInt8](repeating: 0, count: 1112)
    bytes.writeCLI(UInt32(4), at: 0)
    bytes.writeCLI(UInt32(131), at: 4)
    bytes.writeCLI(UInt64(101), at: 8)
    bytes.writeCLI(UInt64(99), at: 16)
    bytes.writeCLI(UInt64(98), at: 24)
    bytes.writeCLI(UInt64(20), at: 72)
    bytes.writeCLI(UInt64(40), at: 80)
    bytes.writeCLI(UInt64(20), at: 128)
    bytes.writeCLI(UInt64(99), at: 216)
    bytes.writeCLI(UInt64(99), at: 264)
    bytes.writeCLI(UInt64(99), at: 288)
    bytes.writeCLI(UInt64(99), at: 400)
    bytes.writeCLI(UInt64(99), at: 632)
    bytes.writeCLI(UInt64(99), at: 640)
    bytes.writeCLI(UInt64(bitPattern: Int64(-5_940)), at: 664)
    bytes.writeCLI(UInt64(bitPattern: Int64(-6_237)), at: 672)
    bytes[696] = UInt8(bitPattern: -70)
    bytes[697] = UInt8(bitPattern: -73)
    bytes[700] = UInt8(bitPattern: -50)
    bytes[701] = UInt8(bitPattern: -54)
    bytes[704] = UInt8(bitPattern: -61)
    bytes[705] = UInt8(bitPattern: -64)
    bytes[708] = 3
    bytes.writeCLI(UInt64(7), at: 720)
    bytes.writeCLI(UInt64(6), at: 728)
    bytes.writeCLI(UInt64(5), at: 736)
    bytes.writeCLI(UInt64(4), at: 744)
    bytes.writeCLI(UInt64(3), at: 752)
    bytes.writeCLI(UInt64(90), at: 760)
    bytes.writeCLI(UInt64(8), at: 768)
    bytes.writeCLI(UInt64(1), at: 776)
    bytes.writeCLI(UInt64(100), at: 792)
    bytes.writeCLI(UInt64(11), at: 800)
    bytes.writeCLI(UInt64(10), at: 808)
    bytes.writeCLI(UInt64(8), at: 816)
    bytes.writeCLI(UInt64(10), at: 840)
    bytes.writeCLI(UInt64(10), at: 912)
    return Data(bytes)
  }

  private func stationBssRlmDiagnostics() -> Data {
    var bytes = [UInt8](repeating: 0, count: 48)
    bytes.writeCLI(UInt32(1), at: 0)
    bytes.writeCLI(UInt32(13), at: 4)
    bytes.writeCLI(UInt64(7), at: 8)
    bytes.writeCLI(UInt16(116), at: 16)
    bytes.writeCLI(UInt16(122), at: 18)
    bytes[24] = 1
    bytes[25] = 2
    bytes[26] = 116
    bytes[27] = 122
    bytes[28] = 2
    bytes[29] = 4
    bytes[30] = 1
    bytes[31] = 1
    bytes[32] = 3
    return Data(bytes)
  }

  private func stationChannelCommandDiagnostics() -> Data {
    var bytes = [UInt8](repeating: 0, count: 48)
    bytes.writeCLI(UInt32(1), at: 0)
    bytes.writeCLI(UInt32(17), at: 4)
    bytes.writeCLI(UInt64(8), at: 8)
    bytes.writeCLI(UInt16(116), at: 16)
    bytes.writeCLI(UInt16(122), at: 18)
    bytes[24] = 1
    bytes[25] = 2
    bytes.writeCLI(UInt16(0x08), at: 26)
    bytes[28] = 116
    bytes[29] = 122
    bytes[30] = 2
    bytes[31] = 2
    bytes[32] = 2
    bytes[36] = 1
    bytes[37] = 3
    return Data(bytes)
  }

  private func blockAckDiagnostics() -> Data {
    var bytes = [UInt8](repeating: 0, count: 112)
    bytes.writeCLI(UInt32(1), at: 0)
    bytes.writeCLI(UInt32(27), at: 4)
    bytes.writeCLI(UInt64(2), at: 8)
    bytes.writeCLI(UInt64(1), at: 16)
    bytes.writeCLI(UInt64(100), at: 24)
    bytes.writeCLI(UInt64(101), at: 32)
    bytes.writeCLI(UInt16(17), at: 40)
    bytes.writeCLI(UInt16(1), at: 44)
    bytes.writeCLI(UInt16(64), at: 46)
    bytes[48] = 5
    bytes[50] = 1
    bytes[52] = 1
    bytes[53] = 3
    bytes[54] = 2
    bytes[55] = 0x1f
    bytes.writeCLI(UInt64(2), at: 64)
    bytes.writeCLI(UInt64(200), at: 72)
    bytes.writeCLI(UInt16(18), at: 88)
    bytes.writeCLI(UInt16(64), at: 94)
    bytes[96] = 6
    bytes[97] = 1
    bytes[98] = 2
    bytes[103] = 0x09
    return Data(bytes)
  }

  private func injectionReceipt() -> Data {
    var bytes = [UInt8](repeating: 0, count: 24)
    bytes.writeCLI(UInt32(1), at: 0)
    bytes[4] = 7
    bytes[5] = AlfaTxQueue.bestEffort.rawValue
    bytes.writeCLI(UInt32(96), at: 8)
    bytes.writeCLI(UInt64(1), at: 16)
    return Data(bytes)
  }

  private func injectionStatistics() -> Data {
    var bytes = [UInt8](repeating: 0, count: 40)
    bytes.writeCLI(UInt32(1), at: 0)
    bytes.writeCLI(UInt32(6), at: 4)
    bytes.writeCLI(UInt64(2), at: 8)
    bytes.writeCLI(UInt64(1), at: 16)
    bytes.writeCLI(UInt32(96), at: 24)
    bytes[32] = 7
    bytes[33] = AlfaTxQueue.bestEffort.rawValue
    return Data(bytes)
  }

  private func channelPermissions() -> Data {
    var bytes = [UInt8](repeating: 0, count: 8 + 128 * 4)
    bytes.writeCLI(UInt32(1), at: 0)
    bytes.writeCLI(UInt16(2), at: 4)
    bytes[8] = AlfaRadioBand.band2GHz.rawValue
    bytes[9] = 1
    bytes.writeCLI(UInt16(6), at: 10)
    bytes[12] = AlfaRadioBand.band5GHz.rawValue
    bytes.writeCLI(UInt16(36), at: 14)
    return Data(bytes)
  }

  private func txStatus(found: Bool) -> Data {
    var bytes = [UInt8](repeating: 0, count: 40)
    bytes.writeCLI(UInt32(1), at: 0)
    guard found else {
      return Data(bytes)
    }
    bytes[4] = 1
    bytes[5] = 1
    bytes[7] = 1
    bytes.writeCLI(UInt16(7), at: 8)
    bytes.writeCLI(UInt16(12), at: 10)
    bytes.writeCLI(UInt32(1234), at: 12)
    bytes.writeCLI(UInt16(321), at: 16)
    bytes[18] = AlfaTxQueue.bestEffort.rawValue
    bytes.writeCLI(UInt64(2), at: 24)
    bytes[32] = 1
    return Data(bytes)
  }

  private func stationCapabilities() -> Data {
    var bytes = [UInt8](
      repeating: 0,
      count: AlfaStationClient.capabilitiesWireSize
    )
    bytes.writeCLI(UInt32(1), at: 0)
    bytes.writeCLI(UInt32(AlfaStationClient.capabilitiesWireSize), at: 4)
    bytes.writeCLI(
      AlfaStationCapabilities.passiveScan.rawValue
        | AlfaStationCapabilities.monitorMode.rawValue
        | AlfaStationCapabilities.rawInjection.rawValue,
      at: 8
    )
    bytes.writeCLI(
      AlfaStationCapabilities.activeScan.rawValue
        | AlfaStationCapabilities.stationManagement.rawValue
        | AlfaStationCapabilities.wpa2Personal.rawValue
        | AlfaStationCapabilities.ccmp.rawValue
        | AlfaStationCapabilities.ethernetDataPlane.rawValue
        | AlfaStationCapabilities.nativeNetworkInterface.rawValue,
      at: 16
    )
    bytes.writeCLI(AlfaConnectionState.idle.rawValue, at: 24)
    return Data(bytes)
  }

  private func stationStatus() -> Data {
    var bytes = [UInt8](
      repeating: 0,
      count: AlfaStationClient.connectionStatusWireSize
    )
    bytes.writeCLI(UInt32(1), at: 0)
    bytes.writeCLI(
      UInt32(AlfaStationClient.connectionStatusWireSize),
      at: 4
    )
    bytes.writeCLI(AlfaConnectionState.authenticating.rawValue, at: 8)
    bytes[12] = AlfaStationManagementPhase.authenticating.rawValue
    bytes[13] = AlfaStationManagementOutcome.transmitFrame.rawValue
    bytes[14] = AlfaStationManagementFailure.none.rawValue
    bytes[15] = AlfaStationManagementFrameKind.authenticationRequest.rawValue
    bytes[16] = 1
    bytes[17] = 1
    bytes.writeCLI(UInt16(6), at: 26)
    bytes[32...37] = [0x48, 0x5d, 0x35, 0xa0, 0xc1, 0xea]
    bytes[38...43] = [0x02, 0x41, 0x4c, 0x46, 0x41, 0x35]
    bytes.writeCLI(UInt64(4), at: 44)
    bytes.writeCLI(UInt32(1), at: 52)
    return Data(bytes)
  }

  private func dataPathDiagnostics() -> Data {
    var bytes = [UInt8](
      repeating: 0,
      count: AlfaStationClient.dataPathDiagnosticsWireSize
    )
    bytes.writeCLI(UInt32(2), at: 0)
    bytes.writeCLI(
      UInt32(AlfaStationClient.dataPathDiagnosticsWireSize),
      at: 4
    )
    bytes.writeCLI(UInt64(10), at: 8)
    bytes.writeCLI(UInt64(10), at: 16)
    bytes.writeCLI(UInt32.max, at: 48)
    bytes.writeCLI(UInt32(7), at: 60)
    bytes.writeCLI(UInt32(128), at: 64)
    bytes.writeCLI(UInt32(112), at: 68)
    bytes.writeCLI(UInt32(3), at: 72)
    bytes.writeCLI(UInt32(128), at: 76)
    return Data(bytes)
  }
}

extension Array where Element == UInt8 {
  fileprivate mutating func writeCLI<T: FixedWidthInteger>(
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

  fileprivate func readCLI<T: FixedWidthInteger>(
    _ type: T.Type,
    at offset: Int
  ) -> T {
    var value: T = 0
    let byteCount = MemoryLayout<T>.size
    Swift.withUnsafeMutableBytes(of: &value) { destination in
      destination.copyBytes(from: self[offset..<(offset + byteCount)])
    }
    return T(littleEndian: value)
  }
}

@main
private enum AlfaWlanCLITests {
  static func main() throws {
    try testHelpAliases()
    testCaptureTimestampConversion()
    try testDiagnostics()
    try testRxPhyDiagnostics()
    try testStationBssRlmDiagnostics()
    try testStationChannelCommandDiagnostics()
    try testBlockAckDiagnostics()
    try testControlCommands()
    try testFirmwareAdopt()
    try testUnsafeFirmwareLoadIsRejected()
    try testStatusChannelsAndScan()
    try testStationCapabilities()
    try testCaptureFiles()
    try testAuthorizedInjection()
  }

  private static func testHelpAliases() throws {
    let transport = StubCLITransport()
    precondition(AlfaWlanCLI.recognizes(["AlfaMacDriver", "help"]))
    precondition(AlfaWlanCLI.recognizes(["AlfaMacDriver", "--help"]))
    precondition(AlfaWlanCLI.recognizes(["AlfaMacDriver", "-h"]))
    precondition(!AlfaWlanCLI.recognizes(["AlfaMacDriver"]))

    try CLI.run(["AlfaMacDriver", "--help"], transport: transport)
    try CLI.run(["AlfaMacDriver", "-h"], transport: transport)
    precondition(transport.calls.isEmpty)
  }

  private static func testCaptureTimestampConversion() {
    precondition(
      AlfaCaptureTimestamp.epochMicroseconds(
        completionAbsoluteTime: 900_000,
        nowAbsoluteTime: 1_000_000,
        nowEpochMicroseconds: 5_000_000,
        timebaseNumerator: 1,
        timebaseDenominator: 1
      ) == 4_999_900
    )
    precondition(
      AlfaCaptureTimestamp.epochMicroseconds(
        completionAbsoluteTime: 0,
        nowAbsoluteTime: 1_000_000,
        nowEpochMicroseconds: 5_000_000,
        timebaseNumerator: 1,
        timebaseDenominator: 1
      ) == 5_000_000
    )
  }

  private static func testDiagnostics() throws {
    let transport = StubCLITransport()
    precondition(
      AlfaWlanCLI.recognizes(["alfa-wlan", "diagnostics", "--json"])
    )
    try CLI.run(
      ["alfa-wlan", "diagnostics", "--json"],
      transport: transport
    )
    precondition(transport.calls.count == 1)
    precondition(transport.calls[0].selector == 0)
    precondition(transport.calls[0].input.isEmpty)
    precondition(transport.calls[0].outputSize == 64)
  }

  private static func testRxPhyDiagnostics() throws {
    let transport = StubCLITransport()
    precondition(
      AlfaWlanCLI.recognizes(["alfa-wlan", "rx-phy-diagnostics", "--json"])
    )
    try CLI.run(
      ["alfa-wlan", "rx-phy-diagnostics", "--json"],
      transport: transport
    )
    precondition(transport.calls.count == 1)
    precondition(transport.calls[0].selector == 39)
    precondition(transport.calls[0].outputSize == 1112)
  }

  private static func testStationBssRlmDiagnostics() throws {
    let transport = StubCLITransport()
    precondition(
      AlfaWlanCLI.recognizes([
        "alfa-wlan", "station-bss-rlm-diagnostics", "--json",
      ])
    )
    try CLI.run(
      ["alfa-wlan", "station-bss-rlm-diagnostics", "--json"],
      transport: transport
    )
    precondition(transport.calls.count == 1)
    precondition(transport.calls[0].selector == 40)
    precondition(transport.calls[0].outputSize == 48)
  }

  private static func testStationChannelCommandDiagnostics() throws {
    let transport = StubCLITransport()
    precondition(
      AlfaWlanCLI.recognizes([
        "alfa-wlan", "station-channel-command-diagnostics", "--json",
      ])
    )
    try CLI.run(
      ["alfa-wlan", "station-channel-command-diagnostics", "--json"],
      transport: transport
    )
    precondition(transport.calls.count == 1)
    precondition(transport.calls[0].selector == 41)
    precondition(transport.calls[0].outputSize == 48)
  }

  private static func testBlockAckDiagnostics() throws {
    let transport = StubCLITransport()
    precondition(
      AlfaWlanCLI.recognizes([
        "alfa-wlan", "block-ack-diagnostics", "--json",
      ])
    )
    try CLI.run(
      ["alfa-wlan", "block-ack-diagnostics", "--json"],
      transport: transport
    )
    precondition(transport.calls.count == 1)
    precondition(transport.calls[0].selector == 42)
    precondition(transport.calls[0].outputSize == 112)
  }

  private static func testControlCommands() throws {
    let transport = StubCLITransport()
    let directory = try makeTemporaryDirectory()
    defer { try? FileManager.default.removeItem(at: directory) }
    let patch = directory.appendingPathComponent("patch.bin")
    let ram = directory.appendingPathComponent("ram.bin")
    try Data([1]).write(to: patch)
    try Data([2]).write(to: ram)

    try CLI.run(
      [
        "alfa-wlan",
        "firmware-load",
        "--patch",
        patch.path,
        "--ram",
        ram.path,
      ],
      transport: transport
    )
    try CLI.run(
      [
        "alfa-wlan",
        "radio-init",
        "--mac",
        "02:11:22:33:44:55",
        "--country",
        "DE",
        "--channels",
        "2:1,2:6,5:36",
        "--inject-channels",
        "2:1,5:36",
        "--initial",
        "2:6",
      ],
      transport: transport
    )
    try CLI.run(["alfa-wlan", "monitor-on"], transport: transport)
    try CLI.run(
      ["alfa-wlan", "set-channel", "--channel", "5:36"],
      transport: transport
    )
    try CLI.run(["alfa-wlan", "monitor-off"], transport: transport)
    try CLI.run(["alfa-wlan", "station-disconnect"], transport: transport)

    precondition(
      transport.calls.map(\.selector)
        == [0, 1, 2, 1, 2, 3, 4, 16, 17, 19, 18, 31]
    )
    let initialize = [UInt8](transport.calls[7].input)
    precondition(initialize.count == 36)
    precondition(initialize[4...5] == [68, 69])
    precondition(initialize[8...13] == [2, 17, 34, 51, 68, 85])
    precondition(initialize.readCLI(UInt16.self, at: 16) == 6)
    precondition(initialize.readCLI(UInt16.self, at: 18) == 3)
    precondition(initialize[25] == 1)
    precondition(initialize[33] == 1)

    let setChannel = [UInt8](transport.calls[9].input)
    precondition(setChannel[4] == AlfaRadioBand.band5GHz.rawValue)
    precondition(setChannel.readCLI(UInt16.self, at: 6) == 36)
  }

  private static func testFirmwareAdopt() throws {
    let transport = StubCLITransport()
    precondition(AlfaWlanCLI.recognizes(["alfa-wlan", "firmware-adopt"]))
    try CLI.run(["alfa-wlan", "firmware-adopt"], transport: transport)
    precondition(transport.calls.map(\.selector) == [5, 4])
    precondition(transport.calls[0].input.isEmpty)
    precondition(transport.calls[0].outputSize == 0)
  }

  private static func testUnsafeFirmwareLoadIsRejected() throws {
    let transport = StubCLITransport(diagnosticSafe: false)
    let directory = try makeTemporaryDirectory()
    defer { try? FileManager.default.removeItem(at: directory) }
    let patch = directory.appendingPathComponent("patch.bin")
    let ram = directory.appendingPathComponent("ram.bin")
    try Data([1]).write(to: patch)
    try Data([2]).write(to: ram)

    do {
      try CLI.run(
        [
          "alfa-wlan",
          "firmware-load",
          "--patch",
          patch.path,
          "--ram",
          ram.path,
        ],
        transport: transport
      )
      assertionFailure("Expected firmware diagnostic safety failure")
    } catch {
      precondition(transport.calls.map(\.selector) == [0])
    }
  }

  private static func testStatusChannelsAndScan() throws {
    let transport = StubCLITransport()
    try CLI.run(["alfa-wlan", "status"], transport: transport)
    try CLI.run(
      ["alfa-wlan", "channels", "--json"],
      transport: transport
    )
    try CLI.run(
      [
        "alfa-wlan",
        "scan",
        "--channels",
        "2:1,5:36",
        "--dwell-ms",
        "1",
        "--json",
      ],
      transport: transport
    )

    precondition(
      transport.calls.map(\.selector)
        == [4, 20, 23, 25, 38, 26, 22, 19, 19, 22]
    )
    precondition(
      [UInt8](transport.calls[7].input)
        .readCLI(UInt16.self, at: 6) == 1
    )
    precondition(
      [UInt8](transport.calls[8].input)
        .readCLI(UInt16.self, at: 6) == 36
    )
  }

  private static func testStationCapabilities() throws {
    let transport = StubCLITransport()
    precondition(
      AlfaWlanCLI.recognizes([
        "alfa-wlan",
        "station-capabilities",
        "--json",
      ])
    )
    try CLI.run(
      ["alfa-wlan", "station-capabilities", "--json"],
      transport: transport
    )
    precondition(transport.calls.map(\.selector) == [28])
    precondition(transport.calls[0].input.isEmpty)
    precondition(
      transport.calls[0].outputSize
        == AlfaStationClient.capabilitiesWireSize
    )

    try CLI.run(
      ["alfa-wlan", "station-status", "--json"],
      transport: transport
    )
    precondition(transport.calls.map(\.selector) == [28, 30])
    precondition(
      transport.calls[1].outputSize
        == AlfaStationClient.connectionStatusWireSize
    )
  }

  private static func testCaptureFiles() throws {
    let directory = try makeTemporaryDirectory()
    defer { try? FileManager.default.removeItem(at: directory) }

    let pcapTransport = StubCLITransport()
    let pcap = directory.appendingPathComponent("capture.pcap")
    try CLI.run(
      [
        "alfa-wlan",
        "capture",
        "--output",
        pcap.path,
        "--format",
        "pcap",
        "--count",
        "1",
      ],
      transport: pcapTransport
    )
    let pcapBytes = [UInt8](try Data(contentsOf: pcap))
    precondition(pcapTransport.calls.map(\.selector) == [21])
    precondition(pcapBytes.count == 48)
    precondition(pcapBytes.readCLI(UInt32.self, at: 0) == 0xa1b2_c3d4)
    precondition(pcapBytes.readCLI(UInt32.self, at: 32) == 8)
    precondition(pcapBytes[40...47] == [0, 0, 8, 0, 0, 0, 0, 0])

    let pcapngTransport = StubCLITransport()
    let pcapng = directory.appendingPathComponent("capture.pcapng")
    try CLI.run(
      [
        "alfa-wlan",
        "capture",
        "--output",
        pcapng.path,
        "--count",
        "1",
      ],
      transport: pcapngTransport
    )
    let pcapngBytes = [UInt8](try Data(contentsOf: pcapng))
    precondition(pcapngTransport.calls.map(\.selector) == [21])
    precondition(
      pcapngBytes.readCLI(UInt32.self, at: 0) == 0x0a0d_0d0a
    )
    precondition(pcapngBytes.containsSubsequence([0, 0, 8, 0, 0, 0, 0, 0]))
  }

  private static func testAuthorizedInjection() throws {
    let directory = try makeTemporaryDirectory()
    defer { try? FileManager.default.removeItem(at: directory) }
    let frameURL = directory.appendingPathComponent("frame.bin")
    var frame = Data(repeating: 0, count: 24)
    frame[0] = 0x40
    try frame.write(to: frameURL)

    let transport = StubCLITransport()
    try CLI.run(
      [
        "alfa-wlan",
        "inject",
        "--file",
        frameURL.path,
        "--channel",
        "2:6",
        "--mode",
        "cck",
        "--rate",
        "0",
        "--pid",
        "7",
        "--retry",
        "3",
        "--ack",
        "--protect",
        "--wait-status-ms",
        "50",
        "--authorized",
      ],
      transport: transport
    )

    precondition(transport.calls.map(\.selector) == [27, 24, 27])
    let request = [UInt8](transport.calls[1].input)
    precondition(request.readCLI(UInt32.self, at: 0) == 1)
    precondition(request.readCLI(UInt16.self, at: 4) == 6)
    precondition(request[6] == AlfaRadioBand.band2GHz.rawValue)
    precondition(request[7] == AlfaTxPhyMode.cck.rawValue)
    precondition(request[12] == 3)
    precondition(request[13] == 7)
    precondition(request[15] == 0x27)
    precondition(request.readCLI(UInt16.self, at: 16) == 24)
    precondition(Data(request[24...]) == frame)

    let unauthorizedTransport = StubCLITransport()
    do {
      try CLI.run(
        [
          "alfa-wlan",
          "inject",
          "--file",
          frameURL.path,
          "--channel",
          "2:6",
          "--mode",
          "cck",
          "--rate",
          "0",
        ],
        transport: unauthorizedTransport
      )
      assertionFailure("Expected injection authorization failure")
    } catch {
      precondition(unauthorizedTransport.calls.isEmpty)
    }
  }

  private static func makeTemporaryDirectory() throws -> URL {
    let directory = FileManager.default.temporaryDirectory
      .appendingPathComponent(UUID().uuidString, isDirectory: true)
    try FileManager.default.createDirectory(
      at: directory,
      withIntermediateDirectories: false
    )
    return directory
  }
}

extension Array where Element: Equatable {
  fileprivate func containsSubsequence(_ subsequence: [Element]) -> Bool {
    guard !subsequence.isEmpty, subsequence.count <= count else {
      return false
    }
    for start in 0...(count - subsequence.count) {
      if Array(self[start..<(start + subsequence.count)]) == subsequence {
        return true
      }
    }
    return false
  }
}
