import Foundation
import OSLog
import Security

private let alfaBluetoothLESignalingLogger = Logger(
  subsystem: "com.MohallabKanan.AlfaMacDriver",
  category: "BluetoothLESignaling"
)

enum AlfaBluetoothSMPError: LocalizedError, Equatable {
  case invalidCryptographicInput
  case cryptographicOperationFailed
  case malformedPacket
  case pairingRejected(UInt8)
  case unsupportedAssociationModel
  case confirmationFailed
  case dhKeyCheckFailed
  case encryptionFailed(UInt8)
  case linkDisconnected(UInt8)
  case timedOut

  var errorDescription: String? {
    switch self {
    case .invalidCryptographicInput:
      "Bluetooth pairing received invalid cryptographic input."
    case .cryptographicOperationFailed:
      "Bluetooth pairing could not complete its AES operation."
    case .malformedPacket:
      "The Bluetooth device returned a malformed security packet."
    case .pairingRejected(let reason):
      "The Bluetooth device rejected pairing with SMP reason 0x\(String(reason, radix: 16))."
    case .unsupportedAssociationModel:
      "The Bluetooth device requires a pairing method that this app cannot safely complete without user input."
    case .confirmationFailed:
      "The Bluetooth pairing confirmation value did not match."
    case .dhKeyCheckFailed:
      "The Bluetooth Secure Connections DHKey check did not match."
    case .encryptionFailed(let status):
      "The Bluetooth controller could not encrypt the LE link; HCI status 0x\(String(status, radix: 16))."
    case .linkDisconnected(let reason):
      "The Bluetooth LE link disconnected during security negotiation; HCI reason 0x\(String(reason, radix: 16))."
    case .timedOut:
      "Bluetooth security negotiation timed out."
    }
  }
}

enum AlfaBluetoothSMPCrypto {
  static func f4(
    u: Data,
    v: Data,
    x: Data,
    z: UInt8
  ) throws -> Data {
    guard u.count == 32, v.count == 32, x.count == 16 else {
      throw AlfaBluetoothSMPError.invalidCryptographicInput
    }
    var message = Data([z])
    message.append(v)
    message.append(u)
    return try cmacLittleEndian(key: x, message: message)
  }

  static func f5(
    dhKey: Data,
    nonce1: Data,
    nonce2: Data,
    address1: Data,
    address2: Data
  ) throws -> (macKey: Data, longTermKey: Data) {
    guard dhKey.count == 32, nonce1.count == 16, nonce2.count == 16,
      address1.count == 7, address2.count == 7
    else {
      throw AlfaBluetoothSMPError.invalidCryptographicInput
    }
    let salt = Data([
      0xbe, 0x83, 0x60, 0x5a, 0xdb, 0x0b, 0x37, 0x60,
      0x38, 0xa5, 0xf5, 0xaa, 0x91, 0x83, 0x88, 0x6c,
    ])
    let temporaryKey = try cmacLittleEndian(key: salt, message: dhKey)
    var message = Data([0x00, 0x01])
    message.append(address2)
    message.append(address1)
    message.append(nonce2)
    message.append(nonce1)
    message.append(contentsOf: [0x65, 0x6c, 0x74, 0x62, 0x00])
    let macKey = try cmacLittleEndian(
      key: temporaryKey,
      message: message
    )
    message[message.index(before: message.endIndex)] = 0x01
    let longTermKey = try cmacLittleEndian(
      key: temporaryKey,
      message: message
    )
    return (macKey, longTermKey)
  }

  static func f6(
    key: Data,
    nonce1: Data,
    nonce2: Data,
    r: Data,
    ioCapability: Data,
    address1: Data,
    address2: Data
  ) throws -> Data {
    guard key.count == 16, nonce1.count == 16, nonce2.count == 16,
      r.count == 16, ioCapability.count == 3,
      address1.count == 7, address2.count == 7
    else {
      throw AlfaBluetoothSMPError.invalidCryptographicInput
    }
    var message = Data()
    message.append(address2)
    message.append(address1)
    message.append(ioCapability)
    message.append(r)
    message.append(nonce2)
    message.append(nonce1)
    return try cmacLittleEndian(key: key, message: message)
  }

