import CommonCrypto
import CryptoKit
import Foundation

enum WPA2SecurityError: Error, Equatable {
  case invalidPassphrase
  case invalidSSID
  case invalidAddress
  case invalidNonce
  case invalidKey
  case invalidFrame
  case invalidDescriptor
  case invalidKeyInformation
  case invalidReplayCounter
  case invalidMessageIntegrityCode
  case invalidEncryptedKeyData
  case invalidRsnInformation
  case missingGroupKey
  case cryptographicFailure(Int32)
  case invalidState
}

extension WPA2SecurityError: LocalizedError {
  var errorDescription: String? {
    switch self {
    case .invalidPassphrase:
      "The WPA2 password must contain 8–63 UTF-8 characters."
    case .invalidSSID:
      "The selected network has an invalid SSID."
    case .invalidMessageIntegrityCode:
      "The WPA2 handshake integrity check failed. Verify the network password and try again."
    case .invalidReplayCounter:
      "The access point returned an unexpected WPA2 replay counter."
    case .missingGroupKey:
      "The access point did not provide a usable WPA2 group key."
    case .cryptographicFailure(let status):
      "The WPA2 cryptographic operation failed (\(status))."
    default:
      "The access point returned an unsupported or invalid WPA2 handshake."
    }
  }
}

struct WPA2PairwiseTransientKey: Equatable, Sendable {
  var keyConfirmationKey: Data
  var keyEncryptionKey: Data
  var temporalKey: Data

  mutating func clear() {
    keyConfirmationKey.resetBytes(in: 0..<keyConfirmationKey.count)
    keyEncryptionKey.resetBytes(in: 0..<keyEncryptionKey.count)
    temporalKey.resetBytes(in: 0..<temporalKey.count)
    keyConfirmationKey.removeAll(keepingCapacity: false)
    keyEncryptionKey.removeAll(keepingCapacity: false)
    temporalKey.removeAll(keepingCapacity: false)
  }
}

struct WPA2InstalledKeys: Equatable, Sendable {
  var pairwiseTemporalKey: Data
  var groupTemporalKey: Data
  var groupReceiveSequenceCounter: Data
  let groupKeyIndex: UInt8

  mutating func clear() {
    pairwiseTemporalKey.resetBytes(in: 0..<pairwiseTemporalKey.count)
    groupTemporalKey.resetBytes(in: 0..<groupTemporalKey.count)
    groupReceiveSequenceCounter.resetBytes(
      in: 0..<groupReceiveSequenceCounter.count
    )
    pairwiseTemporalKey.removeAll(keepingCapacity: false)
    groupTemporalKey.removeAll(keepingCapacity: false)
    groupReceiveSequenceCounter.removeAll(keepingCapacity: false)
  }
}

enum WPA2Crypto {
  static func derivePMK(passphrase: Data, ssid: Data) throws -> Data {
    guard (8...63).contains(passphrase.count) else {
      throw WPA2SecurityError.invalidPassphrase
    }
    guard (1...32).contains(ssid.count) else {
      throw WPA2SecurityError.invalidSSID
    }

    var output = [UInt8](repeating: 0, count: 32)
    let outputCount = output.count
    let status: Int32 = passphrase.withUnsafeBytes { passwordBytes in
      ssid.withUnsafeBytes { saltBytes in
        output.withUnsafeMutableBytes { outputBytes in
          CCKeyDerivationPBKDF(
            CCPBKDFAlgorithm(kCCPBKDF2),
            passwordBytes.bindMemory(to: Int8.self).baseAddress,
            passphrase.count,
            saltBytes.bindMemory(to: UInt8.self).baseAddress,
            ssid.count,
            CCPseudoRandomAlgorithm(kCCPRFHmacAlgSHA1),
            4_096,
            outputBytes.bindMemory(to: UInt8.self).baseAddress,
            outputCount
          )
        }
      }
    }
    guard status == kCCSuccess else {
      _ = output.withUnsafeMutableBytes { bytes in
        bytes.initializeMemory(as: UInt8.self, repeating: 0)
      }
      throw WPA2SecurityError.cryptographicFailure(status)
    }
    return Data(output)
  }

