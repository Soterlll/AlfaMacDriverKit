import Foundation

enum AlfaBluetoothA2DPError: LocalizedError, Equatable {
  case malformedSignalingPacket
  case fragmentedSignalingPacket
  case transactionMismatch
  case commandRejected(signal: UInt8, error: UInt8)
  case audioSinkNotFound
  case codecNotSupported
  case encoderInitializationFailed
  case encodingFailed

  var errorDescription: String? {
    switch self {
    case .malformedSignalingPacket:
      "The headset returned a malformed AVDTP signaling packet."
    case .fragmentedSignalingPacket:
      "The headset fragmented an AVDTP response that exceeds the supported signaling MTU."
    case .transactionMismatch:
      "The headset returned an AVDTP response for a different transaction."
    case .commandRejected(let signal, let error):
      "The headset rejected AVDTP signal 0x\(String(signal, radix: 16)) with error 0x\(String(error, radix: 16))."
    case .audioSinkNotFound:
      "The connected device does not expose an available A2DP audio sink."
    case .codecNotSupported:
      "The headset does not expose a compatible SBC or AAC codec configuration."
    case .encoderInitializationFailed:
      "The SBC audio encoder could not be initialized."
    case .encodingFailed:
      "The SBC audio encoder rejected a PCM audio frame."
    }
  }
}

extension Data {
  fileprivate mutating func appendBigEndian(_ value: UInt16) {
    append(UInt8(value >> 8))
    append(UInt8(truncatingIfNeeded: value))
  }

  fileprivate mutating func appendBigEndian(_ value: UInt32) {
    append(UInt8(value >> 24))
    append(UInt8(truncatingIfNeeded: value >> 16))
    append(UInt8(truncatingIfNeeded: value >> 8))
    append(UInt8(truncatingIfNeeded: value))
  }
}

enum AlfaBluetoothPCMVolume {
  static func linearGain(decibels: Float32) -> Float32 {
    let gain = Float32(pow(10.0, Double(decibels) / 20.0))
    return min(max(gain, 0), 1)
  }

  static func apply(to pcm: Data, gain: Float32) -> Data {
    let effectiveGain = min(max(gain, 0), 1)
    guard effectiveGain < 1 else {
      return pcm
    }
    guard effectiveGain > 0 else {
      return Data(count: pcm.count)
    }

    var adjusted = pcm
    adjusted.withUnsafeMutableBytes { bytes in
      let samples = bytes.bindMemory(to: Int16.self)
      for index in samples.indices {
        let value = (Float32(samples[index]) * effectiveGain).rounded()
        samples[index] = Int16(clamping: Int(value))
      }
    }
    return adjusted
  }
}

final class AlfaBluetoothSBCEncoder {
  private let encoder: OpaquePointer

  let codeSize: Int
  let frameLength: Int

  init(configuration: AlfaBluetoothSBCConfiguration) throws {
    guard
      let encoder = AlfaSBCEncoderCreate(
        configuration.frequency,
        configuration.channelMode,
        configuration.blockLength,
        configuration.subbands,
        configuration.allocation,
        configuration.bitpool
      )
    else {
      throw AlfaBluetoothA2DPError.encoderInitializationFailed
    }
    self.encoder = encoder
    codeSize = Int(AlfaSBCEncoderCodeSize(encoder))
    frameLength = Int(AlfaSBCEncoderFrameLength(encoder))
    guard codeSize > 0, frameLength > 0 else {
      AlfaSBCEncoderDestroy(encoder)
      throw AlfaBluetoothA2DPError.encoderInitializationFailed
    }
  }

  deinit {
    AlfaSBCEncoderDestroy(encoder)
  }

  func encode(_ pcm: Data) throws -> (consumed: Int, frame: Data) {
    guard pcm.count >= codeSize else {
      throw AlfaBluetoothA2DPError.encodingFailed
    }
    var output = Data(count: frameLength)
    let outputCapacity = output.count
    var consumed = 0
    var written = 0
    let result = pcm.withUnsafeBytes { inputBytes in
      output.withUnsafeMutableBytes { outputBytes in
        AlfaSBCEncoderEncode(
          encoder,
          inputBytes.baseAddress,
          pcm.count,
          outputBytes.baseAddress,
          outputCapacity,
          &consumed,
          &written
        )
      }
    }
    guard result == 0, consumed == codeSize, written == frameLength else {
      throw AlfaBluetoothA2DPError.encodingFailed
    }
    return (consumed, output)
  }
}

final class AlfaBluetoothSBCMediaSender: @unchecked Sendable {
  struct Snapshot: Sendable {
    let packetCount: UInt64
    let frameCount: UInt64
    let payloadBytes: UInt64
  }

