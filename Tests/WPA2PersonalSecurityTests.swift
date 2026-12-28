import Foundation

private func data(hex: String) -> Data {
  let characters = Array(hex)
  precondition(characters.count.isMultiple(of: 2))
  var output = Data()
  for offset in stride(from: 0, to: characters.count, by: 2) {
    output.append(
      UInt8(String(characters[offset...offset + 1]), radix: 16)!
    )
  }
  return output
}

private let authenticatorAddress = data(hex: "102030405060")
private let stationAddress = data(hex: "021122334455")
private let authenticatorNonce = Data((0..<32).map { UInt8($0 + 1) })
private let stationNonce = Data((0..<32).map { UInt8(0x80 + $0) })
private let rsnInformation = data(
  hex: "30140100000fac040100000fac040100000fac020000"
)

private func message1(
  replayCounter: UInt64 = 1,
  authenticatorNonce: Data = authenticatorNonce,
  keyLength: UInt16 = 16,
  keyData: Data = Data()
) throws -> Data {
  try WPA2EAPOLKeyFrame(
    keyInformation: WPA2EAPOLKeyInformation(rawValue: 2).union([
      .pairwise, .acknowledgement,
    ]),
    keyLength: keyLength,
    replayCounter: replayCounter,
    nonce: authenticatorNonce,
    keyData: keyData
  ).encoded()
}

private func message3(
  pmk: Data,
  replayCounter: UInt64 = 2,
  authenticatorNonce: Data = authenticatorNonce,
  rsnInformationElement: Data? = rsnInformation,
  keyLength: UInt16 = 16,
  keyReceiveSequenceCounter: Data = Data(repeating: 0, count: 8),
  additionalKeyInformation: WPA2EAPOLKeyInformation = [],
  corruptMIC: Bool = false
) throws -> Data {
  let transientKey = try WPA2Crypto.derivePTK(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    authenticatorNonce: authenticatorNonce,
    stationNonce: stationNonce
  )
  var keyData = Data()
  if let rsnInformationElement {
    keyData.append(rsnInformationElement)
  }
  let groupKey = data(hex: "00112233445566778899aabbccddeeff")
  keyData.append(contentsOf: [0xdd, 22, 0x00, 0x0f, 0xac, 0x01, 0x02, 0x00])
  keyData.append(groupKey)
  if !keyData.count.isMultiple(of: 8) {
    let paddingLength = 8 - keyData.count % 8
    keyData.append(0xdd)
    if paddingLength > 1 {
      keyData.append(Data(repeating: 0, count: paddingLength - 1))
    }
  }
  let encryptedKeyData = try WPA2Crypto.wrapKeyData(
    kek: transientKey.keyEncryptionKey,
    plaintext: keyData
  )

  var frame = try WPA2EAPOLKeyFrame(
    keyInformation: WPA2EAPOLKeyInformation(rawValue: 2).union(
      [
        .pairwise, .install, .acknowledgement, .messageIntegrityCode,
        .secure, .encryptedKeyData,
      ]
    ).union(additionalKeyInformation),
    keyLength: keyLength,
    replayCounter: replayCounter,
    nonce: authenticatorNonce,
    keyReceiveSequenceCounter: keyReceiveSequenceCounter,
    keyData: encryptedKeyData
  )
  var mic = try WPA2Crypto.messageIntegrityCode(
    key: transientKey.keyConfirmationKey,
    eapolFrame: frame.encoded(zeroMIC: true)
  )
  if corruptMIC {
    mic[0] ^= 0xff
  }
  frame = try frame.replacingMIC(mic)
  return frame.encoded()
}

private func groupMessage1(
  pmk: Data,
  replayCounter: UInt64 = 3,
  keyIndex: UInt8 = 3,
  keyLength: UInt16 = 0,
  keyReceiveSequenceCounter: Data = Data(repeating: 0, count: 8),
  corruptMIC: Bool = false
) throws -> Data {
  let transientKey = try WPA2Crypto.derivePTK(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    authenticatorNonce: authenticatorNonce,
    stationNonce: stationNonce
  )
  var keyData = Data([0xdd, 22, 0x00, 0x0f, 0xac, 0x01, keyIndex, 0x00])
  keyData.append(data(hex: "ffeeddccbbaa99887766554433221100"))
  let encryptedKeyData = try WPA2Crypto.wrapKeyData(
    kek: transientKey.keyEncryptionKey,
    plaintext: keyData
  )
  var frame = try WPA2EAPOLKeyFrame(
    keyInformation: WPA2EAPOLKeyInformation(rawValue: 2).union([
      .acknowledgement, .messageIntegrityCode, .secure, .encryptedKeyData,
    ]),
    keyLength: keyLength,
    replayCounter: replayCounter,
    nonce: Data(repeating: 0, count: 32),
    keyReceiveSequenceCounter: keyReceiveSequenceCounter,
    keyData: encryptedKeyData
  )
  var mic = try WPA2Crypto.messageIntegrityCode(
    key: transientKey.keyConfirmationKey,
    eapolFrame: frame.encoded(zeroMIC: true)
  )
  if corruptMIC {
    mic[0] ^= 0xff
  }
  frame = try frame.replacingMIC(mic)
  return frame.encoded()
}