  static func derivePTK(
    pmk: Data,
    authenticatorAddress: Data,
    stationAddress: Data,
    authenticatorNonce: Data,
    stationNonce: Data
  ) throws -> WPA2PairwiseTransientKey {
    guard pmk.count == 32 else {
      throw WPA2SecurityError.invalidKey
    }
    guard authenticatorAddress.count == 6, stationAddress.count == 6 else {
      throw WPA2SecurityError.invalidAddress
    }
    guard authenticatorNonce.count == 32, stationNonce.count == 32 else {
      throw WPA2SecurityError.invalidNonce
    }

    let addresses = ordered(authenticatorAddress, stationAddress)
    let nonces = ordered(authenticatorNonce, stationNonce)
    var context = Data()
    context.append(addresses.0)
    context.append(addresses.1)
    context.append(nonces.0)
    context.append(nonces.1)

    let label = Data("Pairwise key expansion".utf8)
    var expanded = Data()
    for counter in UInt8(0)..<4 {
      var input = Data()
      input.append(label)
      input.append(0)
      input.append(context)
      input.append(counter)
      expanded.append(hmacSHA1(key: pmk, data: input))
    }
    expanded.removeSubrange(64..<expanded.count)
    return WPA2PairwiseTransientKey(
      keyConfirmationKey: expanded.subdata(in: 0..<16),
      keyEncryptionKey: expanded.subdata(in: 16..<32),
      temporalKey: expanded.subdata(in: 32..<48)
    )
  }

  static func messageIntegrityCode(key: Data, eapolFrame: Data) throws -> Data {
    guard key.count == 16 else {
      throw WPA2SecurityError.invalidKey
    }
    return hmacSHA1(key: key, data: eapolFrame).prefix(16)
  }

  static func unwrapKeyData(kek: Data, ciphertext: Data) throws -> Data {
    guard kek.count == 16 else {
      throw WPA2SecurityError.invalidKey
    }
    guard ciphertext.count >= 24, ciphertext.count.isMultiple(of: 8) else {
      throw WPA2SecurityError.invalidEncryptedKeyData
    }

    let count = ciphertext.count / 8 - 1
    var accumulator = ciphertext.subdata(in: 0..<8)
    var blocks = (0..<count).map {
      ciphertext.subdata(in: (($0 + 1) * 8)..<(($0 + 2) * 8))
    }
    for round in stride(from: 5, through: 0, by: -1) {
      for index in stride(from: count, through: 1, by: -1) {
        let value = UInt64(count * round + index)
        var encoded = accumulator
        for byteIndex in 0..<8 {
          encoded[byteIndex] ^= UInt8(
            (value >> UInt64((7 - byteIndex) * 8)) & 0xff
          )
        }
        encoded.append(blocks[index - 1])
        let decrypted = try aesECB(
          key: kek,
          input: encoded,
          operation: CCOperation(kCCDecrypt)
        )
        accumulator = decrypted.subdata(in: 0..<8)
        blocks[index - 1] = decrypted.subdata(in: 8..<16)
      }
    }
    guard
      timingSafeEqual(
        accumulator,
        Data(repeating: 0xa6, count: 8)
      )
    else {
      throw WPA2SecurityError.invalidEncryptedKeyData
    }
    return blocks.reduce(into: Data()) { $0.append($1) }
  }

  static func wrapKeyData(kek: Data, plaintext: Data) throws -> Data {
    guard kek.count == 16 else {
      throw WPA2SecurityError.invalidKey
    }
    guard plaintext.count >= 16, plaintext.count.isMultiple(of: 8) else {
      throw WPA2SecurityError.invalidEncryptedKeyData
    }

    let count = plaintext.count / 8
    var accumulator = Data(repeating: 0xa6, count: 8)
    var blocks = (0..<count).map {
      plaintext.subdata(in: ($0 * 8)..<(($0 + 1) * 8))
    }
    for round in 0...5 {
      for index in 1...count {
        var input = accumulator
        input.append(blocks[index - 1])
        let encrypted = try aesECB(
          key: kek,
          input: input,
          operation: CCOperation(kCCEncrypt)
        )
        accumulator = encrypted.subdata(in: 0..<8)
        let value = UInt64(count * round + index)
        for byteIndex in 0..<8 {
          accumulator[byteIndex] ^= UInt8(
            (value >> UInt64((7 - byteIndex) * 8)) & 0xff
          )
        }
        blocks[index - 1] = encrypted.subdata(in: 8..<16)
      }
    }
    return blocks.reduce(into: accumulator) { $0.append($1) }
  }

  static func timingSafeEqual(_ left: Data, _ right: Data) -> Bool {
    guard left.count == right.count else {
      return false
    }
    var difference: UInt8 = 0
    for index in left.indices {
      difference |= left[index] ^ right[index]
    }
    return difference == 0
  }

