import Foundation

private final class RecordingA2DPTransport: AlfaBluetoothControlTransport {
  private(set) var aclWrites: [Data] = []

  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    precondition(selector == 17)
    aclWrites.append(input)
    return Data()
  }
}

@main
struct BluetoothA2DPTests {
  static func main() throws {
    try testEndpointParsing()
    try testCapabilityParsing()
    testSBCSelection()
    testSetConfigurationPacket()
    testPCMVolumeScaling()
    try testMediaSenderFillsPacketMTU()
  }

  private static func testEndpointParsing() throws {
    let endpoints = try AlfaBluetoothAVDTP.parseEndpoints(
      Data([0x04, 0x08, 0x0a, 0x00])
    )
    precondition(
      endpoints == [
        AlfaBluetoothAVDTPEndpoint(
          seid: 1,
          inUse: false,
          mediaType: 0,
          isSink: true
        ),
        AlfaBluetoothAVDTPEndpoint(
          seid: 2,
          inUse: true,
          mediaType: 0,
          isSink: false
        ),
      ]
    )
  }

  private static func testCapabilityParsing() throws {
    let parsed = try AlfaBluetoothAVDTP.parseCapabilities(
      Data([
        0x01, 0x00,
        0x07, 0x06, 0x00, 0x00, 0x33, 0x15, 0x02, 0x35,
        0x08, 0x00,
      ])
    )
    precondition(parsed.1)
    precondition(
      parsed.0 == [
        AlfaBluetoothA2DPCodecCapability(
          mediaType: 0,
          codecType: 0,
          information: Data([0x33, 0x15, 0x02, 0x35])
        )
      ]
    )
  }

  private static func testSBCSelection() {
    let configuration = AlfaBluetoothSBCConfiguration.best(
      supported: Data([0x3f, 0xff, 2, 53])
    )
    precondition(
      configuration
        == AlfaBluetoothSBCConfiguration(
          frequency: 0x10,
          channelMode: 0x01,
          blockLength: 0x10,
          subbands: 0x04,
          allocation: 0x01,
          bitpool: 51
        )
    )
  }

  private static func testSetConfigurationPacket() {
    let payload = AlfaBluetoothAVDTP.setConfigurationPayload(
      sinkSEID: 2,
      sourceSEID: 1,
      codecType: 0,
      codecInformation: Data([0x11, 0x15, 0x35, 0x35]),
      delayReporting: true
    )
    precondition(
      payload
        == Data([
          0x08, 0x04,
          0x01, 0x00,
          0x07, 0x06, 0x00, 0x00, 0x11, 0x15, 0x35, 0x35,
          0x08, 0x00,
        ])
    )
  }

  private static func testPCMVolumeScaling() {
    precondition(
      abs(
        AlfaBluetoothPCMVolume.linearGain(decibels: -6.0206) - 0.5
      ) < 0.0001
    )

    var samples: [Int16] = [.min, -10_000, 0, 10_000, .max]
    let pcm = Data(
      bytes: &samples,
      count: samples.count * MemoryLayout<Int16>.size
    )
    let adjusted = AlfaBluetoothPCMVolume.apply(to: pcm, gain: 0.5)
    let adjustedSamples = adjusted.withUnsafeBytes {
      Array($0.bindMemory(to: Int16.self))
    }
    precondition(
      adjustedSamples == [-16_384, -5_000, 0, 5_000, 16_384]
    )
    precondition(
      AlfaBluetoothPCMVolume.apply(to: pcm, gain: 0) == Data(count: pcm.count)
    )
    precondition(AlfaBluetoothPCMVolume.apply(to: pcm, gain: 1) == pcm)
  }

  private static func testMediaSenderFillsPacketMTU() throws {
    let configuration = AlfaBluetoothSBCConfiguration(
      frequency: 0x10,
      channelMode: 0x01,
      blockLength: 0x10,
      subbands: 0x04,
      allocation: 0x01,
      bitpool: 51
    )
    let encoder = try AlfaBluetoothSBCEncoder(configuration: configuration)
    let channel = AlfaBluetoothL2CAPChannel(
      psm: AlfaBluetoothAVDTP.psm,
      localChannelID: 0x0040,
      remoteChannelID: 0x0080,
      mtu: 1_008
    )
    let maximumFrames = min(15, (Int(channel.mtu) - 13) / encoder.frameLength)
    precondition(maximumFrames > 1)

    let transport = RecordingA2DPTransport()
    let session = AlfaBluetoothClassicL2CAPSession(
      client: AlfaBluetoothClient(transport: transport),
      handle: 0x0123
    )
    let sender = try AlfaBluetoothSBCMediaSender(
      session: session,
      channel: channel,
      configuration: configuration
    )
    try sender.append(
      pcm: Data(count: encoder.codeSize * (maximumFrames - 1))
    )
    precondition(transport.aclWrites.isEmpty)

    try sender.append(pcm: Data(count: encoder.codeSize))
    precondition(transport.aclWrites.count == 1)
    let snapshot = sender.snapshot()
    precondition(snapshot.packetCount == 1)
    precondition(snapshot.frameCount == UInt64(maximumFrames))

    var reassembler = AlfaBluetoothACLReassembler()
    let packets = try reassembler.consume(transport.aclWrites[0])
    precondition(packets.count == 1)
    precondition(packets[0].channelID == channel.remoteChannelID)
    precondition(packets[0].payload.count <= Int(channel.mtu))
    precondition(packets[0].payload[12] == UInt8(maximumFrames))
  }
}