private func testPBKDF2Vector() throws {
  let pmk = try WPA2Crypto.derivePMK(
    passphrase: Data("password".utf8),
    ssid: Data("IEEE".utf8)
  )
  assert(
    pmk
      == data(
        hex:
          "f42c6fc52df0ebef9ebb4b90b38a5f902e83fe1b135a70e23aed762e9710a12e"
      )
  )
  do {
    _ = try WPA2Crypto.derivePMK(
      passphrase: Data("short".utf8),
      ssid: Data("IEEE".utf8)
    )
    assertionFailure("Expected passphrase validation.")
  } catch WPA2SecurityError.invalidPassphrase {
  }
}

private func testRFC3394Vector() throws {
  let kek = data(hex: "000102030405060708090a0b0c0d0e0f")
  let plaintext = data(hex: "00112233445566778899aabbccddeeff")
  let expected = data(
    hex: "1fa68b0a8112b447aef34bd8fb5a7b829d3e862371d2cfe5"
  )
  let wrapped = try WPA2Crypto.wrapKeyData(kek: kek, plaintext: plaintext)
  assert(wrapped == expected)
  let unwrapped = try WPA2Crypto.unwrapKeyData(
    kek: kek,
    ciphertext: expected
  )
  assert(unwrapped == plaintext)

  var corrupt = expected
  corrupt[0] ^= 0x01
  do {
    _ = try WPA2Crypto.unwrapKeyData(kek: kek, ciphertext: corrupt)
    assertionFailure("Expected integrity validation.")
  } catch WPA2SecurityError.invalidEncryptedKeyData {
  }
}

private func testFrameRoundTrip() throws {
  let encoded = try message1()
  let parsed = try WPA2EAPOLKeyFrame(data: encoded)
  assert(parsed.protocolVersion == 2)
  assert(parsed.descriptorType == 2)
  assert(parsed.replayCounter == 1)
  assert(parsed.nonce == authenticatorNonce)
  assert(parsed.keyInformation.contains([.pairwise, .acknowledgement]))
  assert(parsed.encoded() == encoded)

  var truncated = encoded
  truncated.removeLast()
  do {
    _ = try WPA2EAPOLKeyFrame(data: truncated)
    assertionFailure("Expected length validation.")
  } catch WPA2SecurityError.invalidFrame {
  }
}

private func testFourWayHandshake() throws {
  let pmk = try WPA2Crypto.derivePMK(
    passphrase: Data("correct horse battery staple".utf8),
    ssid: Data("TestNetwork".utf8)
  )
  var handshake = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )

  let output2 = try handshake.receive(message1())
  assert(handshake.state == .awaitingMessage3)
  assert(output2.installedKeys == nil)
  let parsed2 = try WPA2EAPOLKeyFrame(data: output2.response)
  assert(parsed2.replayCounter == 1)
  assert(parsed2.nonce == stationNonce)
  assert(parsed2.keyLength == 0)
  assert(parsed2.keyData == rsnInformation)
  assert(parsed2.keyInformation.contains(.messageIntegrityCode))
  assert(!parsed2.messageIntegrityCode.allSatisfy { $0 == 0 })

  let groupReceiveSequenceCounter = Data([5, 0, 0, 0, 0, 0, 0, 0])
  let output4 = try handshake.receive(
    message3(
      pmk: pmk,
      keyReceiveSequenceCounter: groupReceiveSequenceCounter
    )
  )
  assert(handshake.state == .completed)
  let installedKeys = try xctUnwrap(output4.installedKeys)
  assert(installedKeys.pairwiseTemporalKey.count == 16)
  assert(
    installedKeys.groupTemporalKey
      == data(hex: "00112233445566778899aabbccddeeff")
  )
  assert(installedKeys.groupKeyIndex == 2)
  assert(
    installedKeys.groupReceiveSequenceCounter
      == groupReceiveSequenceCounter
  )
  let parsed4 = try WPA2EAPOLKeyFrame(data: output4.response)
  assert(parsed4.replayCounter == 2)
  assert(parsed4.keyLength == 0)
  assert(parsed4.keyData.isEmpty)
  assert(parsed4.keyInformation.contains([.pairwise, .secure]))
  assert(!parsed4.keyInformation.contains(.acknowledgement))
}