  private static func ordered(_ left: Data, _ right: Data) -> (Data, Data) {
    left.lexicographicallyPrecedes(right) ? (left, right) : (right, left)
  }

  private static func hmacSHA1(key: Data, data: Data) -> Data {
    let symmetricKey = SymmetricKey(data: key)
    let authentication = HMAC<Insecure.SHA1>.authenticationCode(
      for: data,
      using: symmetricKey
    )
    return Data(authentication)
  }

  private static func aesECB(
    key: Data,
    input: Data,
    operation: CCOperation
  ) throws -> Data {
    guard input.count == 16 else {
      throw WPA2SecurityError.invalidEncryptedKeyData
    }
    var output = Data(count: 16)
    let outputCount = output.count
    var moved = 0
    let status: CCCryptorStatus = key.withUnsafeBytes { keyBytes in
      input.withUnsafeBytes { inputBytes in
        output.withUnsafeMutableBytes { outputBytes in
          CCCrypt(
            operation,
            CCAlgorithm(kCCAlgorithmAES),
            CCOptions(kCCOptionECBMode),
            keyBytes.baseAddress,
            key.count,
            nil,
            inputBytes.baseAddress,
            input.count,
            outputBytes.baseAddress,
            outputCount,
            &moved
          )
        }
      }
    }
    guard status == kCCSuccess, moved == 16 else {
      output.resetBytes(in: 0..<output.count)
      throw WPA2SecurityError.cryptographicFailure(status)
    }
    return output
  }
}

struct WPA2EAPOLKeyInformation: OptionSet, Equatable, Sendable {
  let rawValue: UInt16

  static let pairwise = Self(rawValue: 1 << 3)
  static let install = Self(rawValue: 1 << 6)
  static let acknowledgement = Self(rawValue: 1 << 7)
  static let messageIntegrityCode = Self(rawValue: 1 << 8)
  static let secure = Self(rawValue: 1 << 9)
  static let error = Self(rawValue: 1 << 10)
  static let request = Self(rawValue: 1 << 11)
  static let encryptedKeyData = Self(rawValue: 1 << 12)
  static let smkMessage = Self(rawValue: 1 << 13)

  var descriptorVersion: UInt16 { rawValue & 0x7 }
  var hasNonzeroPairwiseKeyIndex: Bool { rawValue & 0x0030 != 0 }
}

struct WPA2EAPOLKeyFrame: Equatable, Sendable {
  static let fixedSize = 99
  static let micRange = 81..<97

  let protocolVersion: UInt8
  let descriptorType: UInt8
  let keyInformation: WPA2EAPOLKeyInformation
  let keyLength: UInt16
  let replayCounter: UInt64
  let nonce: Data
  let keyInitializationVector: Data
  let keyReceiveSequenceCounter: Data
  let keyIdentifier: Data
  let messageIntegrityCode: Data
  let keyData: Data

  init(data: Data) throws {
    guard data.count >= Self.fixedSize, data[1] == 3 else {
      throw WPA2SecurityError.invalidFrame
    }
    let bodyLength = Int(data.readUInt16BE(at: 2))
    guard bodyLength == data.count - 4 else {
      throw WPA2SecurityError.invalidFrame
    }
    let keyDataLength = Int(data.readUInt16BE(at: 97))
    guard keyDataLength == data.count - Self.fixedSize else {
      throw WPA2SecurityError.invalidFrame
    }

    protocolVersion = data[0]
    descriptorType = data[4]
    keyInformation = WPA2EAPOLKeyInformation(
      rawValue: data.readUInt16BE(at: 5)
    )
    keyLength = data.readUInt16BE(at: 7)
    replayCounter = data.readUInt64BE(at: 9)
    nonce = data.subdata(in: 17..<49)
    keyInitializationVector = data.subdata(in: 49..<65)
    keyReceiveSequenceCounter = data.subdata(in: 65..<73)
    keyIdentifier = data.subdata(in: 73..<81)
    messageIntegrityCode = data.subdata(in: Self.micRange)
    keyData = data.subdata(in: Self.fixedSize..<data.count)
  }