  static func c1(
    key: Data,
    random: Data,
    pairingRequest: Data,
    pairingResponse: Data,
    initiatorAddressType: UInt8,
    initiatorAddress: Data,
    responderAddressType: UInt8,
    responderAddress: Data
  ) throws -> Data {
    guard key.count == 16, random.count == 16,
      pairingRequest.count == 7, pairingResponse.count == 7,
      initiatorAddress.count == 6, responderAddress.count == 6
    else {
      throw AlfaBluetoothSMPError.invalidCryptographicInput
    }
    var p1 = Data([initiatorAddressType, responderAddressType])
    p1.append(pairingRequest)
    p1.append(pairingResponse)
    var result = xor(random, p1)
    result = try encryptLittleEndian(key: key, value: result)
    var p2 = Data()
    p2.append(responderAddress)
    p2.append(initiatorAddress)
    p2.append(Data(repeating: 0, count: 4))
    return try encryptLittleEndian(key: key, value: xor(result, p2))
  }

  static func s1(
    key: Data,
    responderRandom: Data,
    initiatorRandom: Data
  ) throws -> Data {
    guard key.count == 16, responderRandom.count == 16,
      initiatorRandom.count == 16
    else {
      throw AlfaBluetoothSMPError.invalidCryptographicInput
    }
    var value = Data(initiatorRandom.prefix(8))
    value.append(responderRandom.prefix(8))
    return try encryptLittleEndian(key: key, value: value)
  }

  static func random(count: Int) throws -> Data {
    guard count > 0 else {
      throw AlfaBluetoothSMPError.invalidCryptographicInput
    }
    var bytes = [UInt8](repeating: 0, count: count)
    guard SecRandomCopyBytes(kSecRandomDefault, count, &bytes) == errSecSuccess
    else {
      throw AlfaBluetoothSMPError.cryptographicOperationFailed
    }
    return Data(bytes)
  }

  private static func cmacLittleEndian(
    key: Data,
    message: Data
  ) throws -> Data {
    guard key.count == 16 else {
      throw AlfaBluetoothSMPError.invalidCryptographicInput
    }
    let bigEndianKey = [UInt8](key.reversed())
    let bigEndianMessage = [UInt8](message.reversed())
    var output = [UInt8](repeating: 0, count: 16)
    let result = bigEndianKey.withUnsafeBufferPointer { keyBytes in
      bigEndianMessage.withUnsafeBufferPointer { messageBytes in
        output.withUnsafeMutableBufferPointer { outputBytes in
          AlfaBluetoothAESCMAC(
            keyBytes.baseAddress,
            messageBytes.baseAddress,
            messageBytes.count,
            outputBytes.baseAddress
          )
        }
      }
    }
    guard result == 0 else {
      throw AlfaBluetoothSMPError.cryptographicOperationFailed
    }
    return Data(output.reversed())
  }

  private static func encryptLittleEndian(
    key: Data,
    value: Data
  ) throws -> Data {
    guard key.count == 16, value.count == 16 else {
      throw AlfaBluetoothSMPError.invalidCryptographicInput
    }
    let bigEndianKey = [UInt8](key.reversed())
    let bigEndianValue = [UInt8](value.reversed())
    var output = [UInt8](repeating: 0, count: 16)
    let result = bigEndianKey.withUnsafeBufferPointer { keyBytes in
      bigEndianValue.withUnsafeBufferPointer { valueBytes in
        output.withUnsafeMutableBufferPointer { outputBytes in
          AlfaBluetoothAES128Encrypt(
            keyBytes.baseAddress,
            valueBytes.baseAddress,
            outputBytes.baseAddress
          )
        }
      }
    }
    guard result == 0 else {
      throw AlfaBluetoothSMPError.cryptographicOperationFailed
    }
    return Data(output.reversed())
  }