private func testMessage1RetryReturnsIdenticalMessage2() throws {
  let pmk = try WPA2Crypto.derivePMK(
    passphrase: Data("correct horse battery staple".utf8),
    ssid: Data("TestNetwork".utf8)
  )
  var handshake = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )

  let firstResponse = try handshake.receive(message1())
  let retryResponse = try handshake.receive(message1())
  assert(handshake.state == .awaitingMessage3)
  assert(retryResponse == firstResponse)

  let output4 = try handshake.receive(message3(pmk: pmk))
  assert(handshake.state == .completed)
  assert(output4.installedKeys != nil)
}

private func testChangedMessage1RetryFailsClosed() throws {
  let pmk = try WPA2Crypto.derivePMK(
    passphrase: Data("correct horse battery staple".utf8),
    ssid: Data("TestNetwork".utf8)
  )
  var handshake = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )
  _ = try handshake.receive(message1())

  var changedNonce = authenticatorNonce
  changedNonce[0] ^= 0xff
  let changedMessage1 = try WPA2EAPOLKeyFrame(
    keyInformation: WPA2EAPOLKeyInformation(rawValue: 2).union([
      .pairwise, .acknowledgement,
    ]),
    keyLength: 16,
    replayCounter: 1,
    nonce: changedNonce
  ).encoded()
  do {
    _ = try handshake.receive(changedMessage1)
    assertionFailure("Expected changed Message 1 retry rejection.")
  } catch WPA2SecurityError.invalidReplayCounter {
  }
  assert(handshake.state == .failed)
}

private func testNewerMessage1RestartsHandshake() throws {
  let pmk = try WPA2Crypto.derivePMK(
    passphrase: Data("correct horse battery staple".utf8),
    ssid: Data("TestNetwork".utf8)
  )
  var handshake = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )

  let firstResponse = try handshake.receive(message1())
  var newerNonce = authenticatorNonce
  newerNonce[0] ^= 0x80
  let restartedResponse = try handshake.receive(
    message1(replayCounter: 2, authenticatorNonce: newerNonce)
  )
  let parsedRestartedResponse = try WPA2EAPOLKeyFrame(
    data: restartedResponse.response
  )
  assert(handshake.state == .awaitingMessage3)
  assert(restartedResponse.response != firstResponse.response)
  assert(parsedRestartedResponse.replayCounter == 2)
  assert(parsedRestartedResponse.nonce == stationNonce)

  let completed = try handshake.receive(
    message3(
      pmk: pmk,
      replayCounter: 3,
      authenticatorNonce: newerNonce
    )
  )
  assert(handshake.state == .completed)
  assert(completed.installedKeys != nil)
}