  init(
    protocolVersion: UInt8 = 2,
    descriptorType: UInt8 = 2,
    keyInformation: WPA2EAPOLKeyInformation,
    keyLength: UInt16 = 16,
    replayCounter: UInt64,
    nonce: Data,
    keyInitializationVector: Data = Data(repeating: 0, count: 16),
    keyReceiveSequenceCounter: Data = Data(repeating: 0, count: 8),
    keyIdentifier: Data = Data(repeating: 0, count: 8),
    messageIntegrityCode: Data = Data(repeating: 0, count: 16),
    keyData: Data = Data()
  ) throws {
    guard nonce.count == 32, keyInitializationVector.count == 16,
      keyReceiveSequenceCounter.count == 8, keyIdentifier.count == 8,
      messageIntegrityCode.count == 16, keyData.count <= UInt16.max
    else {
      throw WPA2SecurityError.invalidFrame
    }
    self.protocolVersion = protocolVersion
    self.descriptorType = descriptorType
    self.keyInformation = keyInformation
    self.keyLength = keyLength
    self.replayCounter = replayCounter
    self.nonce = nonce
    self.keyInitializationVector = keyInitializationVector
    self.keyReceiveSequenceCounter = keyReceiveSequenceCounter
    self.keyIdentifier = keyIdentifier
    self.messageIntegrityCode = messageIntegrityCode
    self.keyData = keyData
  }

  func encoded(zeroMIC: Bool = false) -> Data {
    var output = Data()
    output.append(protocolVersion)
    output.append(3)
    output.appendUInt16BE(UInt16(Self.fixedSize - 4 + keyData.count))
    output.append(descriptorType)
    output.appendUInt16BE(keyInformation.rawValue)
    output.appendUInt16BE(keyLength)
    output.appendUInt64BE(replayCounter)
    output.append(nonce)
    output.append(keyInitializationVector)
    output.append(keyReceiveSequenceCounter)
    output.append(keyIdentifier)
    output.append(
      zeroMIC ? Data(repeating: 0, count: 16) : messageIntegrityCode
    )
    output.appendUInt16BE(UInt16(keyData.count))
    output.append(keyData)
    return output
  }

  func replacingMIC(_ mic: Data) throws -> Self {
    try Self(
      protocolVersion: protocolVersion,
      descriptorType: descriptorType,
      keyInformation: keyInformation,
      keyLength: keyLength,
      replayCounter: replayCounter,
      nonce: nonce,
      keyInitializationVector: keyInitializationVector,
      keyReceiveSequenceCounter: keyReceiveSequenceCounter,
      keyIdentifier: keyIdentifier,
      messageIntegrityCode: mic,
      keyData: keyData
    )
  }
}

enum WPA2HandshakeState: Equatable, Sendable {
  case awaitingMessage1
  case awaitingMessage3
  case completed
  case failed
}

struct WPA2HandshakeOutput: Equatable, Sendable {
  let response: Data
  var installedKeys: WPA2InstalledKeys?
  var groupKeyHandshake: WPA2GroupKeyHandshake?

  init(
    response: Data,
    installedKeys: WPA2InstalledKeys?,
    groupKeyHandshake: WPA2GroupKeyHandshake? = nil
  ) {
    self.response = response
    self.installedKeys = installedKeys
    self.groupKeyHandshake = groupKeyHandshake
  }
}

struct WPA2GroupKeyUpdate: Equatable, Sendable {
  var temporalKey: Data
  var receiveSequenceCounter: Data
  let keyIndex: UInt8

  mutating func clear() {
    temporalKey.resetBytes(in: 0..<temporalKey.count)
    receiveSequenceCounter.resetBytes(in: 0..<receiveSequenceCounter.count)
    temporalKey.removeAll(keepingCapacity: false)
    receiveSequenceCounter.removeAll(keepingCapacity: false)
  }
}

struct WPA2GroupKeyHandshakeOutput: Equatable, Sendable {
  let response: Data
  var keyUpdate: WPA2GroupKeyUpdate?
}

struct WPA2GroupKeyHandshake: Equatable, Sendable {
  private var keyConfirmationKey: Data
  private var keyEncryptionKey: Data
  private var replayCounter: UInt64
  private var message3: WPA2EAPOLKeyFrame?
  private var message4Response: Data
  private var acceptedMessage1: WPA2EAPOLKeyFrame?
  private var message2Response = Data()

  init(
    keyConfirmationKey: Data,
    keyEncryptionKey: Data,
    replayCounter: UInt64,
    message3: WPA2EAPOLKeyFrame,
    message4Response: Data
  ) throws {
    guard keyConfirmationKey.count == 16, keyEncryptionKey.count == 16,
      !message4Response.isEmpty
    else {
      throw WPA2SecurityError.invalidKey
    }
    self.keyConfirmationKey = keyConfirmationKey
    self.keyEncryptionKey = keyEncryptionKey
    self.replayCounter = replayCounter
    self.message3 = message3
    self.message4Response = message4Response
  }