  private static func xor(_ left: Data, _ right: Data) -> Data {
    Data(zip(left, right).map(^))
  }
}

struct AlfaBluetoothLEBond: Codable, Equatable, Sendable {
  let longTermKey: Data
  let encryptedDiversifier: UInt16
  let random: UInt64
  let secureConnections: Bool
  let identityResolvingKey: Data?
  let identityAddress: String?
  let identityAddressType: UInt8?
}

final class AlfaBluetoothLEFixedChannelSession {
  private static let lowEnergySignalingChannel: UInt16 = 0x0005

  private let client: AlfaBluetoothClient
  private let handle: UInt16
  private var reassembler = AlfaBluetoothACLReassembler()
  private var queuedPackets: [AlfaBluetoothL2CAPPacket] = []

  init(client: AlfaBluetoothClient, handle: UInt16) {
    self.client = client
    self.handle = handle
  }

  func send(_ payload: Data, channelID: UInt16) throws {
    for packet in try AlfaBluetoothACLReassembler.makeACLPacket(
      handle: handle,
      channelID: channelID,
      payload: payload,
      maximumPayloadLength: 251
    ) {
      try client.writeAclPacket(packet)
    }
  }

  func receive(
    channelID: UInt16,
    timeout: Duration = .seconds(10)
  ) throws -> Data {
    let deadline = ContinuousClock.now + timeout
    while ContinuousClock.now < deadline {
      if try handleQueuedLowEnergySignals() {
        continue
      }
      if let index = queuedPackets.firstIndex(where: {
        $0.channelID == channelID
      }) {
        return queuedPackets.remove(at: index).payload
      }
      do {
        let acl = try client.readAclData()
        for packet in try reassembler.consume(acl)
        where packet.handle == handle {
          queuedPackets.append(packet)
        }
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      }
    }
    throw AlfaBluetoothSMPError.timedOut
  }

  @discardableResult
  private func handleQueuedLowEnergySignals() throws -> Bool {
    guard
      let index = queuedPackets.firstIndex(where: {
        $0.channelID == Self.lowEnergySignalingChannel
      })
    else {
      return false
    }
    let packet = queuedPackets.remove(at: index)
    for signal in try AlfaBluetoothL2CAPSignal.decode(packet.payload) {
      guard
        let parameters =
          AlfaBluetoothLEConnectionParameters.connectionUpdateRequest(
            from: signal
          )
      else {
        try sendCommandReject(identifier: signal.identifier)
        continue
      }
      let accepted = parameters.isValid
      try send(
        AlfaBluetoothLEConnectionParameters.connectionUpdateResponse(
          identifier: signal.identifier,
          accepted: accepted
        ).encoded,
        channelID: Self.lowEnergySignalingChannel
      )
      guard accepted else {
        alfaBluetoothLESignalingLogger.error(
          "Rejected invalid LE connection parameters min=\(parameters.minimumInterval, privacy: .public) max=\(parameters.maximumInterval, privacy: .public) latency=\(parameters.latency, privacy: .public) timeout=\(parameters.supervisionTimeout, privacy: .public)"
        )
        continue
      }
      try client.updateLowEnergyConnection(
        handle: handle,
        parameters: parameters
      )
      alfaBluetoothLESignalingLogger.notice(
        "Accepted LE connection parameters min=\(parameters.minimumInterval, privacy: .public) max=\(parameters.maximumInterval, privacy: .public) latency=\(parameters.latency, privacy: .public) timeout=\(parameters.supervisionTimeout, privacy: .public)"
      )
    }
    return true
  }

  private func sendCommandReject(identifier: UInt8) throws {
    try send(
      AlfaBluetoothL2CAPSignal(
        code: 0x01,
        identifier: identifier,
        data: Data([0, 0])
      ).encoded,
      channelID: Self.lowEnergySignalingChannel
    )
  }
}