  private let session: AlfaBluetoothClassicL2CAPSession
  private let channel: AlfaBluetoothL2CAPChannel
  private let encoder: AlfaBluetoothSBCEncoder
  private let samplesPerFrame: UInt32
  private let maximumFramesPerPacket: Int
  private var pendingPCM = Data()
  private var sequenceNumber: UInt16 = 0
  private var timestamp: UInt32 = 0
  private let synchronizationSource: UInt32
  private let statisticsLock = NSLock()
  private var packetCount: UInt64 = 0
  private var encodedFrameCount: UInt64 = 0
  private var payloadBytes: UInt64 = 0

  init(
    session: AlfaBluetoothClassicL2CAPSession,
    channel: AlfaBluetoothL2CAPChannel,
    configuration: AlfaBluetoothSBCConfiguration,
    synchronizationSource: UInt32 = 0x414c_4641
  ) throws {
    self.session = session
    self.channel = channel
    let encoder = try AlfaBluetoothSBCEncoder(configuration: configuration)
    self.encoder = encoder
    samplesPerFrame = configuration.blockLength == 0x10 ? 128 : 0
    maximumFramesPerPacket = max(
      1,
      min(15, (Int(channel.mtu) - 13) / encoder.frameLength)
    )
    self.synchronizationSource = synchronizationSource
  }

  func append(pcm: Data) throws {
    pendingPCM.append(pcm)
    let packetCodeSize = encoder.codeSize * maximumFramesPerPacket
    while pendingPCM.count >= packetCodeSize {
      var frames: [Data] = []
      while frames.count < maximumFramesPerPacket,
        pendingPCM.count >= encoder.codeSize
      {
        let encoded = try encoder.encode(pendingPCM)
        pendingPCM.removeFirst(encoded.consumed)
        frames.append(encoded.frame)
      }
      try send(frames: frames)
    }
  }

  func snapshot() -> Snapshot {
    statisticsLock.lock()
    defer { statisticsLock.unlock() }
    return Snapshot(
      packetCount: packetCount,
      frameCount: encodedFrameCount,
      payloadBytes: payloadBytes
    )
  }

  private func send(frames: [Data]) throws {
    guard !frames.isEmpty else {
      return
    }
    var packet = Data([0x80, 0x60])
    packet.appendBigEndian(sequenceNumber)
    packet.appendBigEndian(timestamp)
    packet.appendBigEndian(synchronizationSource)
    packet.append(UInt8(frames.count))
    for frame in frames {
      packet.append(frame)
    }
    try session.send(packet, on: channel, flushable: true)
    statisticsLock.lock()
    packetCount &+= 1
    encodedFrameCount &+= UInt64(frames.count)
    payloadBytes &+= UInt64(packet.count)
    statisticsLock.unlock()
    sequenceNumber &+= 1
    timestamp &+= samplesPerFrame * UInt32(frames.count)
  }
}

struct AlfaBluetoothAVDTPEndpoint: Equatable, Sendable {
  let seid: UInt8
  let inUse: Bool
  let mediaType: UInt8
  let isSink: Bool
}

struct AlfaBluetoothA2DPCodecCapability: Equatable, Sendable {
  let mediaType: UInt8
  let codecType: UInt8
  let information: Data
}

struct AlfaBluetoothA2DPSink: Equatable, Sendable {
  let endpoint: AlfaBluetoothAVDTPEndpoint
  let codecs: [AlfaBluetoothA2DPCodecCapability]
  let supportsDelayReporting: Bool
}

struct AlfaBluetoothSBCConfiguration: Equatable, Sendable {
  let frequency: UInt8
  let channelMode: UInt8
  let blockLength: UInt8
  let subbands: UInt8
  let allocation: UInt8
  let bitpool: UInt8

  var sampleRate: Double {
    switch frequency {
    case 0x10:
      48_000
    case 0x20:
      44_100
    case 0x40:
      32_000
    default:
      16_000
    }
  }

  var codecInformation: Data {
    Data([
      frequency | channelMode,
      blockLength | subbands | allocation,
      bitpool,
      bitpool,
    ])
  }

