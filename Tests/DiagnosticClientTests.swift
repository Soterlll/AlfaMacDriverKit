import Foundation

private enum StubError: Error, Equatable {
  case failed
}

private final class StubTransport: DiagnosticSnapshotTransport {
  var result: Result<Data, Error>
  private(set) var callCount = 0

  init(result: Result<Data, Error>) {
    self.result = result
  }

  func fetchSnapshotData() throws -> Data {
    callCount += 1
    return try result.get()
  }
}

private func writeUInt32(_ value: UInt32, at offset: Int, in bytes: inout [UInt8]) {
  bytes[offset] = UInt8(truncatingIfNeeded: value)
  bytes[offset + 1] = UInt8(truncatingIfNeeded: value >> 8)
  bytes[offset + 2] = UInt8(truncatingIfNeeded: value >> 16)
  bytes[offset + 3] = UInt8(truncatingIfNeeded: value >> 24)
}

private func validData() -> Data {
  var bytes = [UInt8](repeating: 0, count: DiagnosticSnapshotDecoder.wireSize)
  writeUInt32(1, at: 0, in: &bytes)
  writeUInt32(64, at: 4, in: &bytes)
  writeUInt32(0x7961, at: 8, in: &bytes)
  writeUInt32(DiagnosticReadiness.quiescent.rawValue, at: 32, in: &bytes)
  writeUInt32(DiagnosticFlags.safeForDmaConfiguration.rawValue, at: 36, in: &bytes)
  return Data(bytes)
}

@main
private enum DiagnosticClientTests {
  static func main() throws {
    let successfulTransport = StubTransport(result: .success(validData()))
    let snapshot = try DiagnosticClient(transport: successfulTransport).collectSnapshot()
    precondition(successfulTransport.callCount == 1)
    precondition(snapshot.chipIdentifier == 0x7961)
    precondition(snapshot.readiness == .quiescent)
    precondition(snapshot.flags == .safeForDmaConfiguration)

    let malformedTransport = StubTransport(result: .success(Data(repeating: 0, count: 8)))
    do {
      _ = try DiagnosticClient(transport: malformedTransport).collectSnapshot()
      assertionFailure("Expected decoder failure")
    } catch let error as DiagnosticSnapshotDecodingError {
      precondition(error == .invalidLength(8))
    }
    precondition(malformedTransport.callCount == 1)

    let failingTransport = StubTransport(result: .failure(StubError.failed))
    do {
      _ = try DiagnosticClient(transport: failingTransport).collectSnapshot()
      assertionFailure("Expected transport failure")
    } catch let error as StubError {
      precondition(error == .failed)
    }
    precondition(failingTransport.callCount == 1)
  }
}