final class AlfaBluetoothLEPairer {
  typealias PasskeyHandler = @Sendable (UInt32) -> Void

  private static let securityManagerChannel: UInt16 = 0x0006

  private let client: AlfaBluetoothClient
  private let session: AlfaBluetoothLEFixedChannelSession
  private let connection: AlfaBluetoothConnectionComplete
  private let localAddress: String
  private let passkeyHandler: PasskeyHandler

  static let pairingRequest = Data([
    0x01,
    0x00,
    0x00,
    0x09,
    0x10,
    0x00,
    0x03,
  ])

  init(
    client: AlfaBluetoothClient,
    session: AlfaBluetoothLEFixedChannelSession,
    connection: AlfaBluetoothConnectionComplete,
    localAddress: String,
    passkeyHandler: @escaping PasskeyHandler
  ) {
    self.client = client
    self.session = session
    self.connection = connection
    self.localAddress = localAddress
    self.passkeyHandler = passkeyHandler
  }

  func pair() throws -> AlfaBluetoothLEBond {
    let pairingRequest = Self.pairingRequest
    try sendSMP(pairingRequest)
    let pairingResponse = try receiveSMP(expected: [0x02])
    guard pairingResponse.count == 7,
      (7...16).contains(Int(pairingResponse[4]))
    else {
      throw AlfaBluetoothSMPError.malformedPacket
    }

    let requiresMITM = (pairingRequest[3] | pairingResponse[3]) & 0x04 != 0
    let peerIOCapability = pairingResponse[1]
    let usesPasskey =
      requiresMITM
      && (peerIOCapability == 0x02 || peerIOCapability == 0x04)
    guard !requiresMITM || usesPasskey else {
      throw AlfaBluetoothSMPError.unsupportedAssociationModel
    }
    let passkey: UInt32? = usesPasskey ? try makePasskey() : nil
    if let passkey {
      passkeyHandler(passkey)
    }

    let secureConnections = pairingResponse[3] & 0x08 != 0
    let material: (key: Data, encryptedDiversifier: UInt16, random: UInt64)
    if secureConnections {
      material = (
        try pairSecureConnections(
          pairingRequest: pairingRequest,
          pairingResponse: pairingResponse,
          passkey: passkey
        ),
        0,
        0
      )
    } else {
      material = try pairLegacy(
        pairingRequest: pairingRequest,
        pairingResponse: pairingResponse,
        passkey: passkey
      )
    }

    try client.enableLowEnergyEncryption(
      handle: connection.handle,
      random: material.random,
      encryptedDiversifier: material.encryptedDiversifier,
      longTermKey: material.key
    )
    try waitForEncryption()

    let distributed = try receiveDistributedKeys(
      secureConnections: secureConnections,
      responderKeyDistribution: pairingResponse[6]
    )
    return AlfaBluetoothLEBond(
      longTermKey: distributed.longTermKey ?? material.key,
      encryptedDiversifier:
        distributed.encryptedDiversifier ?? material.encryptedDiversifier,
      random: distributed.random ?? material.random,
      secureConnections: secureConnections,
      identityResolvingKey: distributed.identityResolvingKey,
      identityAddress: distributed.identityAddress,
      identityAddressType: distributed.identityAddressType
    )
  }

  func restoreEncryption(using bond: AlfaBluetoothLEBond) throws {
    try client.enableLowEnergyEncryption(
      handle: connection.handle,
      random: bond.random,
      encryptedDiversifier: bond.encryptedDiversifier,
      longTermKey: bond.longTermKey
    )
    try waitForEncryption()
  }