  mutating func receive(_ data: Data) throws -> WPA2GroupKeyHandshakeOutput {
    do {
      guard keyConfirmationKey.count == 16, keyEncryptionKey.count == 16 else {
        throw WPA2SecurityError.invalidState
      }
      let frame = try WPA2EAPOLKeyFrame(data: data)
      guard frame.descriptorType == 2,
        frame.keyInformation.descriptorVersion == 2,
        frame.keyInformation.intersection([.error, .request, .smkMessage])
          .isEmpty
      else {
        throw WPA2SecurityError.invalidDescriptor
      }

      if frame == message3 {
        return WPA2GroupKeyHandshakeOutput(
          response: message4Response,
          keyUpdate: nil
        )
      }
      if frame.replayCounter == replayCounter {
        guard frame == acceptedMessage1, !message2Response.isEmpty else {
          throw WPA2SecurityError.invalidReplayCounter
        }
        return WPA2GroupKeyHandshakeOutput(
          response: message2Response,
          keyUpdate: nil
        )
      }
      guard frame.replayCounter > replayCounter else {
        throw WPA2SecurityError.invalidReplayCounter
      }

      let required: WPA2EAPOLKeyInformation = [
        .acknowledgement, .messageIntegrityCode, .secure, .encryptedKeyData,
      ]
      guard frame.keyInformation.contains(required),
        frame.keyInformation.intersection([.pairwise, .install]).isEmpty,
        frame.keyLength == 0 || frame.keyLength == 16,
        frame.keyReceiveSequenceCounter.suffix(2).allSatisfy({ $0 == 0 }),
        !frame.keyData.isEmpty
      else {
        throw WPA2SecurityError.invalidKeyInformation
      }
      let expectedMIC = try WPA2Crypto.messageIntegrityCode(
        key: keyConfirmationKey,
        eapolFrame: frame.encoded(zeroMIC: true)
      )
      guard
        WPA2Crypto.timingSafeEqual(
          expectedMIC,
          frame.messageIntegrityCode
        )
      else {
        throw WPA2SecurityError.invalidMessageIntegrityCode
      }

      let plaintext = try WPA2Crypto.unwrapKeyData(
        kek: keyEncryptionKey,
        ciphertext: frame.keyData
      )
      let groupKey = try WPA2FourWayHandshake.parseGroupKey(from: plaintext)
      var message2 = try WPA2EAPOLKeyFrame(
        protocolVersion: frame.protocolVersion,
        descriptorType: frame.descriptorType,
        keyInformation: [
          WPA2EAPOLKeyInformation(rawValue: 2),
          .messageIntegrityCode, .secure,
        ],
        keyLength: 0,
        replayCounter: frame.replayCounter,
        nonce: Data(repeating: 0, count: 32)
      )
      message2 = try message2.replacingMIC(
        WPA2Crypto.messageIntegrityCode(
          key: keyConfirmationKey,
          eapolFrame: message2.encoded(zeroMIC: true)
        )
      )
      replayCounter = frame.replayCounter
      acceptedMessage1 = frame
      message2Response = message2.encoded()
      return WPA2GroupKeyHandshakeOutput(
        response: message2Response,
        keyUpdate: WPA2GroupKeyUpdate(
          temporalKey: groupKey.key,
          receiveSequenceCounter: frame.keyReceiveSequenceCounter,
          keyIndex: groupKey.index
        )
      )
    } catch {
      clear()
      throw error
    }
  }

  mutating func clear() {
    keyConfirmationKey.resetBytes(in: 0..<keyConfirmationKey.count)
    keyEncryptionKey.resetBytes(in: 0..<keyEncryptionKey.count)
    keyConfirmationKey.removeAll(keepingCapacity: false)
    keyEncryptionKey.removeAll(keepingCapacity: false)
    message4Response.resetBytes(in: 0..<message4Response.count)
    message2Response.resetBytes(in: 0..<message2Response.count)
    message4Response.removeAll(keepingCapacity: false)
    message2Response.removeAll(keepingCapacity: false)
    message3 = nil
    acceptedMessage1 = nil
    replayCounter = 0
  }
}

