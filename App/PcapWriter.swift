import Foundation

enum AlfaPcapError: Error, Equatable {
  case invalidSnapLength(UInt32)
  case packetTooLarge(Int)
  case invalidOriginalLength(UInt32)
  case timestampOutOfRange(UInt64)
}

enum AlfaPcapWriter {
  static let radiotapLinkType: UInt32 = 127
  static let defaultSnapLength: UInt32 = 65_535

  static func header(
    snapLength: UInt32 = defaultSnapLength
  ) throws -> Data {
    guard snapLength != 0 else {
      throw AlfaPcapError.invalidSnapLength(snapLength)
    }
    var output = Data()
    output.appendLittleEndianPcap(UInt32(0xa1b2_c3d4))
    output.appendLittleEndianPcap(UInt16(2))
    output.appendLittleEndianPcap(UInt16(4))
    output.appendLittleEndianPcap(UInt32(0))
    output.appendLittleEndianPcap(UInt32(0))
    output.appendLittleEndianPcap(snapLength)
    output.appendLittleEndianPcap(radiotapLinkType)
    return output
  }

  static func packet(
    _ packet: Data,
    timestampMicroseconds: UInt64,
    originalLength: UInt32? = nil
  ) throws -> Data {
    guard packet.count <= Int(UInt32.max) else {
      throw AlfaPcapError.packetTooLarge(packet.count)
    }
    let seconds = timestampMicroseconds / 1_000_000
    guard seconds <= UInt64(UInt32.max) else {
      throw AlfaPcapError.timestampOutOfRange(timestampMicroseconds)
    }
    let capturedLength = UInt32(packet.count)
    let wireLength = originalLength ?? capturedLength
    guard wireLength >= capturedLength else {
      throw AlfaPcapError.invalidOriginalLength(wireLength)
    }

    var output = Data()
    output.appendLittleEndianPcap(UInt32(seconds))
    output.appendLittleEndianPcap(
      UInt32(timestampMicroseconds % 1_000_000)
    )
    output.appendLittleEndianPcap(capturedLength)
    output.appendLittleEndianPcap(wireLength)
    output.append(packet)
    return output
  }
}

extension Data {
  fileprivate mutating func appendLittleEndianPcap<T: FixedWidthInteger>(_ value: T) {
    var littleEndian = value.littleEndian
    Swift.withUnsafeBytes(of: &littleEndian) { append(contentsOf: $0) }
  }
}