private func testReplayAndMICFailClosed() throws {
  let pmk = try WPA2Crypto.derivePMK(
    passphrase: Data("correct horse battery staple".utf8),
    ssid: Data("TestNetwork".utf8)
  )
  var replayHandshake = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )
  _ = try replayHandshake.receive(message1())
  do {
    _ = try replayHandshake.receive(message3(pmk: pmk, replayCounter: 1))
    assertionFailure("Expected replay rejection.")
  } catch WPA2SecurityError.invalidReplayCounter {
  }
  assert(replayHandshake.state == .failed)

  var micHandshake = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )
  _ = try micHandshake.receive(message1())
  do {
    _ = try micHandshake.receive(
      message3(pmk: pmk, corruptMIC: true)
    )
    assertionFailure("Expected MIC rejection.")
  } catch WPA2SecurityError.invalidMessageIntegrityCode {
  }
  assert(micHandshake.state == .failed)
}
private func testMessage1AcceptsPmkid() throws {
  let pmk = try WPA2Crypto.derivePMK(
    passphrase: Data("correct horse battery staple".utf8),
    ssid: Data("TestNetwork".utf8)
  )
  var handshake = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )
  let pmkid = data(hex: "dd14000fac04" + String(repeating: "ab", count: 16))
  _ = try handshake.receive(message1(keyData: pmkid))
  assert(handshake.state == .awaitingMessage3)
}
private func testHandshakeRejectsInvalidKeyInformation() throws {
  let pmk = try WPA2Crypto.derivePMK(
    passphrase: Data("correct horse battery staple".utf8),
    ssid: Data("TestNetwork".utf8)
  )

  for forbidden in [
    WPA2EAPOLKeyInformation.error,
    WPA2EAPOLKeyInformation.request,
    WPA2EAPOLKeyInformation.smkMessage,
  ] {
    var handshake = try WPA2FourWayHandshake(
      pmk: pmk,
      authenticatorAddress: authenticatorAddress,
      stationAddress: stationAddress,
      stationNonce: stationNonce,
      rsnInformationElement: rsnInformation
    )
    let invalidMessage1 = try WPA2EAPOLKeyFrame(
      keyInformation: WPA2EAPOLKeyInformation(rawValue: 2).union([
        .pairwise, .acknowledgement, forbidden,
      ]),
      replayCounter: 1,
      nonce: authenticatorNonce
    ).encoded()
    do {
      _ = try handshake.receive(invalidMessage1)
      assertionFailure("Expected forbidden EAPOL-Key flag rejection.")
    } catch WPA2SecurityError.invalidDescriptor {
    }
  }

  var indexedHandshake = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )
  let indexedMessage1 = try WPA2EAPOLKeyFrame(
    keyInformation: WPA2EAPOLKeyInformation(rawValue: 2 | 0x10).union([
      .pairwise, .acknowledgement,
    ]),
    replayCounter: 1,
    nonce: authenticatorNonce
  ).encoded()
  do {
    _ = try indexedHandshake.receive(indexedMessage1)
    assertionFailure("Expected pairwise key-index rejection.")
  } catch WPA2SecurityError.invalidKeyInformation {
  }

  var message1LengthHandshake = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )
  do {
    _ = try message1LengthHandshake.receive(message1(keyLength: 0))
    assertionFailure("Expected Message 1 key-length rejection.")
  } catch WPA2SecurityError.invalidKeyInformation {
  }

  var lengthHandshake = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )
  _ = try lengthHandshake.receive(message1())
  do {
    _ = try lengthHandshake.receive(message3(pmk: pmk, keyLength: 0))
    assertionFailure("Expected Message 3 key-length rejection.")
  } catch WPA2SecurityError.invalidKeyInformation {
  }
}

private func testMessage3ValidatesRsnInformation() throws {
  let pmk = try WPA2Crypto.derivePMK(
    passphrase: Data("correct horse battery staple".utf8),
    ssid: Data("TestNetwork".utf8)
  )

  var missingHandshake = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )
  _ = try missingHandshake.receive(message1())
  do {
    _ = try missingHandshake.receive(
      message3(pmk: pmk, rsnInformationElement: nil)
    )
    assertionFailure("Expected missing RSN information rejection.")
  } catch WPA2SecurityError.invalidRsnInformation {
  }

  var mismatchedRsn = rsnInformation
  mismatchedRsn[mismatchedRsn.count - 1] ^= 0x01
  var mismatchHandshake = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )
  _ = try mismatchHandshake.receive(message1())
  do {
    _ = try mismatchHandshake.receive(
      message3(pmk: pmk, rsnInformationElement: mismatchedRsn)
    )
    assertionFailure("Expected mismatched RSN information rejection.")
  } catch WPA2SecurityError.invalidRsnInformation {
  }
}

private func testTransitionNetworkUsesAuthenticatorRsnForMessage3() throws {
  let pmk = try WPA2Crypto.derivePMK(
    passphrase: Data("correct horse battery staple".utf8),
    ssid: Data("TestNetwork".utf8)
  )
  let authenticatorRsnInformation = data(
    hex: "30180100000fac040100000fac040200000fac02000fac080000"
  )
  var handshake = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation,
    authenticatorRsnInformationElement: authenticatorRsnInformation
  )

  let output2 = try handshake.receive(message1())
  let parsed2 = try WPA2EAPOLKeyFrame(data: output2.response)
  assert(parsed2.keyData == rsnInformation)
  let output4 = try handshake.receive(
    message3(
      pmk: pmk,
      rsnInformationElement: authenticatorRsnInformation
    )
  )
  assert(output4.installedKeys != nil)
}