  private func pairSecureConnections(
    pairingRequest: Data,
    pairingResponse: Data,
    passkey: UInt32?
  ) throws -> Data {
    let localPublicKey = try client.readLocalP256PublicKey()
    try sendSMP(Data([0x0c]) + localPublicKey)
    let peerPublicKeyPacket = try receiveSMP(expected: [0x0c])
    guard peerPublicKeyPacket.count == 65 else {
      throw AlfaBluetoothSMPError.malformedPacket
    }
    let peerPublicKey = Data(peerPublicKeyPacket.dropFirst())
    guard peerPublicKey != localPublicKey else {
      throw AlfaBluetoothSMPError.dhKeyCheckFailed
    }
    let dhKey = try client.generateDHKey(peerPublicKey: peerPublicKey)

    let localX = Data(localPublicKey.prefix(32))
    let peerX = Data(peerPublicKey.prefix(32))
    let localNonce: Data
    let peerNonce: Data
    if let passkey {
      var finalLocalNonce = Data()
      var finalPeerNonce = Data()
      for round in 0..<20 {
        let local = try AlfaBluetoothSMPCrypto.random(count: 16)
        let passkeyBit = UInt8((passkey >> UInt32(round)) & 1)
        let z = 0x80 | passkeyBit
        let localConfirm = try AlfaBluetoothSMPCrypto.f4(
          u: localX,
          v: peerX,
          x: local,
          z: z
        )
        try sendSMP(Data([0x03]) + localConfirm)
        let peerConfirmPacket = try receiveSMP(expected: [0x03])
        guard peerConfirmPacket.count == 17 else {
          throw AlfaBluetoothSMPError.malformedPacket
        }
        try sendSMP(Data([0x04]) + local)
        let peerRandomPacket = try receiveSMP(expected: [0x04])
        guard peerRandomPacket.count == 17 else {
          throw AlfaBluetoothSMPError.malformedPacket
        }
        let peer = Data(peerRandomPacket.dropFirst())
        let expected = try AlfaBluetoothSMPCrypto.f4(
          u: peerX,
          v: localX,
          x: peer,
          z: z
        )
        guard Data(peerConfirmPacket.dropFirst()) == expected else {
          throw AlfaBluetoothSMPError.confirmationFailed
        }
        finalLocalNonce = local
        finalPeerNonce = peer
      }
      localNonce = finalLocalNonce
      peerNonce = finalPeerNonce
    } else {
      let peerConfirmPacket = try receiveSMP(expected: [0x03])
      guard peerConfirmPacket.count == 17 else {
        throw AlfaBluetoothSMPError.malformedPacket
      }
      let local = try AlfaBluetoothSMPCrypto.random(count: 16)
      try sendSMP(Data([0x04]) + local)
      let peerRandomPacket = try receiveSMP(expected: [0x04])
      guard peerRandomPacket.count == 17 else {
        throw AlfaBluetoothSMPError.malformedPacket
      }
      let peer = Data(peerRandomPacket.dropFirst())
      let expected = try AlfaBluetoothSMPCrypto.f4(
        u: peerX,
        v: localX,
        x: peer,
        z: 0
      )
      guard Data(peerConfirmPacket.dropFirst()) == expected else {
        throw AlfaBluetoothSMPError.confirmationFailed
      }
      localNonce = local
      peerNonce = peer
    }

    let localAddressData = try addressWithType(
      localAddress,
      type: 0
    )
    let peerAddressData = try addressWithType(
      connection.address,
      type: connection.addressType & 0x01
    )
    let keys = try AlfaBluetoothSMPCrypto.f5(
      dhKey: dhKey,
      nonce1: localNonce,
      nonce2: peerNonce,
      address1: localAddressData,
      address2: peerAddressData
    )
    var r = Data(repeating: 0, count: 16)
    if let passkey {
      r[0] = UInt8(truncatingIfNeeded: passkey)
      r[1] = UInt8(truncatingIfNeeded: passkey >> 8)
      r[2] = UInt8(truncatingIfNeeded: passkey >> 16)
      r[3] = UInt8(truncatingIfNeeded: passkey >> 24)
    }
    let localCheck = try AlfaBluetoothSMPCrypto.f6(
      key: keys.macKey,
      nonce1: localNonce,
      nonce2: peerNonce,
      r: r,
      ioCapability: Data(pairingRequest[1...3]),
      address1: localAddressData,
      address2: peerAddressData
    )
    try sendSMP(Data([0x0d]) + localCheck)
    let peerCheckPacket = try receiveSMP(expected: [0x0d])
    guard peerCheckPacket.count == 17 else {
      throw AlfaBluetoothSMPError.malformedPacket
    }
    let expectedPeerCheck = try AlfaBluetoothSMPCrypto.f6(
      key: keys.macKey,
      nonce1: peerNonce,
      nonce2: localNonce,
      r: r,
      ioCapability: Data(pairingResponse[1...3]),
      address1: peerAddressData,
      address2: localAddressData
    )
    guard Data(peerCheckPacket.dropFirst()) == expectedPeerCheck else {
      throw AlfaBluetoothSMPError.dhKeyCheckFailed
    }
    return keys.longTermKey
  }