struct WPA2FourWayHandshake: Sendable {
  private(set) var state: WPA2HandshakeState = .awaitingMessage1
  private var pmk: Data
  private let authenticatorAddress: Data
  private let stationAddress: Data
  private var stationNonce: Data
  private let supplicantRsnInformationElement: Data
  private let authenticatorRsnInformationElement: Data
  private var authenticatorNonce = Data()
  private var transientKey: WPA2PairwiseTransientKey?
  private var replayCounter: UInt64?
  private var acceptedMessage1: WPA2EAPOLKeyFrame?
  private var message2Response = Data()

  init(
    pmk: Data,
    authenticatorAddress: Data,
    stationAddress: Data,
    stationNonce: Data,
    rsnInformationElement: Data,
    authenticatorRsnInformationElement: Data? = nil
  ) throws {
    guard pmk.count == 32 else {
      throw WPA2SecurityError.invalidKey
    }
    guard authenticatorAddress.count == 6, stationAddress.count == 6 else {
      throw WPA2SecurityError.invalidAddress
    }
    guard stationNonce.count == 32 else {
      throw WPA2SecurityError.invalidNonce
    }
    guard rsnInformationElement.count >= 2,
      rsnInformationElement[0] == 0x30,
      Int(rsnInformationElement[1]) + 2 == rsnInformationElement.count,
      rsnInformationElement.count <= UInt16.max
    else {
      throw WPA2SecurityError.invalidFrame
    }
    let authenticatorRsnInformationElement =
      authenticatorRsnInformationElement ?? rsnInformationElement
    guard authenticatorRsnInformationElement.count >= 2,
      authenticatorRsnInformationElement[0] == 0x30,
      Int(authenticatorRsnInformationElement[1]) + 2
        == authenticatorRsnInformationElement.count,
      authenticatorRsnInformationElement.count <= UInt16.max
    else {
      throw WPA2SecurityError.invalidFrame
    }
    self.pmk = pmk
    self.authenticatorAddress = authenticatorAddress
    self.stationAddress = stationAddress
    self.stationNonce = stationNonce
    supplicantRsnInformationElement = rsnInformationElement
    self.authenticatorRsnInformationElement = authenticatorRsnInformationElement
  }

  mutating func receive(_ data: Data) throws -> WPA2HandshakeOutput {
    do {
      let frame = try WPA2EAPOLKeyFrame(data: data)
      guard frame.descriptorType == 2,
        frame.keyInformation.descriptorVersion == 2,
        frame.keyInformation.intersection([.error, .request, .smkMessage])
          .isEmpty
      else {
        throw WPA2SecurityError.invalidDescriptor
      }

      switch state {
      case .awaitingMessage1:
        return try receiveMessage1(frame)
      case .awaitingMessage3:
        if frame == acceptedMessage1 {
          guard !message2Response.isEmpty else {
            throw WPA2SecurityError.invalidState
          }
          return WPA2HandshakeOutput(
            response: message2Response,
            installedKeys: nil
          )
        }
        if Self.isMessage1(frame) {
          guard let previousReplayCounter = replayCounter,
            frame.replayCounter > previousReplayCounter
          else {
            throw WPA2SecurityError.invalidReplayCounter
          }
          return try receiveMessage1(frame)
        }
        return try receiveMessage3(frame)
      case .completed, .failed:
        throw WPA2SecurityError.invalidState
      }
    } catch {
      state = .failed
      clearSensitiveMaterial()
      throw error
    }
  }

  mutating func clear() {
    clearSensitiveMaterial()
    replayCounter = nil
    state = .failed
  }

  private mutating func clearSensitiveMaterial() {
    if var transientKey {
      transientKey.clear()
      self.transientKey = nil
    }
    pmk.resetBytes(in: 0..<pmk.count)
    pmk.removeAll(keepingCapacity: false)
    stationNonce.resetBytes(in: 0..<stationNonce.count)
    stationNonce.removeAll(keepingCapacity: false)
    authenticatorNonce.resetBytes(in: 0..<authenticatorNonce.count)
    authenticatorNonce.removeAll(keepingCapacity: false)
    acceptedMessage1 = nil
    message2Response.resetBytes(in: 0..<message2Response.count)
    message2Response.removeAll(keepingCapacity: false)
  }

