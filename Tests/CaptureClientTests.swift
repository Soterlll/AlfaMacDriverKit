import Foundation

private final class StubCaptureTransport: AlfaFirmwareControlTransport {
  private let capturePacketVersion: UInt32

  init(capturePacketVersion: UInt32 = 2) {
    self.capturePacketVersion = capturePacketVersion
  }

  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    switch selector {
    case 21:
      var bytes = [UInt8](repeating: 0, count: outputSize)
      bytes.writeUInt32(capturePacketVersion, at: 0)
      bytes.writeUInt32(8, at: 4)
      if capturePacketVersion == 2 {
        bytes.writeUInt64(0x1122_3344_5566_7788, at: 8)
      }
      bytes[16...23] = [0, 0, 8, 0, 0, 0, 0, 0]
      return Data(bytes)
    case 22:
      var bytes = [UInt8](repeating: 0, count: outputSize)
      bytes.writeUInt32(2, at: 0)
      bytes.writeUInt32(1, at: 4)
      bytes.writeUInt32(96, at: 8)
      bytes[16] = 65
      bytes[17] = 80
      bytes[48] = 2
      bytes[49] = 6
      bytes[50] = AlfaRadioBand.band5GHz.rawValue
      bytes[51] = 1
      bytes[52...57] = [0, 1, 2, 3, 4, 5]
      bytes[58] = UInt8(bitPattern: -42)
      bytes.writeUInt16(36, at: 60)
      bytes.writeUInt16(100, at: 62)
      bytes.writeUInt16(0x11, at: 64)
      bytes.writeUInt16(0x28, at: 66)
      bytes.writeUInt64(11, at: 68)
      bytes.writeUInt64(7, at: 76)
      bytes.writeUInt64(UInt64(bitPattern: Int64(-294)), at: 84)
      bytes.writeUInt64(7, at: 92)
      return Data(bytes)
    case 23:
      var bytes = [UInt8](repeating: 0, count: 128)
      bytes.writeUInt32(1, at: 0)
      bytes.writeUInt32(15, at: 4)
      bytes.writeUInt64(12, at: 8)
      bytes.writeUInt64(9, at: 16)
      bytes.writeUInt64(3, at: 88)
      bytes.writeUInt32(UInt32(bitPattern: -4), at: 120)
      return Data(bytes)
    case 39:
      var bytes = [UInt8](repeating: 0, count: 1112)
      bytes.writeUInt32(4, at: 0)
      bytes.writeUInt32(131, at: 4)
      bytes.writeUInt64(101, at: 8)
      bytes.writeUInt64(99, at: 16)
      bytes.writeUInt64(98, at: 24)
      bytes.writeUInt64(20, at: 72)
      bytes.writeUInt64(40, at: 80)
      bytes.writeUInt64(20, at: 128)
      bytes.writeUInt64(99, at: 216)
      bytes.writeUInt64(99, at: 264)
      bytes.writeUInt64(99, at: 288)
      bytes.writeUInt64(99, at: 400)
      bytes.writeUInt32(1234, at: 600)
      bytes.writeUInt16(77, at: 604)
      bytes[606] = 2
      bytes[607] = 2
      bytes[608] = 7
      bytes[609] = 2
      bytes[610] = 4
      bytes[611] = 7
      bytes.writeUInt32(1234, at: 612)
      bytes.writeUInt64(3, at: 616)
      bytes.writeUInt64(2, at: 624)
      bytes.writeUInt64(99, at: 632)
      bytes.writeUInt64(99, at: 640)
      bytes.writeUInt64(UInt64(bitPattern: Int64(-5_940)), at: 664)
      bytes.writeUInt64(UInt64(bitPattern: Int64(-6_237)), at: 672)
      bytes[696] = UInt8(bitPattern: -70)
      bytes[697] = UInt8(bitPattern: -73)
      bytes[700] = UInt8(bitPattern: -50)
      bytes[701] = UInt8(bitPattern: -54)
      bytes[704] = UInt8(bitPattern: -61)
      bytes[705] = UInt8(bitPattern: -64)
      bytes[708] = 3
      bytes.writeUInt64(7, at: 720)
      bytes.writeUInt64(6, at: 728)
      bytes.writeUInt64(5, at: 736)
      bytes.writeUInt64(4, at: 744)
      bytes.writeUInt64(3, at: 752)
      bytes.writeUInt64(90, at: 760)
      bytes.writeUInt64(8, at: 768)
      bytes.writeUInt64(1, at: 776)
      bytes.writeUInt64(100, at: 792)
      bytes.writeUInt64(11, at: 800)
      bytes.writeUInt64(10, at: 808)
      bytes.writeUInt64(8, at: 816)
      bytes.writeUInt64(10, at: 840)
      bytes.writeUInt64(10, at: 912)
      return Data(bytes)
    case 40:
      var bytes = [UInt8](repeating: 0, count: 48)
      bytes.writeUInt32(1, at: 0)
      bytes.writeUInt32(13, at: 4)
      bytes.writeUInt64(7, at: 8)
      bytes.writeUInt16(116, at: 16)
      bytes.writeUInt16(122, at: 18)
      bytes[24] = 1
      bytes[25] = 2
      bytes[26] = 116
      bytes[27] = 122
      bytes[28] = 2
      bytes[29] = 4
      bytes[30] = 1
      bytes[31] = 1
      bytes[32] = 3
      return Data(bytes)
    case 41:
      var bytes = [UInt8](repeating: 0, count: 48)
      bytes.writeUInt32(1, at: 0)
      bytes.writeUInt32(17, at: 4)
      bytes.writeUInt64(8, at: 8)
      bytes.writeUInt16(116, at: 16)
      bytes.writeUInt16(122, at: 18)
      bytes[24] = 1
      bytes[25] = 2
      bytes.writeUInt16(0x08, at: 26)
      bytes[28] = 116
      bytes[29] = 122
      bytes[30] = 2
      bytes[31] = 2
      bytes[32] = 2
      bytes[36] = 1
      bytes[37] = 3
      return Data(bytes)
    case 42:
      var bytes = [UInt8](repeating: 0, count: 112)
      bytes.writeUInt32(1, at: 0)
      bytes.writeUInt32(27, at: 4)
      bytes.writeUInt64(2, at: 8)
      bytes.writeUInt64(1, at: 16)
      bytes.writeUInt64(100, at: 24)
      bytes.writeUInt64(101, at: 32)
      bytes.writeUInt16(17, at: 40)
      bytes.writeUInt16(1, at: 44)
      bytes.writeUInt16(64, at: 46)
      bytes[48] = 5
      bytes[49] = 0
      bytes[50] = 1
      bytes[52] = 1
      bytes[53] = 3
      bytes[54] = 2
      bytes[55] = 0x1f
      bytes.writeUInt64(2, at: 64)
      bytes.writeUInt64(200, at: 72)
      bytes.writeUInt16(18, at: 88)
      bytes.writeUInt16(64, at: 94)
      bytes[96] = 6
      bytes[97] = 1
      bytes[98] = 2
      bytes[103] = 0x09
      return Data(bytes)
    default:
      return Data()
    }
  }
}

