import Foundation

@main
struct BluetoothSMPTests {
  static func main() throws {
    testPairingRequestDoesNotForceMITM()
    try testS1OfficialVector()
    try testF4OfficialVector()
    try testF5OfficialVector()
    try testF6OfficialVector()
  }

  private static func testS1OfficialVector() throws {
    let result = try AlfaBluetoothSMPCrypto.s1(
      key: wire("00000000000000000000000000000000"),
      responderRandom: wire("000f0e0d0c0b0a091122334455667788"),
      initiatorRandom: wire("010203040506070899aabbccddeeff00")
    )
    precondition(result == wire("9a1fe1f0e8b0f49b5b4216ae796da062"))
  }

  private static func testPairingRequestDoesNotForceMITM() {
    let request = AlfaBluetoothLEPairer.pairingRequest
    precondition(request.count == 7)
    precondition(request[3] & 0x01 != 0)
    precondition(request[3] & 0x08 != 0)
    precondition(request[3] & 0x04 == 0)
  }

  private static func testF4OfficialVector() throws {
    let result = try AlfaBluetoothSMPCrypto.f4(
      u: wire("20b003d2f297be2c5e2c83a7e9f9a5b9eff49111acf4fddbcc0301480e359de6"),
      v: wire("55188b3d32f6bb9a900afcfbeed4e72a59cb9ac2f19d7cfb6b4fdd49f47fc5fd"),
      x: wire("d5cb8454d177733effffb2ec712baeab"),
      z: 0
    )
    precondition(result == wire("f2c916f107a9bd1cf1eda1bea974872d"))
  }

  private static func testF5OfficialVector() throws {
    let result = try AlfaBluetoothSMPCrypto.f5(
      dhKey: wire("ec0234a357c8ad05341010a60a397d9b99796b13b4f866f1868d34f373bfa698"),
      nonce1: wire("d5cb8454d177733effffb2ec712baeab"),
      nonce2: wire("a6e8e7cc25a75f6e216583f7ff3dc4cf"),
      address1: wire("0056123737bfce"),
      address2: wire("00a713702dcfc1")
    )
    precondition(
      result.macKey == wire("2965f176a1084a02fd3f6a20ce636e20")
    )
    precondition(
      result.longTermKey == wire("6986791169d7cd23980522b594750a38")
    )
  }

  private static func testF6OfficialVector() throws {
    let result = try AlfaBluetoothSMPCrypto.f6(
      key: wire("2965f176a1084a02fd3f6a20ce636e20"),
      nonce1: wire("d5cb8454d177733effffb2ec712baeab"),
      nonce2: wire("a6e8e7cc25a75f6e216583f7ff3dc4cf"),
      r: wire("12a3343bb453bb5408da42d20c2d0fc8"),
      ioCapability: wire("010102"),
      address1: wire("0056123737bfce"),
      address2: wire("00a713702dcfc1")
    )
    precondition(result == wire("e3c473989cd0e8c5d26c0b09da958f61"))
  }

  private static func wire(_ hex: String) -> Data {
    precondition(hex.count.isMultiple(of: 2))
    let bytes = stride(from: 0, to: hex.count, by: 2).map { offset in
      let start = hex.index(hex.startIndex, offsetBy: offset)
      let end = hex.index(start, offsetBy: 2)
      return UInt8(hex[start..<end], radix: 16)!
    }
    return Data(bytes.reversed())
  }
}
