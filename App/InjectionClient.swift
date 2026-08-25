import Foundation

enum AlfaTxPhyMode: UInt8, Sendable {
  case cck = 0
  case ofdm = 1
  case ht = 2
  case vht = 3
  case heSu = 4
  case heExtendedSu = 5
  case heTriggerBased = 6
  case heMu = 7
}

enum AlfaTxBandwidth: UInt8, Sendable {
  case mhz20 = 0
  case mhz40 = 1
  case mhz80 = 2
}

enum AlfaTxGuardInterval: UInt8, Sendable {
  case ns400 = 0
  case ns800 = 1
  case ns1600 = 2
  case ns3200 = 3
}

enum AlfaTxQueue: UInt8, Sendable {
  case background = 0
  case bestEffort = 1
  case video = 2
  case voice = 3
}

struct AlfaTxRate: Equatable, Sendable {
  let mode: AlfaTxPhyMode
  let index: UInt8
  let spatialStreams: UInt8
}

struct AlfaInjectionOptions: Equatable, Sendable {
  let channel: AlfaRadioChannel
  let rate: AlfaTxRate
  var bandwidth: AlfaTxBandwidth = .mhz20
  var guardInterval: AlfaTxGuardInterval = .ns800
  var retryLimit: UInt8 = 0
  var packetIdentifier: UInt8 = 3
  var heLtf: UInt8 = 0
  var requestAcknowledgement = false
  var requestTxStatus = true
  var preserveSequenceNumber = true
  var ldpc = false
  var stbc = false
  var protectExchange = false
  var dynamicBandwidth = false
}

struct AlfaInjectionReceipt: Equatable, Sendable {
  let packetIdentifier: UInt8
  let queue: AlfaTxQueue
  let usbPacketLength: UInt32
  let submissionSequence: UInt64
}

struct AlfaInjectionStatistics: Equatable, Sendable {
  let submissions: UInt64
  let failures: UInt64
  let lastUsbPacketLength: UInt32
  let lastError: Int32
  let lastPacketIdentifier: UInt8
  let lastQueue: AlfaTxQueue
}

struct AlfaTxStatus: Equatable, Sendable {
  let packetIdentifier: UInt16
  let finalRate: UInt16
  let timestampMicroseconds: UInt32
  let airtimeMicroseconds: UInt16
  let queue: UInt8
  let state: UInt8
  let transmissionCount: UInt8
  let finalBandwidth: UInt8
  let finalGuardInterval: UInt8
  let wirelessClientIndex: UInt16
  let acknowledged: Bool
  let ampdu: Bool
  let blockAckError: Bool
  let sequence: UInt64
}

enum AlfaInjectionClientError: Error, Equatable {
  case invalidFrameLength(Int)
  case invalidRetryLimit(UInt8)
  case invalidPacketIdentifier(UInt8)
  case invalidHeLtf(UInt8)
  case invalidResponseLength(Int)
  case unsupportedVersion(UInt32)
  case invalidQueue(UInt8)
  case malformedResponse
}

struct AlfaInjectionClient {
  static let maximumFrameLength = 11_454

  private enum Selector {
    static let submit: UInt32 = 24
    static let statistics: UInt32 = 25
    static let txStatus: UInt32 = 27
  }

  private let transport: any AlfaFirmwareControlTransport

  init(transport: any AlfaFirmwareControlTransport) {
    self.transport = transport
  }

  func inject(
    frame: Data,
    options: AlfaInjectionOptions
  ) throws -> AlfaInjectionReceipt {
    guard frame.count >= 2, frame.count <= Self.maximumFrameLength else {
      throw AlfaInjectionClientError.invalidFrameLength(frame.count)
    }
    guard options.retryLimit <= 31 else {
      throw AlfaInjectionClientError.invalidRetryLimit(options.retryLimit)
    }
    guard options.packetIdentifier >= (options.requestTxStatus ? 3 : 1),
      options.packetIdentifier <= 127
    else {
      throw AlfaInjectionClientError.invalidPacketIdentifier(
        options.packetIdentifier
      )
    }
    guard options.heLtf <= 2 else {
      throw AlfaInjectionClientError.invalidHeLtf(options.heLtf)
    }

    var flags: UInt8 = 0
    flags |= options.requestAcknowledgement ? 1 << 0 : 0
    flags |= options.requestTxStatus ? 1 << 1 : 0
    flags |= options.preserveSequenceNumber ? 1 << 2 : 0
    flags |= options.ldpc ? 1 << 3 : 0
    flags |= options.stbc ? 1 << 4 : 0
    flags |= options.protectExchange ? 1 << 5 : 0
    flags |= options.dynamicBandwidth ? 1 << 6 : 0

    var request = Data()
    request.appendLittleEndianInjection(UInt32(1))
    request.appendLittleEndianInjection(options.channel.number)
    request.append(options.channel.band.rawValue)
    request.append(options.rate.mode.rawValue)
    request.append(options.rate.index)
    request.append(options.rate.spatialStreams)
    request.append(options.bandwidth.rawValue)
    request.append(options.guardInterval.rawValue)
    request.append(options.retryLimit)
    request.append(options.packetIdentifier)
    request.append(options.heLtf)
    request.append(flags)
    request.appendLittleEndianInjection(UInt16(frame.count))
    request.append(contentsOf: repeatElement(UInt8(0), count: 6))
    request.append(frame)

    let response = try transport.call(
      selector: Selector.submit,
      input: request,
      outputSize: 24
    )
    return try Self.decodeReceipt(response)
  }

