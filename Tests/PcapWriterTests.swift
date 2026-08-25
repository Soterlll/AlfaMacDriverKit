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
private enum PcapWriterTests {
  static func main() throws {
    let header = [UInt8](try AlfaPcapWriter.header())
    precondition(header.count == 24)
    precondition(header.readUInt32(at: 0) == 0xa1b2_c3d4)
    precondition(header.readUInt16(at: 4) == 2)
    precondition(header.readUInt16(at: 6) == 4)
    precondition(header.readUInt32(at: 16) == 65_535)
    precondition(header.readUInt32(at: 20) == 127)

    let payload = Data([0, 0, 8, 0, 1, 2, 3])
    let record = [UInt8](
      try AlfaPcapWriter.packet(
        payload,
        timestampMicroseconds: 1_700_000_123_456
      )
    )
    precondition(record.readUInt32(at: 0) == 1_700_000)
    precondition(record.readUInt32(at: 4) == 123_456)
    precondition(record.readUInt32(at: 8) == payload.count)
    precondition(record.readUInt32(at: 12) == payload.count)
    precondition(Data(record[16...]) == payload)

    do {
      _ = try AlfaPcapWriter.packet(
        payload,
        timestampMicroseconds: 0,
        originalLength: 2
      )
      assertionFailure("Expected invalid original length")
    } catch let error as AlfaPcapError {
      precondition(error == .invalidOriginalLength(2))
    }

    do {
      _ = try AlfaPcapWriter.header(snapLength: 0)
      assertionFailure("Expected invalid snap length")
    } catch let error as AlfaPcapError {
      precondition(error == .invalidSnapLength(0))
    }
  }
}
