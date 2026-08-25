import Foundation

extension [UInt8] {
  fileprivate func readUInt16(at offset: Int) -> UInt16 {
    UInt16(self[offset]) | UInt16(self[offset + 1]) << 8
  }

  fileprivate func readUInt32(at offset: Int) -> UInt32 {
    UInt32(self[offset])
      | UInt32(self[offset + 1]) << 8
      | UInt32(self[offset + 2]) << 16
      | UInt32(self[offset + 3]) << 24
  }
}

@main
private enum PcapngWriterTests {
  static func main() throws {
    let header = try AlfaPcapngWriter.header(interfaceName: "wlan1")
    let headerBytes = [UInt8](header)
    precondition(headerBytes.readUInt32(at: 0) == 0x0a0d_0d0a)
    precondition(headerBytes.readUInt32(at: 4) == 28)
    precondition(headerBytes.readUInt32(at: 8) == 0x1a2b_3c4d)
    precondition(headerBytes.readUInt32(at: 24) == 28)
    precondition(headerBytes.readUInt32(at: 28) == 1)
    precondition(headerBytes.readUInt32(at: 32) == 44)
    precondition(headerBytes.readUInt16(at: 36) == 127)
    precondition(headerBytes.readUInt32(at: 40) == 65_535)
    precondition(headerBytes.readUInt16(at: 44) == 2)
    precondition(headerBytes.readUInt16(at: 46) == 5)
    precondition(Data(headerBytes[48..<53]) == Data("wlan1".utf8))
    precondition(headerBytes.readUInt16(at: 56) == 9)
    precondition(headerBytes[60] == 6)

    let packet = Data([1, 2, 3, 4, 5])
    let enhanced = try AlfaPcapngWriter.enhancedPacket(
      packet,
      timestampMicroseconds: 0x1122_3344_5566_7788
    )
    let bytes = [UInt8](enhanced)
    precondition(bytes.readUInt32(at: 0) == 6)
    precondition(bytes.readUInt32(at: 4) == 40)
    precondition(bytes.readUInt32(at: 12) == 0x1122_3344)
    precondition(bytes.readUInt32(at: 16) == 0x5566_7788)
    precondition(bytes.readUInt32(at: 20) == 5)
    precondition(bytes.readUInt32(at: 24) == 5)
    precondition(Data(bytes[28..<33]) == packet)
    precondition(bytes.readUInt32(at: 36) == 40)

    do {
      _ = try AlfaPcapngWriter.header(snapLength: 0)
      assertionFailure("Expected invalid snap length")
    } catch let error as AlfaPcapngError {
      precondition(error == .invalidSnapLength(0))
    }
  }
}
