import Foundation

private func writeUInt32(_ value: UInt32, at offset: Int, in bytes: inout [UInt8]) {
  bytes[offset] = UInt8(truncatingIfNeeded: value)
  bytes[offset + 1] = UInt8(truncatingIfNeeded: value >> 8)
  bytes[offset + 2] = UInt8(truncatingIfNeeded: value >> 16)
  bytes[offset + 3] = UInt8(truncatingIfNeeded: value >> 24)
}

private func validWireSnapshot() -> Data {
  var bytes = [UInt8](repeating: 0, count: DiagnosticSnapshotDecoder.wireSize)
  writeUInt32(1, at: 0, in: &bytes)
  writeUInt32(64, at: 4, in: &bytes)
  writeUInt32(0x7921, at: 8, in: &bytes)
  writeUInt32(0x10, at: 12, in: &bytes)
  writeUInt32(0x03, at: 16, in: &bytes)
  writeUInt32(0x40, at: 20, in: &bytes)
  writeUInt32(0x00c0_0000, at: 24, in: &bytes)
  writeUInt32(0x02, at: 28, in: &bytes)
  writeUInt32(DiagnosticReadiness.configured.rawValue, at: 32, in: &bytes)
  writeUInt32(
    DiagnosticFlags.chipIdentifierValid.rawValue
      | DiagnosticFlags.registerValuesValid.rawValue,
    at: 36,
    in: &bytes
  )
  return Data(bytes)
}

private func expectError(
  _ expected: DiagnosticSnapshotDecodingError,
  data: Data
) {
  do {
    _ = try DiagnosticSnapshotDecoder.decode(data)
    assertionFailure("Expected decoding to fail")
  } catch let error as DiagnosticSnapshotDecodingError {
    precondition(error == expected)
  } catch {
    assertionFailure("Unexpected error: \(error)")
  }
}

@main
private enum DiagnosticSnapshotDecoderTests {
  static func main() throws {
    let snapshot = try DiagnosticSnapshotDecoder.decode(validWireSnapshot())
    precondition(snapshot.chipIdentifier == 0x7921)
    precondition(snapshot.hardwareRevision == 0x10)
    precondition(snapshot.dmaGlobalConfiguration == 0x03)
    precondition(snapshot.dmaHostConfiguration == 0x40)
    precondition(snapshot.udmaWirelessConfiguration == 0x00c0_0000)
    precondition(snapshot.dmaDummyControl == 0x02)
    precondition(snapshot.readiness == .configured)
    precondition(snapshot.flags.contains(.chipIdentifierValid))
    precondition(snapshot.flags.contains(.registerValuesValid))

    expectError(.invalidLength(63), data: Data(repeating: 0, count: 63))

    var bytes = [UInt8](validWireSnapshot())
    writeUInt32(2, at: 0, in: &bytes)
    expectError(.unsupportedVersion(2), data: Data(bytes))

    bytes = [UInt8](validWireSnapshot())
    writeUInt32(60, at: 4, in: &bytes)
    expectError(.invalidDeclaredSize(60), data: Data(bytes))

    bytes = [UInt8](validWireSnapshot())
    writeUInt32(5, at: 32, in: &bytes)
    expectError(.invalidReadiness(5), data: Data(bytes))

    bytes = [UInt8](validWireSnapshot())
    writeUInt32(1 << 12, at: 36, in: &bytes)
    expectError(.unknownFlags(1 << 12), data: Data(bytes))

    bytes = [UInt8](validWireSnapshot())
    writeUInt32(7, at: 52, in: &bytes)
    expectError(.nonzeroReservedField(index: 3, value: 7), data: Data(bytes))
  }
}