  private mutating func receiveMessage1(
    _ frame: WPA2EAPOLKeyFrame
  ) throws -> WPA2HandshakeOutput {
    let required: WPA2EAPOLKeyInformation = [.pairwise, .acknowledgement]
    guard frame.keyInformation.contains(required),
      frame.keyInformation.intersection([
        .install, .messageIntegrityCode, .secure, .encryptedKeyData,
      ]).isEmpty,
      !frame.keyInformation.hasNonzeroPairwiseKeyIndex,
      frame.keyLength == 16,
      frame.keyData.isEmpty || Self.isPMKIDKeyData(frame.keyData),
      frame.nonce.contains(where: { $0 != 0 })
    else {
      throw WPA2SecurityError.invalidKeyInformation
    }

    if var previousTransientKey = transientKey {
      previousTransientKey.clear()
    }
    transientKey = nil
    authenticatorNonce.resetBytes(in: 0..<authenticatorNonce.count)
    acceptedMessage1 = nil
    message2Response.resetBytes(in: 0..<message2Response.count)
    message2Response.removeAll(keepingCapacity: false)

    authenticatorNonce = frame.nonce
    transientKey = try WPA2Crypto.derivePTK(
      pmk: pmk,
      authenticatorAddress: authenticatorAddress,
      stationAddress: stationAddress,
      authenticatorNonce: authenticatorNonce,
      stationNonce: stationNonce
    )
    replayCounter = frame.replayCounter

    var message2 = try WPA2EAPOLKeyFrame(
      protocolVersion: frame.protocolVersion,
      keyInformation: WPA2EAPOLKeyInformation(rawValue: 2).union(
        [.pairwise, .messageIntegrityCode]
      ),
      keyLength: 0,
      replayCounter: frame.replayCounter,
      nonce: stationNonce,
      keyData: supplicantRsnInformationElement
    )
    guard let transientKey else {
      throw WPA2SecurityError.invalidState
    }
    let mic = try WPA2Crypto.messageIntegrityCode(
      key: transientKey.keyConfirmationKey,
      eapolFrame: message2.encoded(zeroMIC: true)
    )
    message2 = try message2.replacingMIC(mic)
    acceptedMessage1 = frame
    message2Response = message2.encoded()
    state = .awaitingMessage3
    return WPA2HandshakeOutput(
      response: message2Response,
      installedKeys: nil
    )
  }
    // Message 1 may carry a PMKID KDE (00-0F-AC:4).
  private static func isPMKIDKeyData(_ keyData: Data) -> Bool {
    keyData.count == 22 && keyData.starts(with: [0xdd, 0x14, 0x00, 0x0f, 0xac, 0x04])
  }
  private static func isMessage1(
    _ frame: WPA2EAPOLKeyFrame
  ) -> Bool {
    frame.keyInformation.contains([.pairwise, .acknowledgement])
      && frame.keyInformation.intersection([
        .install, .messageIntegrityCode, .secure, .encryptedKeyData,
      ]).isEmpty
      && !frame.keyInformation.hasNonzeroPairwiseKeyIndex
      && frame.keyLength == 16
  }
  
  private mutating func receiveMessage3(
    _ frame: WPA2EAPOLKeyFrame
  ) throws -> WPA2HandshakeOutput {
    let required: WPA2EAPOLKeyInformation = [
      .pairwise, .install, .acknowledgement, .messageIntegrityCode, .secure,
      .encryptedKeyData,
    ]
    guard frame.keyInformation.contains(required),
      !frame.keyInformation.hasNonzeroPairwiseKeyIndex,
      frame.keyLength == 16,
      frame.nonce == authenticatorNonce,
      frame.keyReceiveSequenceCounter.suffix(2).allSatisfy({ $0 == 0 })
    else {
      throw WPA2SecurityError.invalidKeyInformation
    }
    guard let previousReplayCounter = replayCounter,
      frame.replayCounter > previousReplayCounter,
      let transientKey
    else {
      throw WPA2SecurityError.invalidReplayCounter
    }

    let expectedMIC = try WPA2Crypto.messageIntegrityCode(
      key: transientKey.keyConfirmationKey,
      eapolFrame: frame.encoded(zeroMIC: true)
    )
    guard
      WPA2Crypto.timingSafeEqual(
        expectedMIC,
        frame.messageIntegrityCode
      )
    else {
      throw WPA2SecurityError.invalidMessageIntegrityCode
    }

    let plaintext = try WPA2Crypto.unwrapKeyData(
      kek: transientKey.keyEncryptionKey,
      ciphertext: frame.keyData
    )
    let groupKey = try parseMessage3KeyData(from: plaintext)
    replayCounter = frame.replayCounter

    var message4 = try WPA2EAPOLKeyFrame(
      protocolVersion: frame.protocolVersion,
      keyInformation: [
        WPA2EAPOLKeyInformation(rawValue: 2), .pairwise,
        .messageIntegrityCode, .secure,
      ],
      keyLength: 0,
      replayCounter: frame.replayCounter,
      nonce: Data(repeating: 0, count: 32)
    )
    let message4MIC = try WPA2Crypto.messageIntegrityCode(
      key: transientKey.keyConfirmationKey,
      eapolFrame: message4.encoded(zeroMIC: true)
    )
    message4 = try message4.replacingMIC(message4MIC)
    acceptedMessage1 = nil
    message2Response.resetBytes(in: 0..<message2Response.count)
    message2Response.removeAll(keepingCapacity: false)
    state = .completed
    let message4Response = message4.encoded()
    return WPA2HandshakeOutput(
      response: message4Response,
      installedKeys: WPA2InstalledKeys(
        pairwiseTemporalKey: transientKey.temporalKey,
        groupTemporalKey: groupKey.key,
        groupReceiveSequenceCounter: frame.keyReceiveSequenceCounter,
        groupKeyIndex: groupKey.index
      ),
      groupKeyHandshake: try WPA2GroupKeyHandshake(
        keyConfirmationKey: transientKey.keyConfirmationKey,
        keyEncryptionKey: transientKey.keyEncryptionKey,
        replayCounter: frame.replayCounter,
        message3: frame,
        message4Response: message4Response
      )
    )
  }

