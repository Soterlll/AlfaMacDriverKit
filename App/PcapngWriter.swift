import Foundation

enum AlfaPcapngError: Error, Equatable {
  case invalidSnapLength(UInt32)
  case interfaceNameTooLong(Int)
  case packetTooLarge(Int)
  case invalidOriginalLength(UInt32)
}

enum AlfaPcapngWriter {
  static let radiotapLinkType: UInt16 = 127
  static let defaultSnapLength: UInt32 = 65_535

  static func header(
    interfaceName: String = "wlan1",
    snapLength: UInt32 = defaultSnapLength
  ) throws -> Data {
    guard snapLength != 0 else {
      throw AlfaPcapngError.invalidSnapLength(snapLength)
    }
    let name = Data(interfaceName.utf8)
    guard name.count <= Int(UInt16.max) else {
      throw AlfaPcapngError.interfaceNameTooLong(name.count)
    }

    var section = Data()
    section.appendLittleEndianPcapng(UInt32(0x1a2b_3c4d))
    section.appendLittleEndianPcapng(UInt16(1))
    section.appendLittleEndianPcapng(UInt16(0))
    section.appendLittleEndianPcapng(UInt64.max)

    var interface = Data()
    interface.appendLittleEndianPcapng(radiotapLinkType)
    interface.appendLittleEndianPcapng(UInt16(0))
    interface.appendLittleEndianPcapng(snapLength)
    interface.appendOptionPcapng(code: 2, value: name)
    interface.appendOptionPcapng(code: 9, value: Data([6]))
    interface.appendLittleEndianPcapng(UInt16(0))
    interface.appendLittleEndianPcapng(UInt16(0))

    var output = block(type: 0x0a0d_0d0a, body: section)
    output.append(block(type: 1, body: interface))
    return output
  }

  static func enhancedPacket(
    _ packet: Data,
    timestampMicroseconds: UInt64,
    originalLength: UInt32? = nil,
    interfaceIdentifier: UInt32 = 0
  ) throws -> Data {
    guard packet.count <= Int(UInt32.max) else {
      throw AlfaPcapngError.packetTooLarge(packet.count)
    }
    let capturedLength = UInt32(packet.count)
    let wireLength = originalLength ?? capturedLength
    guard wireLength >= capturedLength else {
      throw AlfaPcapngError.invalidOriginalLength(wireLength)
    }

    var body = Data()
    body.appendLittleEndianPcapng(interfaceIdentifier)
    body.appendLittleEndianPcapng(UInt32(timestampMicroseconds >> 32))
    body.appendLittleEndianPcapng(UInt32(truncatingIfNeeded: timestampMicroseconds))
    body.appendLittleEndianPcapng(capturedLength)
    body.appendLittleEndianPcapng(wireLength)
    body.append(packet)
    body.padPcapng()
    return block(type: 6, body: body)
  }

  private static func block(type: UInt32, body: Data) -> Data {
    var output = Data()
    output.appendLittleEndianPcapng(type)
    output.appendLittleEndianPcapng(UInt32(0))
    output.append(body)
    output.padPcapng()
    output.appendLittleEndianPcapng(UInt32(0))
    let length = UInt32(output.count)
    output.replaceLittleEndianPcapng(length, at: 4)
    output.replaceLittleEndianPcapng(length, at: output.count - 4)
    return output
  }
}

extension Data {
  fileprivate mutating func appendLittleEndianPcapng<T: FixedWidthInteger>(_ value: T) {
    var littleEndian = value.littleEndian
    Swift.withUnsafeBytes(of: &littleEndian) { append(contentsOf: $0) }
  }

  fileprivate mutating func replaceLittleEndianPcapng<T: FixedWidthInteger>(
    _ value: T,
    at offset: Int
  ) {
    var littleEndian = value.littleEndian
    Swift.withUnsafeBytes(of: &littleEndian) { bytes in
      replaceSubrange(offset..<(offset + bytes.count), with: bytes)
    }
  }

  fileprivate mutating func padPcapng() {
    while count % 4 != 0 {
      append(0)
    }
  }

  fileprivate mutating func appendOptionPcapng(code: UInt16, value: Data) {
    appendLittleEndianPcapng(code)
    appendLittleEndianPcapng(UInt16(value.count))
    append(value)
    padPcapng()
  }
}