  private func pairLegacy(
    pairingRequest: Data,
    pairingResponse: Data,
    passkey: UInt32?
  ) throws -> (key: Data, encryptedDiversifier: UInt16, random: UInt64) {
    var temporaryKey = Data(repeating: 0, count: 16)
    if let passkey {
      temporaryKey[0] = UInt8(truncatingIfNeeded: passkey)
      temporaryKey[1] = UInt8(truncatingIfNeeded: passkey >> 8)
      temporaryKey[2] = UInt8(truncatingIfNeeded: passkey >> 16)
      temporaryKey[3] = UInt8(truncatingIfNeeded: passkey >> 24)
    }
    let localAddressBytes = try wireAddress(localAddress)
    let peerAddressBytes = try wireAddress(connection.address)
    let localRandom = try AlfaBluetoothSMPCrypto.random(count: 16)
    let localConfirm = try AlfaBluetoothSMPCrypto.c1(
      key: temporaryKey,
      random: localRandom,
      pairingRequest: pairingRequest,
      pairingResponse: pairingResponse,
      initiatorAddressType: 0,
      initiatorAddress: localAddressBytes,
      responderAddressType: connection.addressType & 0x01,
      responderAddress: peerAddressBytes
    )
    try sendSMP(Data([0x03]) + localConfirm)
    let peerConfirmPacket = try receiveSMP(expected: [0x03])
    guard peerConfirmPacket.count == 17 else {
      throw AlfaBluetoothSMPError.malformedPacket
    }
    try sendSMP(Data([0x04]) + localRandom)
    let peerRandomPacket = try receiveSMP(expected: [0x04])
    guard peerRandomPacket.count == 17 else {
      throw AlfaBluetoothSMPError.malformedPacket
    }
    let peerRandom = Data(peerRandomPacket.dropFirst())
    let expectedPeerConfirm = try AlfaBluetoothSMPCrypto.c1(
      key: temporaryKey,
      random: peerRandom,
      pairingRequest: pairingRequest,
      pairingResponse: pairingResponse,
      initiatorAddressType: 0,
      initiatorAddress: localAddressBytes,
      responderAddressType: connection.addressType & 0x01,
      responderAddress: peerAddressBytes
    )
    guard Data(peerConfirmPacket.dropFirst()) == expectedPeerConfirm else {
      throw AlfaBluetoothSMPError.confirmationFailed
    }
    let shortTermKey = try AlfaBluetoothSMPCrypto.s1(
      key: temporaryKey,
      responderRandom: peerRandom,
      initiatorRandom: localRandom
    )
    return (shortTermKey, 0, 0)
  }