  static func best(
    supported information: Data
  ) -> AlfaBluetoothSBCConfiguration? {
    let bytes = [UInt8](information)
    guard bytes.count == 4 else {
      return nil
    }
    let frequency: UInt8
    if bytes[0] & 0x10 != 0 {
      frequency = 0x10
    } else if bytes[0] & 0x20 != 0 {
      frequency = 0x20
    } else {
      return nil
    }
    let channelMode: UInt8
    if bytes[0] & 0x01 != 0 {
      channelMode = 0x01
    } else if bytes[0] & 0x02 != 0 {
      channelMode = 0x02
    } else {
      return nil
    }
    guard bytes[1] & 0x10 != 0, bytes[1] & 0x04 != 0 else {
      return nil
    }
    let allocation: UInt8 = bytes[1] & 0x01 != 0 ? 0x01 : 0x02
    let maximumBitpool = min(bytes[3], frequency == 0x10 ? 51 : 53)
    let minimumBitpool = max(bytes[2], 2)
    guard minimumBitpool <= maximumBitpool else {
      return nil
    }
    let selectedBitpool = maximumBitpool
    return Self(
      frequency: frequency,
      channelMode: channelMode,
      blockLength: 0x10,
      subbands: 0x04,
      allocation: allocation,
      bitpool: selectedBitpool
    )
  }
}

enum AlfaBluetoothAVDTP {
  static let psm: UInt16 = 0x0019
  static let discover: UInt8 = 0x01
  static let getCapabilities: UInt8 = 0x02
  static let setConfiguration: UInt8 = 0x03
  static let open: UInt8 = 0x06
  static let start: UInt8 = 0x07
  static let close: UInt8 = 0x08
  static let abort: UInt8 = 0x0a
  static let delayReport: UInt8 = 0x0d

  static func command(
    transaction: UInt8,
    signal: UInt8,
    payload: Data = Data()
  ) -> Data {
    var packet = Data([
      (transaction & 0x0f) << 4,
      signal & 0x3f,
    ])
    packet.append(payload)
    return packet
  }

  static func accept(
    transaction: UInt8,
    signal: UInt8,
    payload: Data = Data()
  ) -> Data {
    var packet = Data([
      ((transaction & 0x0f) << 4) | 0x02,
      signal & 0x3f,
    ])
    packet.append(payload)
    return packet
  }

  static func parseEndpoints(_ payload: Data) throws
    -> [AlfaBluetoothAVDTPEndpoint]
  {
    let bytes = [UInt8](payload)
    guard bytes.count.isMultiple(of: 2) else {
      throw AlfaBluetoothA2DPError.malformedSignalingPacket
    }
    return stride(from: 0, to: bytes.count, by: 2).map { offset in
      AlfaBluetoothAVDTPEndpoint(
        seid: bytes[offset] >> 2,
        inUse: bytes[offset] & 0x02 != 0,
        mediaType: bytes[offset + 1] >> 4,
        isSink: bytes[offset + 1] & 0x08 != 0
      )
    }
  }

  static func parseCapabilities(
    _ payload: Data
  ) throws -> ([AlfaBluetoothA2DPCodecCapability], Bool) {
    let bytes = [UInt8](payload)
    var offset = 0
    var codecs: [AlfaBluetoothA2DPCodecCapability] = []
    var delayReporting = false
    while offset < bytes.count {
      guard offset + 2 <= bytes.count else {
        throw AlfaBluetoothA2DPError.malformedSignalingPacket
      }
      let category = bytes[offset]
      let length = Int(bytes[offset + 1])
      offset += 2
      guard offset + length <= bytes.count else {
        throw AlfaBluetoothA2DPError.malformedSignalingPacket
      }
      let value = Array(bytes[offset..<(offset + length)])
      if category == 0x07 {
        guard value.count >= 2 else {
          throw AlfaBluetoothA2DPError.malformedSignalingPacket
        }
        codecs.append(
          AlfaBluetoothA2DPCodecCapability(
            mediaType: value[0] >> 4,
            codecType: value[1],
            information: Data(value.dropFirst(2))
          )
        )
      } else if category == 0x08 {
        delayReporting = true
      }
      offset += length
    }
    return (codecs, delayReporting)
  }

  static func setConfigurationPayload(
    sinkSEID: UInt8,
    sourceSEID: UInt8,
    codecType: UInt8,
    codecInformation: Data,
    delayReporting: Bool
  ) -> Data {
    var result = Data([
      sinkSEID << 2,
      sourceSEID << 2,
      0x01, 0x00,
      0x07, UInt8(codecInformation.count + 2),
      0x00, codecType,
    ])
    result.append(codecInformation)
    if delayReporting {
      result.append(contentsOf: [0x08, 0x00])
    }
    return result
  }
}

final class AlfaBluetoothA2DPSignalingSession {
  private let session: AlfaBluetoothClassicL2CAPSession
  private let channel: AlfaBluetoothL2CAPChannel
  private var nextTransaction: UInt8 = 0

  init(session: AlfaBluetoothClassicL2CAPSession) throws {
    self.session = session
    channel = try session.openChannel(psm: AlfaBluetoothAVDTP.psm, mtu: 672)
  }