  func statistics() throws -> AlfaInjectionStatistics {
    let response = try transport.call(
      selector: Selector.statistics,
      input: Data(),
      outputSize: 40
    )
    guard response.count == 40 else {
      throw AlfaInjectionClientError.invalidResponseLength(response.count)
    }
    let bytes = [UInt8](response)
    try Self.validateVersion(bytes)
    guard bytes.readUInt32Injection(at: 4) == 6,
      let queue = AlfaTxQueue(rawValue: bytes[33]),
      bytes[34...39].allSatisfy({ $0 == 0 })
    else {
      throw AlfaInjectionClientError.malformedResponse
    }
    return AlfaInjectionStatistics(
      submissions: bytes.readUInt64Injection(at: 8),
      failures: bytes.readUInt64Injection(at: 16),
      lastUsbPacketLength: bytes.readUInt32Injection(at: 24),
      lastError: Int32(bitPattern: bytes.readUInt32Injection(at: 28)),
      lastPacketIdentifier: bytes[32],
      lastQueue: queue
    )
  }

  func txStatus(packetIdentifier: UInt8) throws -> AlfaTxStatus? {
    guard packetIdentifier >= 3, packetIdentifier <= 127 else {
      throw AlfaInjectionClientError.invalidPacketIdentifier(
        packetIdentifier
      )
    }
    var request = Data()
    request.appendLittleEndianInjection(UInt32(1))
    request.append(packetIdentifier)
    request.append(contentsOf: repeatElement(UInt8(0), count: 3))

    let response = try transport.call(
      selector: Selector.txStatus,
      input: request,
      outputSize: 40
    )
    guard response.count == 40 else {
      throw AlfaInjectionClientError.invalidResponseLength(response.count)
    }
    let bytes = [UInt8](response)
    try Self.validateVersion(bytes)
    guard bytes[4] <= 1 else {
      throw AlfaInjectionClientError.malformedResponse
    }
    if bytes[4] == 0 {
      guard bytes[5...39].allSatisfy({ $0 == 0 }) else {
        throw AlfaInjectionClientError.malformedResponse
      }
      return nil
    }
    guard bytes[5] <= 1,
      bytes.readUInt16Injection(at: 8) == UInt16(packetIdentifier),
      bytes[21] == 0,
      bytes[32] & ~UInt8(0x03) == 0,
      bytes[33...39].allSatisfy({ $0 == 0 }),
      bytes.readUInt64Injection(at: 24) != 0
    else {
      throw AlfaInjectionClientError.malformedResponse
    }
    return AlfaTxStatus(
      packetIdentifier: bytes.readUInt16Injection(at: 8),
      finalRate: bytes.readUInt16Injection(at: 10),
      timestampMicroseconds: bytes.readUInt32Injection(at: 12),
      airtimeMicroseconds: bytes.readUInt16Injection(at: 16),
      queue: bytes[18],
      state: bytes[6],
      transmissionCount: bytes[7],
      finalBandwidth: bytes[19],
      finalGuardInterval: bytes[20],
      wirelessClientIndex: bytes.readUInt16Injection(at: 22),
      acknowledged: bytes[5] == 1,
      ampdu: bytes[32] & 1 != 0,
      blockAckError: bytes[32] & 2 != 0,
      sequence: bytes.readUInt64Injection(at: 24)
    )
  }

  private static func decodeReceipt(_ response: Data) throws
    -> AlfaInjectionReceipt
  {
    guard response.count == 24 else {
      throw AlfaInjectionClientError.invalidResponseLength(response.count)
    }
    let bytes = [UInt8](response)
    try validateVersion(bytes)
    guard let queue = AlfaTxQueue(rawValue: bytes[5]) else {
      throw AlfaInjectionClientError.invalidQueue(bytes[5])
    }
    guard bytes[6] == 0, bytes[7] == 0,
      bytes[12...15].allSatisfy({ $0 == 0 })
    else {
      throw AlfaInjectionClientError.malformedResponse
    }
    return AlfaInjectionReceipt(
      packetIdentifier: bytes[4],
      queue: queue,
      usbPacketLength: bytes.readUInt32Injection(at: 8),
      submissionSequence: bytes.readUInt64Injection(at: 16)
    )
  }

  private static func validateVersion(_ bytes: [UInt8]) throws {
    let version = bytes.readUInt32Injection(at: 0)
    guard version == 1 else {
      throw AlfaInjectionClientError.unsupportedVersion(version)
    }
  }
}

extension Data {
  fileprivate mutating func appendLittleEndianInjection<T: FixedWidthInteger>(
    _ value: T
  ) {
    var littleEndian = value.littleEndian
    Swift.withUnsafeBytes(of: &littleEndian) { append(contentsOf: $0) }
  }
}

extension [UInt8] {
  fileprivate func readUInt16Injection(at offset: Int) -> UInt16 {
    UInt16(self[offset]) | (UInt16(self[offset + 1]) << 8)
  }

  fileprivate func readUInt32Injection(at offset: Int) -> UInt32 {
    UInt32(self[offset])
      | (UInt32(self[offset + 1]) << 8)
      | (UInt32(self[offset + 2]) << 16)
      | (UInt32(self[offset + 3]) << 24)
  }

  fileprivate func readUInt64Injection(at offset: Int) -> UInt64 {
    var value: UInt64 = 0
    for index in 0..<8 {
      value |= UInt64(self[offset + index]) << UInt64(index * 8)
    }
    return value
  }
}
