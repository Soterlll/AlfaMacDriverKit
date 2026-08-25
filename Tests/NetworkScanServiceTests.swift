import Foundation
import IOKit

private enum StubScanError: Error {
  case snapshotFailed
}

private let testRegulatoryProfile = AlfaRegulatoryProfile(
  countryCode: "DE",
  channels: [
    AlfaRadioChannel(number: 1, band: .band2GHz),
    AlfaRadioChannel(number: 6, band: .band2GHz),
    AlfaRadioChannel(number: 36, band: .band5GHz),
  ],
  initialChannel: AlfaRadioChannel(number: 6, band: .band2GHz)
)

private final class StubScanTransport: AlfaFirmwareControlTransport,
  @unchecked Sendable
{
  struct Call {
    let selector: UInt32
    let input: Data
  }

  private let lock = NSLock()
  private var storedCalls: [Call] = []
  private var snapshotCount = 0
  private var radioState: AlfaRadioState
  private var firmwareState: AlfaFirmwareStagingState
  private let runningFirmwareAvailable: Bool
  private let failOnCurrentSnapshot: Bool

  init(
    initialRadioState: AlfaRadioState = .radioReady,
    initialFirmwareState: AlfaFirmwareStagingState = .initialized,
    runningFirmwareAvailable: Bool = false,
    failOnCurrentSnapshot: Bool = false
  ) {
    radioState = initialRadioState
    firmwareState = initialFirmwareState
    self.runningFirmwareAvailable = runningFirmwareAvailable
    self.failOnCurrentSnapshot = failOnCurrentSnapshot
  }

  var calls: [Call] {
    lock.lock()
    defer { lock.unlock() }
    return storedCalls
  }

  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    lock.lock()
    storedCalls.append(Call(selector: selector, input: input))
    if selector == 22 {
      snapshotCount += 1
    }
    let currentSnapshotCount = snapshotCount
    lock.unlock()

    switch selector {
    case 1, 2:
      return Data()
    case 3:
      lock.lock()
      firmwareState = .initialized
      lock.unlock()
      return Data()
    case 4:
      return firmwareStatus()
    case 5:
      guard runningFirmwareAvailable else {
        throw IOKitFirmwareControlTransportError.requestFailed(
          kIOReturnNotPermitted
        )
      }
      lock.lock()
      firmwareState = .initialized
      lock.unlock()
      return Data()
    case 16:
      lock.lock()
      radioState = .radioReady
      lock.unlock()
      return Data()
    case 20:
      return radioStatus()
    case 26:
      return channelPermissions()
    case 22:
      if failOnCurrentSnapshot && currentSnapshotCount == 2 {
        throw StubScanError.snapshotFailed
      }
      return currentSnapshotCount == 1
        ? emptySnapshot(outputSize: outputSize)
        : currentSnapshot(outputSize: outputSize)
    case 23:
      return captureStatistics(outputSize: outputSize)
    default:
      return Data()
    }
  }

  private func radioStatus() -> Data {
    lock.lock()
    let state = radioState
    lock.unlock()

    var bytes = [UInt8](repeating: 0, count: 16)
    bytes.writeUInt32(1, at: 0)
    bytes.writeUInt32(state.rawValue, at: 4)
    bytes.writeUInt16(6, at: 8)
    bytes[10] = AlfaRadioBand.band2GHz.rawValue
    return Data(bytes)
  }

  private func firmwareStatus() -> Data {
    lock.lock()
    let state = firmwareState
    lock.unlock()

    var bytes = [UInt8](repeating: 0, count: 48)
    bytes.writeUInt32(1, at: 0)
    bytes.writeUInt32(state.rawValue, at: 4)
    bytes.writeUInt32(AlfaFirmwareInitializationPhase.complete.rawValue, at: 40)
    return Data(bytes)
  }

  private func channelPermissions() -> Data {
    var bytes = [UInt8](repeating: 0, count: 8 + 128 * 4)
    bytes.writeUInt32(1, at: 0)
    bytes.writeUInt16(3, at: 4)
    bytes[8] = AlfaRadioBand.band2GHz.rawValue
    bytes.writeUInt16(1, at: 10)
    bytes[12] = AlfaRadioBand.band2GHz.rawValue
    bytes.writeUInt16(6, at: 14)
    bytes[16] = AlfaRadioBand.band5GHz.rawValue
    bytes.writeUInt16(36, at: 18)
    return Data(bytes)
  }

  private func emptySnapshot(outputSize: Int) -> Data {
    var bytes = [UInt8](repeating: 0, count: outputSize)
    bytes.writeUInt32(1, at: 0)
    bytes.writeUInt32(80, at: 8)
    return Data(bytes)
  }

  private func currentSnapshot(outputSize: Int) -> Data {
    var bytes = [UInt8](repeating: 0, count: outputSize)
    bytes.writeUInt32(1, at: 0)
    bytes.writeUInt32(1, at: 4)
    bytes.writeUInt32(80, at: 8)
    let offset = 16
    bytes[offset...(offset + 3)] = Array("Lab1".utf8)[...]
    bytes[offset + 32] = 4
    bytes[offset + 33] = AlfaNetworkSecurity.wpa2Personal.rawValue
    bytes[offset + 34] = AlfaRadioBand.band2GHz.rawValue
    bytes[(offset + 36)...(offset + 41)] = [0, 1, 2, 3, 4, 5]
    bytes[offset + 42] = UInt8(bitPattern: -47)
    bytes.writeUInt16(6, at: offset + 44)
    bytes.writeUInt16(100, at: offset + 46)
    bytes.writeUInt64(1, at: offset + 52)
    bytes.writeUInt64(1, at: offset + 60)
    return Data(bytes)
  }

  private func captureStatistics(outputSize: Int) -> Data {
    var bytes = [UInt8](repeating: 0, count: outputSize)
    bytes.writeUInt32(1, at: 0)
    bytes.writeUInt32(15, at: 4)
    bytes.writeUInt64(1, at: 8)
    return Data(bytes)
  }
}

