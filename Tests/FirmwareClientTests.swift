import Foundation

private final class StubFirmwareTransport: AlfaFirmwareControlTransport {
  struct Call {
    let selector: UInt32
    let input: Data
    let outputSize: Int
  }

  private(set) var calls: [Call] = []

  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    calls.append(Call(selector: selector, input: input, outputSize: outputSize))
    if selector == 4 {
      var status = Data()
      status.appendInteger(UInt32(1))
      status.appendInteger(UInt32(AlfaFirmwareStagingState.initialized.rawValue))
      status.appendInteger(UInt64(5000))
      status.appendInteger(UInt64(5000))
      status.appendInteger(UInt64(3))
      status.appendInteger(UInt64(3))
      status.appendInteger(UInt64(0))
      return status
    }
    return Data()
  }
}

private final class InvalidStatusTransport: AlfaFirmwareControlTransport {
  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    Data(repeating: 0, count: 8)
  }
}

extension Data {
  fileprivate mutating func appendInteger<T: FixedWidthInteger>(_ value: T) {
    var littleEndian = value.littleEndian
    Swift.withUnsafeBytes(of: &littleEndian) { append(contentsOf: $0) }
  }
}

@main
private enum FirmwareClientTests {
  static func main() throws {
    let transport = StubFirmwareTransport()
    let client = AlfaFirmwareClient(transport: transport)
    let patch = Data((0..<5000).map { UInt8(truncatingIfNeeded: $0) })
    let ram = Data([1, 2, 3])
    try client.load(romPatch: patch, wmRam: ram)

    precondition(transport.calls.map(\.selector) == [1, 2, 2, 1, 2, 3, 4])
    precondition(transport.calls[0].input.count == 16)
    precondition(transport.calls[1].input.count == 4096)
    precondition(transport.calls[2].input.count == 16 + 920)
    precondition(transport.calls[3].input.count == 16)
    precondition(transport.calls[4].input.count == 19)
    precondition(
      transport.calls
        .filter { $0.selector == 2 }
        .allSatisfy { $0.input.count <= AlfaFirmwareClient.maximumInBandInputSize }
    )
    precondition(transport.calls.last?.outputSize == 48)

    let adoptTransport = StubFirmwareTransport()
    try AlfaFirmwareClient(transport: adoptTransport).adoptRunningFirmware()
    precondition(adoptTransport.calls.map(\.selector) == [5, 4])
    precondition(adoptTransport.calls[0].input.isEmpty)
    precondition(adoptTransport.calls[0].outputSize == 0)

    let status = try client.status()
    precondition(status.state == .initialized)
    precondition(status.expectedPatchBytes == 5000)
    precondition(status.receivedRamBytes == 3)

    do {
      try AlfaFirmwareClient(transport: transport).load(
        romPatch: Data(),
        wmRam: ram
      )
      assertionFailure("Expected invalid firmware size")
    } catch let error as AlfaFirmwareClientError {
      precondition(error == .invalidFirmwareSize(0))
    }

    do {
      _ = try AlfaFirmwareClient(transport: InvalidStatusTransport()).status()
      assertionFailure("Expected invalid status size")
    } catch let error as AlfaFirmwareClientError {
      precondition(error == .invalidStatusLength(8))
    }

    precondition(
      IOKitFirmwareControlTransport.invalidatesConnection(
        MACH_SEND_INVALID_DEST
      )
    )
    precondition(
      IOKitFirmwareControlTransport.invalidatesConnection(kIOReturnNoDevice)
    )
    precondition(
      !IOKitFirmwareControlTransport.invalidatesConnection(kIOReturnTimeout)
    )
  }
}