  private func waitForEncryption() throws {
    let deadline = ContinuousClock.now + .seconds(20)
    while ContinuousClock.now < deadline {
      do {
        let event = try client.nextEvent()
        guard let security = AlfaBluetoothClient.parseSecurityEvent(event)
        else {
          continue
        }
        switch security {
        case .encryptionChanged(let status, let handle, let enabled)
        where handle == connection.handle:
          guard status == 0, enabled else {
            throw AlfaBluetoothSMPError.encryptionFailed(status)
          }
          return
        case .encryptionKeyRefreshed(let status, let handle)
        where handle == connection.handle:
          guard status == 0 else {
            throw AlfaBluetoothSMPError.encryptionFailed(status)
          }
          return
        case .disconnectionComplete(let status, let handle, let reason)
        where handle == connection.handle:
          guard status == 0 else {
            throw AlfaBluetoothSMPError.encryptionFailed(status)
          }
          throw AlfaBluetoothSMPError.linkDisconnected(reason)
        default:
          continue
        }
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      }
    }
    throw AlfaBluetoothSMPError.timedOut
  }

  private struct DistributedKeys {
    var longTermKey: Data?
    var encryptedDiversifier: UInt16?
    var random: UInt64?
    var identityResolvingKey: Data?
    var identityAddress: String?
    var identityAddressType: UInt8?
  }

  private func receiveDistributedKeys(
    secureConnections: Bool,
    responderKeyDistribution: UInt8
  ) throws -> DistributedKeys {
    let needsEncryptionKey =
      !secureConnections
      && responderKeyDistribution & 0x01 != 0
    let needsIdentityKey = responderKeyDistribution & 0x02 != 0
    guard needsEncryptionKey || needsIdentityKey else {
      return DistributedKeys()
    }
    var keys = DistributedKeys()
    let deadline = ContinuousClock.now + .seconds(5)
    while ContinuousClock.now < deadline {
      if (!needsEncryptionKey
        || (keys.longTermKey != nil && keys.random != nil))
        && (!needsIdentityKey
          || (keys.identityResolvingKey != nil
            && keys.identityAddress != nil))
      {
        break
      }
      let remaining = deadline - ContinuousClock.now
      let packet: Data
      do {
        packet = try session.receive(
          channelID: Self.securityManagerChannel,
          timeout: remaining
        )
      } catch AlfaBluetoothSMPError.timedOut {
        break
      }
      switch packet.first {
      case 0x06 where packet.count == 17:
        keys.longTermKey = Data(packet.dropFirst())
      case 0x07 where packet.count == 11:
        let value = [UInt8](packet)
        keys.encryptedDiversifier = Self.uint16(value, at: 1)
        keys.random = Self.uint64(value, at: 3)
      case 0x08 where packet.count == 17:
        keys.identityResolvingKey = Data(packet.dropFirst())
      case 0x09 where packet.count == 8:
        keys.identityAddressType = packet[1]
        keys.identityAddress = Self.formatWireAddress(
          Data(packet.dropFirst(2))
        )
      case 0x05:
        throw AlfaBluetoothSMPError.pairingRejected(
          packet.count > 1 ? packet[1] : UInt8.max
        )
      default:
        continue
      }
    }
    return keys
  }

  private func makePasskey() throws -> UInt32 {
    let bytes = [UInt8](try AlfaBluetoothSMPCrypto.random(count: 4))
    let value =
      UInt32(bytes[0]) | (UInt32(bytes[1]) << 8)
      | (UInt32(bytes[2]) << 16) | (UInt32(bytes[3]) << 24)
    return value % 1_000_000
  }

  private func sendSMP(_ packet: Data) throws {
    try session.send(packet, channelID: Self.securityManagerChannel)
  }

  private func receiveSMP(expected: Set<UInt8>) throws -> Data {
    let deadline = ContinuousClock.now + .seconds(30)
    while ContinuousClock.now < deadline {
      let packet = try session.receive(
        channelID: Self.securityManagerChannel,
        timeout: deadline - ContinuousClock.now
      )
      guard let code = packet.first else {
        throw AlfaBluetoothSMPError.malformedPacket
      }
      if code == 0x05 {
        throw AlfaBluetoothSMPError.pairingRejected(
          packet.count > 1 ? packet[1] : UInt8.max
        )
      }
      if expected.contains(code) {
        return packet
      }
    }
    throw AlfaBluetoothSMPError.timedOut
  }