private actor ProgressRecorder {
  private var storedValues: [AlfaNetworkScanProgress] = []

  func append(_ value: AlfaNetworkScanProgress) {
    storedValues.append(value)
  }

  var values: [AlfaNetworkScanProgress] {
    storedValues
  }
}

extension Array where Element == UInt8 {
  fileprivate mutating func writeUInt16(_ value: UInt16, at offset: Int) {
    self[offset] = UInt8(truncatingIfNeeded: value)
    self[offset + 1] = UInt8(truncatingIfNeeded: value >> 8)
  }

  fileprivate mutating func writeUInt32(_ value: UInt32, at offset: Int) {
    for index in 0..<4 {
      self[offset + index] = UInt8(truncatingIfNeeded: value >> (index * 8))
    }
  }

  fileprivate mutating func writeUInt64(_ value: UInt64, at offset: Int) {
    for index in 0..<8 {
      self[offset + index] = UInt8(truncatingIfNeeded: value >> (index * 8))
    }
  }
}

private func setChannelNumber(from call: StubScanTransport.Call) -> UInt16 {
  let bytes = [UInt8](call.input)
  return UInt16(bytes[6]) | UInt16(bytes[7]) << 8
}

private func setChannelBand(from call: StubScanTransport.Call) -> AlfaRadioBand? {
  let bytes = [UInt8](call.input)
  return AlfaRadioBand(rawValue: bytes[4])
}

@main
private enum NetworkScanServiceTests {
  static func main() async throws {
    try await testSuccessfulScanRestoresRadio()
    try await testScanBootstrapsFirmwareAndRadioFromIdle()
    try await testScanAdoptsRunningFirmwareAfterDriverRestart()
    await testFailedScanRestoresRadio()
  }

  private static func testSuccessfulScanRestoresRadio() async throws {
    let transport = StubScanTransport()
    let recorder = ProgressRecorder()
    let service = AlfaNetworkScanService(
      transport: transport,
      dwellNanoseconds: 0,
      regulatoryProfile: { testRegulatoryProfile }
    )

    let result = try await service.scan { progress in
      await recorder.append(progress)
    }

    precondition(result.networks.count == 1)
    precondition(result.networks[0].ssid == Data("Lab1".utf8))
    precondition(result.scannedChannels.map(\.number) == [1, 6, 36])
    precondition(
      result.scannedChannels.map(\.band) == [
        .band2GHz, .band2GHz, .band5GHz,
      ]
    )
    precondition(result.statistics?.transfers == 1)

    let calls = transport.calls
    precondition(
      calls.map(\.selector)
        == [20, 26, 22, 17, 19, 19, 19, 22, 23, 19, 18]
    )
    let channelCalls = calls.filter { $0.selector == 19 }
    precondition(channelCalls.map(setChannelNumber) == [1, 6, 36, 6])
    precondition(
      channelCalls.map(setChannelBand) == [
        .band2GHz, .band2GHz, .band5GHz, .band2GHz,
      ]
    )

    let progress = await recorder.values
    precondition(progress.map(\.completedChannels) == [0, 1, 2, 3])
    precondition(progress.map(\.currentChannel.number) == [1, 6, 36, 6])
  }