private func testGroupKeyHandshake() throws {
  let pmk = try WPA2Crypto.derivePMK(
    passphrase: Data("correct horse battery staple".utf8),
    ssid: Data("TestNetwork".utf8)
  )
  var fourWay = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )
  _ = try fourWay.receive(message1())
  let message4 = try fourWay.receive(message3(pmk: pmk))
  var groupHandshake = try xctUnwrap(message4.groupKeyHandshake)
  defer { groupHandshake.clear() }

  let groupReceiveSequenceCounter = Data([9, 0, 0, 0, 0, 0, 0, 0])
  let message1 = try groupMessage1(
    pmk: pmk,
    keyReceiveSequenceCounter: groupReceiveSequenceCounter
  )
  var message2 = try groupHandshake.receive(message1)
  defer { message2.keyUpdate?.clear() }
  let update = try xctUnwrap(message2.keyUpdate)
  assert(update.keyIndex == 3)
  assert(update.temporalKey == data(hex: "ffeeddccbbaa99887766554433221100"))
  assert(update.receiveSequenceCounter == groupReceiveSequenceCounter)

  let parsed = try WPA2EAPOLKeyFrame(data: message2.response)
  assert(parsed.replayCounter == 3)
  assert(parsed.keyLength == 0)
  assert(parsed.keyData.isEmpty)
  assert(parsed.keyInformation.contains([.messageIntegrityCode, .secure]))
  assert(!parsed.keyInformation.contains(.pairwise))
  assert(!parsed.keyInformation.contains(.acknowledgement))

  let retry = try groupHandshake.receive(message1)
  assert(retry.response == message2.response)
  assert(retry.keyUpdate == nil)
}

private func testGroupKeyHandshakeAcceptsLegacyKeyLength() throws {
  let pmk = try WPA2Crypto.derivePMK(
    passphrase: Data("correct horse battery staple".utf8),
    ssid: Data("TestNetwork".utf8)
  )
  var fourWay = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )
  _ = try fourWay.receive(message1())
  let message4 = try fourWay.receive(message3(pmk: pmk))
  var groupHandshake = try xctUnwrap(message4.groupKeyHandshake)
  defer { groupHandshake.clear() }

  var output = try groupHandshake.receive(
    groupMessage1(pmk: pmk, keyLength: 16)
  )
  defer { output.keyUpdate?.clear() }
  assert(output.keyUpdate?.keyIndex == 3)
}

private func testGroupKeyHandshakeFailsClosed() throws {
  let pmk = try WPA2Crypto.derivePMK(
    passphrase: Data("correct horse battery staple".utf8),
    ssid: Data("TestNetwork".utf8)
  )
  var fourWay = try WPA2FourWayHandshake(
    pmk: pmk,
    authenticatorAddress: authenticatorAddress,
    stationAddress: stationAddress,
    stationNonce: stationNonce,
    rsnInformationElement: rsnInformation
  )
  _ = try fourWay.receive(message1())
  let message4 = try fourWay.receive(message3(pmk: pmk))
  var groupHandshake = try xctUnwrap(message4.groupKeyHandshake)
  do {
    _ = try groupHandshake.receive(
      groupMessage1(pmk: pmk, corruptMIC: true)
    )
    assertionFailure("Expected Group Key MIC rejection.")
  } catch WPA2SecurityError.invalidMessageIntegrityCode {
  }
  do {
    _ = try groupHandshake.receive(groupMessage1(pmk: pmk))
    assertionFailure("Expected cleared Group Key state.")
  } catch WPA2SecurityError.invalidState {
  }
}

private func xctUnwrap<T>(_ value: T?) throws -> T {
  guard let value else {
    throw WPA2SecurityError.invalidState
  }
  return value
}

@main
private enum WPA2PersonalSecurityTests {
  static func main() throws {
    try testPBKDF2Vector()
    try testRFC3394Vector()
    try testFrameRoundTrip()
    try testFourWayHandshake()
    try testMessage1RetryReturnsIdenticalMessage2()
    try testChangedMessage1RetryFailsClosed()
    try testNewerMessage1RestartsHandshake()
    try testReplayAndMICFailClosed()
    try testHandshakeRejectsInvalidKeyInformation()
    try testMessage1AcceptsPmkid()
    try testMessage3ValidatesRsnInformation()
    try testTransitionNetworkUsesAuthenticatorRsnForMessage3()
    try testGroupKeyHandshake()
    try testGroupKeyHandshakeAcceptsLegacyKeyLength()
    try testGroupKeyHandshakeFailsClosed()
  }
}