  fileprivate static func parseGroupKey(
    from keyData: Data
  ) throws -> (index: UInt8, key: Data) {
    var offset = 0
    while offset + 2 <= keyData.count {
      let identifier = keyData[offset]
      if identifier == 0 {
        break
      }
      let length = Int(keyData[offset + 1])
      guard offset + 2 + length <= keyData.count else {
        throw WPA2SecurityError.invalidEncryptedKeyData
      }
      if identifier == 0xdd, length == 22 {
        let content = keyData.subdata(
          in: (offset + 2)..<(offset + 2 + length)
        )
        if content.prefix(4) == Data([0x00, 0x0f, 0xac, 0x01]) {
          let index = content[4] & 0x03
          let key = content.subdata(in: 6..<22)
          return (index, key)
        }
      }
      offset += 2 + length
    }
    throw WPA2SecurityError.missingGroupKey
  }

  private func parseMessage3KeyData(
    from keyData: Data
  ) throws -> (index: UInt8, key: Data) {
    var offset = 0
    var foundRsn = false
    var groupKey: (index: UInt8, key: Data)?
    while offset + 2 <= keyData.count {
      let identifier = keyData[offset]
      if identifier == 0 {
        break
      }
      let length = Int(keyData[offset + 1])
      guard offset + 2 + length <= keyData.count else {
        throw WPA2SecurityError.invalidEncryptedKeyData
      }
      let element = keyData.subdata(in: offset..<(offset + 2 + length))
      if identifier == 0x30 {
        guard !foundRsn, element == authenticatorRsnInformationElement else {
          throw WPA2SecurityError.invalidRsnInformation
        }
        foundRsn = true
      } else if identifier == 0xdd, length == 22 {
        let content = element.subdata(in: 2..<24)
        if content.prefix(4) == Data([0x00, 0x0f, 0xac, 0x01]) {
          guard groupKey == nil else {
            throw WPA2SecurityError.invalidEncryptedKeyData
          }
          groupKey = (
            index: content[4] & 0x03,
            key: content.subdata(in: 6..<22)
          )
        }
      }
      offset += 2 + length
    }
    guard foundRsn else {
      throw WPA2SecurityError.invalidRsnInformation
    }
    guard let groupKey else {
      throw WPA2SecurityError.missingGroupKey
    }
    return groupKey
  }
}

extension Data {
  fileprivate func readUInt16BE(at offset: Int) -> UInt16 {
    (UInt16(self[offset]) << 8) | UInt16(self[offset + 1])
  }

  fileprivate func readUInt64BE(at offset: Int) -> UInt64 {
    var value: UInt64 = 0
    for index in 0..<8 {
      value = (value << 8) | UInt64(self[offset + index])
    }
    return value
  }

  fileprivate mutating func appendUInt16BE(_ value: UInt16) {
    append(UInt8(value >> 8))
    append(UInt8(value & 0xff))
  }

  fileprivate mutating func appendUInt64BE(_ value: UInt64) {
    for index in stride(from: 7, through: 0, by: -1) {
      append(UInt8((value >> UInt64(index * 8)) & 0xff))
    }
  }
}