  private static func testScanBootstrapsFirmwareAndRadioFromIdle()
    async throws
  {
    let transport = StubScanTransport(
      initialRadioState: .idle,
      initialFirmwareState: .empty
    )
    let service = AlfaNetworkScanService(
      transport: transport,
      dwellNanoseconds: 0,
      regulatoryProfile: { testRegulatoryProfile },
      firmwareImages: {
        (romPatch: Data([0x01, 0x02]), wmRam: Data([0x03]))
      }
    )

    _ = try await service.scan { _ in }

    let selectors = transport.calls.map(\.selector)
    precondition(
      Array(selectors.prefix(11))
        == [20, 4, 5, 1, 2, 1, 2, 3, 4, 16, 20]
    )
    precondition(selectors.filter { $0 == 16 }.count == 1)
    precondition(selectors.contains(17))

    guard let initializeCall = transport.calls.first(where: { $0.selector == 16 })
    else {
      preconditionFailure("Expected a radio initialize request")
    }
    let initializeBytes = [UInt8](initializeCall.input)
    let channelCount =
      UInt16(initializeBytes[18]) | UInt16(initializeBytes[19]) << 8
    precondition(channelCount == 3)
    precondition(Array(initializeBytes[4...5]) == Array("DE".utf8))
    let channelEntries = (0..<Int(channelCount)).map { index in
      let offset = 24 + index * 4
      return (
        band: AlfaRadioBand(rawValue: initializeBytes[offset]),
        flags: initializeBytes[offset + 1],
        number: UInt16(initializeBytes[offset + 2])
          | UInt16(initializeBytes[offset + 3]) << 8
      )
    }
    precondition(
      channelEntries.contains {
        $0.band == .band5GHz && $0.number == 36
      }
    )
    precondition(channelEntries.map(\.number) == [1, 6, 36])
    precondition(
      channelEntries.map(\.band) == [
        .band2GHz, .band2GHz, .band5GHz,
      ]
    )
    precondition(channelEntries.allSatisfy { $0.flags == 0 })
  }

  private static func testScanAdoptsRunningFirmwareAfterDriverRestart()
    async throws
  {
    let transport = StubScanTransport(
      initialRadioState: .idle,
      initialFirmwareState: .empty,
      runningFirmwareAvailable: true
    )
    let service = AlfaNetworkScanService(
      transport: transport,
      dwellNanoseconds: 0,
      regulatoryProfile: { testRegulatoryProfile },
      firmwareImages: {
        preconditionFailure("Firmware images must not load after adoption")
      }
    )

    _ = try await service.scan { _ in }

    let selectors = transport.calls.map(\.selector)
    precondition(
      Array(selectors.prefix(7)) == [20, 4, 5, 4, 16, 20, 26]
    )
    precondition(!selectors.contains(1))
    precondition(!selectors.contains(2))
    precondition(!selectors.contains(3))
  }

  private static func testFailedScanRestoresRadio() async {
    let transport = StubScanTransport(failOnCurrentSnapshot: true)
    let service = AlfaNetworkScanService(
      transport: transport,
      dwellNanoseconds: 0,
      regulatoryProfile: { testRegulatoryProfile }
    )

    do {
      _ = try await service.scan { _ in }
      assertionFailure("Expected the scan snapshot to fail")
    } catch StubScanError.snapshotFailed {
    } catch {
      assertionFailure("Unexpected error: \(error)")
    }

    let calls = transport.calls
    precondition(calls.suffix(2).map(\.selector) == [19, 18])
    precondition(setChannelNumber(from: calls[calls.count - 2]) == 6)
  }
}
