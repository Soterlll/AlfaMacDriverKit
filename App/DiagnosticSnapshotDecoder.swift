import Foundation

enum DiagnosticReadiness: UInt32, Equatable {
  case invalid = 0
  case quiescent = 1
  case active = 2
  case partiallyConfigured = 3
  case configured = 4
}

struct DiagnosticFlags: OptionSet, Equatable {
  let rawValue: UInt32

  static let chipIdentifierValid = Self(rawValue: 1 << 0)
  static let hardwareRevisionValid = Self(rawValue: 1 << 1)
  static let registerValuesValid = Self(rawValue: 1 << 2)
  static let txDmaEnabled = Self(rawValue: 1 << 3)
  static let rxDmaEnabled = Self(rawValue: 1 << 4)
  static let txDmaBusy = Self(rawValue: 1 << 5)
  static let rxDmaBusy = Self(rawValue: 1 << 6)
  static let eventRouteEnabled = Self(rawValue: 1 << 7)
  static let udmaTxEnabled = Self(rawValue: 1 << 8)
  static let udmaRxEnabled = Self(rawValue: 1 << 9)
  static let reinitializationRequested = Self(rawValue: 1 << 10)
  static let safeForDmaConfiguration = Self(rawValue: 1 << 11)

  static let knownMask: UInt32 = (1 << 12) - 1
}

struct DiagnosticSnapshot: Equatable {
  let chipIdentifier: UInt32
  let hardwareRevision: UInt32
  let dmaGlobalConfiguration: UInt32
  let dmaHostConfiguration: UInt32
  let udmaWirelessConfiguration: UInt32
  let dmaDummyControl: UInt32
  let readiness: DiagnosticReadiness
  let flags: DiagnosticFlags
}

enum DiagnosticSnapshotDecodingError: Error, Equatable {
  case invalidLength(Int)
  case unsupportedVersion(UInt32)
  case invalidDeclaredSize(UInt32)
  case invalidReadiness(UInt32)
  case unknownFlags(UInt32)
  case nonzeroReservedField(index: Int, value: UInt32)
}

enum DiagnosticSnapshotDecoder {
  static let wireVersion: UInt32 = 1
  static let wireSize = 64

  static func decode(_ data: Data) throws -> DiagnosticSnapshot {
    guard data.count == wireSize else {
      throw DiagnosticSnapshotDecodingError.invalidLength(data.count)
    }

    let bytes = [UInt8](data)
    let version = readUInt32(bytes, at: 0)
    guard version == wireVersion else {
      throw DiagnosticSnapshotDecodingError.unsupportedVersion(version)
    }

    let declaredSize = readUInt32(bytes, at: 4)
    guard declaredSize == UInt32(wireSize) else {
      throw DiagnosticSnapshotDecodingError.invalidDeclaredSize(declaredSize)
    }

    let readinessValue = readUInt32(bytes, at: 32)
    guard let readiness = DiagnosticReadiness(rawValue: readinessValue) else {
      throw DiagnosticSnapshotDecodingError.invalidReadiness(readinessValue)
    }

    let flagsValue = readUInt32(bytes, at: 36)
    let unknownFlags = flagsValue & ~DiagnosticFlags.knownMask
    guard unknownFlags == 0 else {
      throw DiagnosticSnapshotDecodingError.unknownFlags(unknownFlags)
    }

    for index in 0..<6 {
      let value = readUInt32(bytes, at: 40 + index * 4)
      guard value == 0 else {
        throw DiagnosticSnapshotDecodingError.nonzeroReservedField(index: index, value: value)
      }
    }

    return DiagnosticSnapshot(
      chipIdentifier: readUInt32(bytes, at: 8),
      hardwareRevision: readUInt32(bytes, at: 12),
      dmaGlobalConfiguration: readUInt32(bytes, at: 16),
      dmaHostConfiguration: readUInt32(bytes, at: 20),
      udmaWirelessConfiguration: readUInt32(bytes, at: 24),
      dmaDummyControl: readUInt32(bytes, at: 28),
      readiness: readiness,
      flags: DiagnosticFlags(rawValue: flagsValue)
    )
  }

  private static func readUInt32(_ bytes: [UInt8], at offset: Int) -> UInt32 {
    UInt32(bytes[offset])
      | (UInt32(bytes[offset + 1]) << 8)
      | (UInt32(bytes[offset + 2]) << 16)
      | (UInt32(bytes[offset + 3]) << 24)
  }
}