  func discoverSinks() throws -> [AlfaBluetoothA2DPSink] {
    let endpointPayload = try request(signal: AlfaBluetoothAVDTP.discover)
    let endpoints = try AlfaBluetoothAVDTP.parseEndpoints(endpointPayload)
    var sinks: [AlfaBluetoothA2DPSink] = []
    for endpoint in endpoints
    where endpoint.mediaType == 0 && endpoint.isSink && !endpoint.inUse {
      let capabilities = try request(
        signal: AlfaBluetoothAVDTP.getCapabilities,
        payload: Data([endpoint.seid << 2])
      )
      let parsed = try AlfaBluetoothAVDTP.parseCapabilities(capabilities)
      sinks.append(
        AlfaBluetoothA2DPSink(
          endpoint: endpoint,
          codecs: parsed.0.filter { $0.mediaType == 0 },
          supportsDelayReporting: parsed.1
        )
      )
    }
    return sinks
  }

  func configureAndOpenSBC(
    sink: AlfaBluetoothA2DPSink,
    sourceSEID: UInt8 = 1
  ) throws -> (AlfaBluetoothL2CAPChannel, AlfaBluetoothSBCConfiguration) {
    guard
      let capability = sink.codecs.first(where: { $0.codecType == 0x00 }),
      let configuration = AlfaBluetoothSBCConfiguration.best(
        supported: capability.information
      )
    else {
      throw AlfaBluetoothA2DPError.codecNotSupported
    }
    _ = try request(
      signal: AlfaBluetoothAVDTP.setConfiguration,
      payload: AlfaBluetoothAVDTP.setConfigurationPayload(
        sinkSEID: sink.endpoint.seid,
        sourceSEID: sourceSEID,
        codecType: 0x00,
        codecInformation: configuration.codecInformation,
        delayReporting: sink.supportsDelayReporting
      )
    )
    _ = try request(
      signal: AlfaBluetoothAVDTP.open,
      payload: Data([sink.endpoint.seid << 2])
    )
    let mediaChannel = try session.openChannel(
      psm: AlfaBluetoothAVDTP.psm,
      mtu: 1_008
    )
    _ = try request(
      signal: AlfaBluetoothAVDTP.start,
      payload: Data([sink.endpoint.seid << 2])
    )
    return (mediaChannel, configuration)
  }

  func servicePeerCommand(
    timeout: Duration = .seconds(1)
  ) throws {
    let packet = try session.receive(on: channel, timeout: timeout)
    let bytes = [UInt8](packet)
    guard bytes.count >= 2 else {
      throw AlfaBluetoothA2DPError.malformedSignalingPacket
    }
    guard bytes[0] & 0x0c == 0 else {
      throw AlfaBluetoothA2DPError.fragmentedSignalingPacket
    }
    let messageType = bytes[0] & 0x03
    guard messageType == 0 else {
      return
    }
    try handlePeerCommand(
      transaction: bytes[0] >> 4,
      signal: bytes[1] & 0x3f,
      payload: Data(bytes.dropFirst(2))
    )
  }

  private func request(signal: UInt8, payload: Data = Data()) throws -> Data {
    let transaction = nextTransaction
    nextTransaction = (nextTransaction + 1) & 0x0f
    try session.send(
      AlfaBluetoothAVDTP.command(
        transaction: transaction,
        signal: signal,
        payload: payload
      ),
      on: channel
    )
    while true {
      let response = try session.receive(on: channel)
      let bytes = [UInt8](response)
      guard bytes.count >= 2 else {
        throw AlfaBluetoothA2DPError.malformedSignalingPacket
      }
      guard bytes[0] & 0x0c == 0 else {
        throw AlfaBluetoothA2DPError.fragmentedSignalingPacket
      }
      let responseTransaction = bytes[0] >> 4
      let messageType = bytes[0] & 0x03
      let responseSignal = bytes[1] & 0x3f
      if messageType == 0 {
        try handlePeerCommand(
          transaction: responseTransaction,
          signal: responseSignal,
          payload: Data(bytes.dropFirst(2))
        )
        continue
      }
      guard responseTransaction == transaction, responseSignal == signal else {
        throw AlfaBluetoothA2DPError.transactionMismatch
      }
      if messageType == 2 {
        return Data(bytes.dropFirst(2))
      }
      let error = bytes.last ?? UInt8.max
      throw AlfaBluetoothA2DPError.commandRejected(
        signal: signal,
        error: error
      )
    }
  }

  private func handlePeerCommand(
    transaction: UInt8,
    signal: UInt8,
    payload: Data
  ) throws {
    if signal == AlfaBluetoothAVDTP.delayReport, payload.count == 3 {
      try session.send(
        AlfaBluetoothAVDTP.accept(
          transaction: transaction,
          signal: signal
        ),
        on: channel
      )
    }
  }
}