extension Array where Element == UInt8 {
  fileprivate mutating func writeUInt16(_ value: UInt16, at offset: Int) {
    self[offset] = UInt8(truncatingIfNeeded: value)
    self[offset + 1] = UInt8(truncatingIfNeeded: value >> 8)
  }

  fileprivate mutating func writeUInt32(_ value: UInt32, at offset: Int) {
    for index in 0..<4 {
      self[offset + index] = UInt8(truncatingIfNeeded: value >> (index * 8))
    }
  }

  fileprivate mutating func writeUInt64(_ value: UInt64, at offset: Int) {
    for index in 0..<8 {
      self[offset + index] = UInt8(truncatingIfNeeded: value >> (index * 8))
    }
  }
}

@main
private enum CaptureClientTests {
  static func main() throws {
    let client = AlfaCaptureClient(transport: StubCaptureTransport())
    let packet = try client.nextRadiotapPacket()
    precondition(packet.bytes.count == 8)
    precondition(packet.bytes[2] == 8)
    precondition(packet.completionAbsoluteTime == 0x1122_3344_5566_7788)

    let legacyPacket = try AlfaCaptureClient(
      transport: StubCaptureTransport(capturePacketVersion: 1)
    ).nextRadiotapPacket()
    precondition(legacyPacket.bytes == packet.bytes)
    precondition(legacyPacket.completionAbsoluteTime == 0)

    let networks = try client.scanSnapshot()
    precondition(networks.count == 1)
    precondition(networks[0].ssid == Data([65, 80]))
    precondition(networks[0].security == 6)
    precondition(networks[0].channel.number == 36)
    precondition(networks[0].channel.band == .band5GHz)
    precondition(networks[0].bssid == [0, 1, 2, 3, 4, 5])
    precondition(networks[0].signalDbm == -42)
    precondition(networks[0].probeResponse)
    precondition(networks[0].observationCount == 7)
    precondition(networks[0].cumulativeSignalSum == -294)
    precondition(networks[0].validSignalSampleCount == 7)

    let channel6 = AlfaRadioChannel(number: 6, band: .band2GHz)
    let channel36 = AlfaRadioChannel(number: 36, band: .band5GHz)
    let oldChannel6 = AlfaScanNetwork(
      ssid: Data("old-2g".utf8),
      security: 4,
      channel: channel6,
      bssid: [1, 1, 1, 1, 1, 1],
      signalDbm: -40,
      probeResponse: false,
      beaconInterval: 100,
      capabilityInformation: 0,
      securityCapabilities: 0,
      lastSeenSequence: 100,
      observationCount: 50
    )
    let oldChannel36 = AlfaScanNetwork(
      ssid: Data("old-5g".utf8),
      security: 4,
      channel: channel36,
      bssid: [2, 2, 2, 2, 2, 2],
      signalDbm: -55,
      probeResponse: false,
      beaconInterval: 100,
      capabilityInformation: 0,
      securityCapabilities: 0,
      lastSeenSequence: 101,
      observationCount: 7,
      cumulativeSignalSum: -385,
      validSignalSampleCount: 7
    )
    let updatedChannel36 = AlfaScanNetwork(
      ssid: oldChannel36.ssid,
      security: oldChannel36.security,
      channel: oldChannel36.channel,
      bssid: oldChannel36.bssid,
      signalDbm: -52,
      probeResponse: oldChannel36.probeResponse,
      beaconInterval: oldChannel36.beaconInterval,
      capabilityInformation: oldChannel36.capabilityInformation,
      securityCapabilities: oldChannel36.securityCapabilities,
      lastSeenSequence: 104,
      observationCount: 10,
      cumulativeSignalSum: -550,
      validSignalSampleCount: 10
    )
    let newChannel36 = AlfaScanNetwork(
      ssid: Data("new-5g".utf8),
      security: 4,
      channel: channel36,
      bssid: [3, 3, 3, 3, 3, 3],
      signalDbm: -60,
      probeResponse: true,
      beaconInterval: 100,
      capabilityInformation: 0,
      securityCapabilities: 0,
      lastSeenSequence: 105,
      observationCount: 2,
      cumulativeSignalSum: -120,
      validSignalSampleCount: 2
    )
    let fresh = AlfaScanCycleFilter.freshResults(
      baseline: [oldChannel6, oldChannel36],
      current: [oldChannel6, updatedChannel36, newChannel36],
      requestedChannels: [channel36]
    )
    precondition(fresh.count == 2)
    precondition(fresh[0].bssid == updatedChannel36.bssid)
    precondition(fresh[0].observationCount == 3)
    precondition(fresh[0].signalDbm == -55)
    precondition(fresh[1].bssid == newChannel36.bssid)
    precondition(fresh[1].observationCount == 2)
    precondition(fresh[1].signalDbm == -60)

    let statistics = try client.statistics()
    precondition(statistics.transfers == 12)
    precondition(statistics.frames == 9)
    precondition(statistics.droppedCapturePackets == 3)
    precondition(statistics.lastIoError == -4)

    let diagnostics = try client.rxPhyDiagnostics()
    precondition(diagnostics.snapshotSequence == 101)
    precondition(diagnostics.targetDataFrames == 99)
    precondition(diagnostics.ampduFrames == 98)
    precondition(diagnostics.ampduGroups == 20)
    precondition(diagnostics.ampduMpdus == 40)
    precondition(diagnostics.ampduGroupCounts[1] == 20)
    precondition(diagnostics.phyModeCounts[4] == 99)
    precondition(diagnostics.bandwidthCounts[2] == 99)
    precondition(diagnostics.spatialStreamCounts[1] == 99)
    precondition(diagnostics.mcsCounts[7] == 99)
    precondition(diagnostics.signalPathSampleCounts == [99, 99, 0, 0])
    precondition(diagnostics.signalPathDbmSums == [-5_940, -6_237, 0, 0])
    precondition(diagnostics.signalPathMinimumDbm == [-70, -73, 0, 0])
    precondition(diagnostics.signalPathMaximumDbm == [-50, -54, 0, 0])
    precondition(diagnostics.lastSignalPathDbm == [-61, -64, 0, 0])
    precondition(diagnostics.lastEnabledSignalPaths == 3)
    precondition(diagnostics.lastHardwareTimestamp == 1234)
    precondition(diagnostics.lastSequenceNumber == 77)
    precondition(diagnostics.lastAmpduStatus == 2)
    precondition(diagnostics.lastSpatialStreams == 2)
    precondition(diagnostics.lastMcs == 7)
    precondition(diagnostics.lastBandwidth == 2)
    precondition(diagnostics.lastPhyMode == 4)
    precondition(diagnostics.lastRateVectorPresent)
    precondition(diagnostics.currentAmpduTimestamp == 1234)
    precondition(diagnostics.currentAmpduDescriptorFrames == 3)
    precondition(diagnostics.currentAmpduMpdus == 2)
    precondition(diagnostics.targetDataRetryFrames == 7)
    precondition(diagnostics.targetAmpduRetryFrames == 6)
    precondition(diagnostics.blockAckRequestFrames == 5)
    precondition(diagnostics.blockAckRequestRetryFrames == 4)
    precondition(diagnostics.blockAckFrames == 3)
    precondition(diagnostics.qosAckPolicyCounts == [90, 8, 1, 0])
    precondition(diagnostics.observedFrameDescriptors == 100)
    precondition(diagnostics.fcsErrorFrames == 11)
    precondition(diagnostics.fcsErrorRateVectorFrames == 10)
    precondition(diagnostics.peerFcsErrorFrames == 8)
    precondition(diagnostics.fcsErrorBandwidthCounts == [0, 0, 10, 0])
    precondition(diagnostics.fcsErrorMcsCounts[7] == 10)

    let bssRlm = try client.stationBssRlmDiagnostics()
    precondition(bssRlm.valid)
    precondition(bssRlm.firmwareAccepted)
    precondition(bssRlm.sequence == 7)
    precondition(bssRlm.primaryChannel == 116)
    precondition(bssRlm.centerChannel == 122)
    precondition(bssRlm.sourceBand == 1)
    precondition(bssRlm.sourceWidth == 2)
    precondition(bssRlm.encodedPrimaryChannel == 116)
    precondition(bssRlm.encodedCenterChannel == 122)
    precondition(bssRlm.encodedBandwidth == 2)
    precondition(bssRlm.encodedHtOperation == 4)
    precondition(bssRlm.encodedSecondaryOffset == 1)
    precondition(bssRlm.encodedBand == 1)
    precondition(bssRlm.firmwareError == 0)

    let channelCommand = try client.radioChannelCommandDiagnostics()
    precondition(channelCommand.valid)
    precondition(channelCommand.responseCompleted)
    precondition(channelCommand.sequence == 8)
    precondition(channelCommand.primaryChannel == 116)
    precondition(channelCommand.centerChannel == 122)
    precondition(channelCommand.sourceBand == 1)
    precondition(channelCommand.sourceWidth == 2)
    precondition(channelCommand.commandIdentifier == 0x08)
    precondition(channelCommand.encodedControlChannel == 116)
    precondition(channelCommand.encodedCenterChannel == 122)
    precondition(channelCommand.encodedBandwidth == 2)
    precondition(channelCommand.encodedTxStreams == 2)
    precondition(channelCommand.encodedRxStreams == 2)
    precondition(channelCommand.encodedSwitchReason == 0)
    precondition(channelCommand.encodedBandIndex == 0)
    precondition(channelCommand.encodedCenterChannel2 == 0)
    precondition(channelCommand.encodedChannelBand == 1)
    precondition(channelCommand.commandError == 0)

    let blockAck = try client.blockAckDiagnostics()
    precondition(blockAck.snapshotSequence == 2)
    precondition(blockAck.request.valid)
    precondition(blockAck.request.recordSequence == 1)
    precondition(blockAck.request.baselineSequence == 100)
    precondition(blockAck.request.txStatusSequence == 101)
    precondition(blockAck.request.frameSequenceNumber == 17)
    precondition(blockAck.request.startingSequenceNumber == 1)
    precondition(blockAck.request.windowSize == 64)
    precondition(blockAck.request.packetIdentifier == 5)
    precondition(blockAck.request.action == 0)
    precondition(blockAck.request.dialogToken == 1)
    precondition(blockAck.request.trafficIdentifier == 0)
    precondition(blockAck.request.extensionData == 1)
    precondition(blockAck.request.txStatusState == 3)
    precondition(blockAck.request.transmissionCount == 2)
    precondition(blockAck.request.txStatusReceived)
    precondition(blockAck.request.acknowledged)
    precondition(blockAck.request.amsduSupported)
    precondition(blockAck.response.valid)
    precondition(blockAck.response.action == 1)
    precondition(blockAck.response.dialogToken == 2)
    precondition(!blockAck.response.txStatusReceived)
    precondition(!blockAck.response.acknowledged)
    precondition(blockAck.response.amsduSupported)
  }
}