  private func addressWithType(
    _ address: String,
    type: UInt8
  ) throws -> Data {
    var result = try wireAddress(address)
    result.append(type)
    return result
  }

  private func wireAddress(_ address: String) throws -> Data {
    let parts = address.split(separator: ":")
    guard parts.count == 6 else {
      throw AlfaBluetoothSMPError.malformedPacket
    }
    let bytes = try parts.map { part -> UInt8 in
      guard let value = UInt8(part, radix: 16) else {
        throw AlfaBluetoothSMPError.malformedPacket
      }
      return value
    }
    return Data(bytes.reversed())
  }

  private static func formatWireAddress(_ address: Data) -> String? {
    guard address.count == 6 else {
      return nil
    }
    return address.reversed().map { String(format: "%02X", $0) }
      .joined(separator: ":")
  }

  private static func uint16(_ bytes: [UInt8], at offset: Int) -> UInt16 {
    UInt16(bytes[offset]) | (UInt16(bytes[offset + 1]) << 8)
  }

  private static func uint64(_ bytes: [UInt8], at offset: Int) -> UInt64 {
    var value: UInt64 = 0
    for index in 0..<8 {
      value |= UInt64(bytes[offset + index]) << UInt64(index * 8)
    }
    return value
  }
}

struct AlfaBluetoothLEBondStore: Sendable {
  private static let service =
    "com.MohallabKanan.AlfaMacDriver.BluetoothLEBond"

  func save(_ bond: AlfaBluetoothLEBond, address: String) throws {
    let data = try PropertyListEncoder().encode(bond)
    let query = baseQuery(address: address)
    let attributes = [kSecValueData as String: data]
    let updateStatus = SecItemUpdate(
      query as CFDictionary,
      attributes as CFDictionary
    )
    if updateStatus == errSecItemNotFound {
      var insertion = query
      insertion[kSecValueData as String] = data
      insertion[kSecAttrAccessible as String] =
        kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly
      let status = SecItemAdd(insertion as CFDictionary, nil)
      guard status == errSecSuccess else {
        throw IOKitBluetoothControlTransportError.requestFailed(
          selector: 0,
          result: status
        )
      }
    } else if updateStatus != errSecSuccess {
      throw IOKitBluetoothControlTransportError.requestFailed(
        selector: 0,
        result: updateStatus
      )
    }
    if let identityAddress = bond.identityAddress,
      identityAddress != address
    {
      try save(bond, address: identityAddress)
    }
  }

  func load(address: String) throws -> AlfaBluetoothLEBond? {
    var query = baseQuery(address: address)
    query[kSecReturnData as String] = true
    query[kSecMatchLimit as String] = kSecMatchLimitOne
    var result: CFTypeRef?
    let status = SecItemCopyMatching(query as CFDictionary, &result)
    if status == errSecItemNotFound {
      return nil
    }
    guard status == errSecSuccess, let data = result as? Data else {
      throw IOKitBluetoothControlTransportError.requestFailed(
        selector: 0,
        result: status
      )
    }
    return try PropertyListDecoder().decode(
      AlfaBluetoothLEBond.self,
      from: data
    )
  }

  func remove(address: String) throws {
    let status = SecItemDelete(baseQuery(address: address) as CFDictionary)
    guard status == errSecSuccess || status == errSecItemNotFound else {
      throw IOKitBluetoothControlTransportError.requestFailed(
        selector: 0,
        result: status
      )
    }
  }

  private func baseQuery(address: String) -> [String: Any] {
    [
      kSecClass as String: kSecClassGenericPassword,
      kSecAttrService as String: Self.service,
      kSecAttrAccount as String: address.uppercased(),
    ]
  }
}
