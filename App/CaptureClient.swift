import Foundation

struct AlfaScanNetwork: Equatable, Sendable {
  let ssid: Data
  let security: UInt8
  let channel: AlfaRadioChannel
  let bssid: [UInt8]
  let signalDbm: Int8
  let probeResponse: Bool
  let beaconInterval: UInt16
  let capabilityInformation: UInt16
  let securityCapabilities: UInt16
  let lastSeenSequence: UInt64
  let observationCount: UInt64
  let cumulativeSignalSum: Int64
  let validSignalSampleCount: UInt64

  init(
    ssid: Data,
    security: UInt8,
    channel: AlfaRadioChannel,
    bssid: [UInt8],
    signalDbm: Int8,
    probeResponse: Bool,
    beaconInterval: UInt16,
    capabilityInformation: UInt16,
    securityCapabilities: UInt16,
    lastSeenSequence: UInt64,
    observationCount: UInt64,
    cumulativeSignalSum: Int64 = 0,
    validSignalSampleCount: UInt64 = 0
  ) {
    self.ssid = ssid
    self.security = security
    self.channel = channel
    self.bssid = bssid
    self.signalDbm = signalDbm
    self.probeResponse = probeResponse
    self.beaconInterval = beaconInterval
    self.capabilityInformation = capabilityInformation
    self.securityCapabilities = securityCapabilities
    self.lastSeenSequence = lastSeenSequence
    self.observationCount = observationCount
    self.cumulativeSignalSum = cumulativeSignalSum
    self.validSignalSampleCount = validSignalSampleCount
  }
}

enum AlfaScanCycleFilter {
  static func freshResults(
    baseline: [AlfaScanNetwork],
    current: [AlfaScanNetwork],
    requestedChannels: Set<AlfaRadioChannel>
  ) -> [AlfaScanNetwork] {
    var baselineByBssid: [Data: AlfaScanNetwork] = [:]
    baselineByBssid.reserveCapacity(baseline.count)
    for network in baseline {
      baselineByBssid[Data(network.bssid)] = network
    }

    return current.compactMap { network in
      guard requestedChannels.contains(network.channel) else {
        return nil
      }

      let previous = baselineByBssid[Data(network.bssid)]
      let observationCount: UInt64
      if let previous {
        let sequenceAdvanced =
          network.lastSeenSequence > previous.lastSeenSequence
        let countAdvanced =
          network.observationCount > previous.observationCount
        guard sequenceAdvanced || countAdvanced else {
          return nil
        }
        if countAdvanced {
          observationCount =
            network.observationCount - previous.observationCount
        } else {
          observationCount = 1
        }
      } else {
        observationCount = max(network.observationCount, 1)
      }
      let signalDbm =
        currentCycleSignal(
          previous: previous,
          current: network
        ) ?? network.signalDbm

      return AlfaScanNetwork(
        ssid: network.ssid,
        security: network.security,
        channel: network.channel,
        bssid: network.bssid,
        signalDbm: signalDbm,
        probeResponse: network.probeResponse,
        beaconInterval: network.beaconInterval,
        capabilityInformation: network.capabilityInformation,
        securityCapabilities: network.securityCapabilities,
        lastSeenSequence: network.lastSeenSequence,
        observationCount: observationCount,
        cumulativeSignalSum: network.cumulativeSignalSum,
        validSignalSampleCount: network.validSignalSampleCount
      )
    }
  }

  private static func currentCycleSignal(
    previous: AlfaScanNetwork?,
    current: AlfaScanNetwork
  ) -> Int8? {
    let sum: Int64
    let count: UInt64
    if let previous {
      guard
        current.validSignalSampleCount > previous.validSignalSampleCount
      else {
        return nil
      }
      count = current.validSignalSampleCount - previous.validSignalSampleCount
      let subtraction = current.cumulativeSignalSum.subtractingReportingOverflow(
        previous.cumulativeSignalSum
      )
      guard !subtraction.overflow else {
        return nil
      }
      sum = subtraction.partialValue
    } else {
      count = current.validSignalSampleCount
      sum = current.cumulativeSignalSum
    }

    guard count > 0, count <= UInt64(Int64.max) else {
      return nil
    }
    let divisor = Int64(count)
    let adjustment = divisor / 2
    let adjusted: Int64
    if sum < 0 {
      let subtraction = sum.subtractingReportingOverflow(adjustment)
      guard !subtraction.overflow else {
        return nil
      }
      adjusted = subtraction.partialValue
    } else {
      let addition = sum.addingReportingOverflow(adjustment)
      guard !addition.overflow else {
        return nil
      }
      adjusted = addition.partialValue
    }
    let average = adjusted / divisor
    guard average >= Int64(Int8.min), average <= Int64(Int8.max) else {
      return nil
    }
    return Int8(average)
  }
}

struct AlfaCaptureStatistics: Equatable, Sendable {
  let transfers: UInt64
  let frames: UInt64
  let scanObservations: UInt64
  let txStatuses: UInt64
  let mcuEvents: UInt64
  let auxiliaryPipelinePackets: UInt64
  let malformedTransfers: UInt64
  let incompleteTransfers: UInt64
  let radiotapFailures: UInt64
  let droppedMcuPackets: UInt64
  let droppedCapturePackets: UInt64
  let receivedTxStatuses: UInt64
  let auxiliaryPackets: UInt64
  let lastTxStatusWord: UInt64
  let lastIoError: Int32
}

struct AlfaRxPhyDiagnostics: Equatable, Sendable {
  let snapshotSequence: UInt64
  let targetDataFrames: UInt64
  let ampduFrames: UInt64
  let nonAmpduFrames: UInt64
  let missingAmpduStatusFrames: UInt64
  let rateVectorFrames: UInt64
  let missingRateVectorFrames: UInt64
  let missingSequenceFrames: UInt64
  let ampduGroups: UInt64
  let ampduMpdus: UInt64
  let ampduDescriptorFrames: UInt64
  let maximumMpdusPerAmpdu: UInt64
  let ampduFramesMissingTimestamp: UInt64
  let uncountedMcsFrames: UInt64
  let targetDataRetryFrames: UInt64
  let targetAmpduRetryFrames: UInt64
  let blockAckRequestFrames: UInt64
  let blockAckRequestRetryFrames: UInt64
  let blockAckFrames: UInt64
  let observedFrameDescriptors: UInt64
  let fcsErrorFrames: UInt64
  let fcsErrorRateVectorFrames: UInt64
  let peerFcsErrorFrames: UInt64
  let qosAckPolicyCounts: [UInt64]
  let fcsErrorBandwidthCounts: [UInt64]
  let fcsErrorMcsCounts: [UInt64]
  let ampduGroupCounts: [UInt64]
  let phyModeCounts: [UInt64]
  let bandwidthCounts: [UInt64]
  let spatialStreamCounts: [UInt64]
  let mcsCounts: [UInt64]
  let signalPathSampleCounts: [UInt64]
  let signalPathDbmSums: [Int64]
  let signalPathMinimumDbm: [Int8]
  let signalPathMaximumDbm: [Int8]
  let lastSignalPathDbm: [Int8]
  let lastEnabledSignalPaths: UInt8
  let lastHardwareTimestamp: UInt32
  let lastSequenceNumber: UInt16?
  let lastAmpduStatus: UInt8
  let lastSpatialStreams: UInt8
  let lastMcs: UInt8
  let lastBandwidth: UInt8
  let lastPhyMode: UInt8
  let lastRateVectorPresent: Bool
  let currentAmpduTimestamp: UInt32?
  let currentAmpduDescriptorFrames: UInt64
  let currentAmpduMpdus: UInt64
}

struct AlfaStationBssRlmDiagnostics: Equatable, Sendable {
  let sequence: UInt64
  let primaryChannel: UInt16
  let centerChannel: UInt16
  let firmwareError: Int32
  let sourceBand: UInt8
  let sourceWidth: UInt8
  let encodedPrimaryChannel: UInt8
  let encodedCenterChannel: UInt8
  let encodedBandwidth: UInt8
  let encodedHtOperation: UInt8
  let encodedSecondaryOffset: UInt8
  let encodedBand: UInt8
  let valid: Bool
  let firmwareAccepted: Bool
}

struct AlfaRadioChannelCommandDiagnostics: Equatable, Sendable {
  let sequence: UInt64
  let primaryChannel: UInt16
  let centerChannel: UInt16
  let commandError: Int32
  let sourceBand: UInt8
  let sourceWidth: UInt8
  let commandIdentifier: UInt16
  let encodedControlChannel: UInt8
  let encodedCenterChannel: UInt8
  let encodedBandwidth: UInt8
  let encodedTxStreams: UInt8
  let encodedRxStreams: UInt8
  let encodedSwitchReason: UInt8
  let encodedBandIndex: UInt8
  let encodedCenterChannel2: UInt8
  let encodedChannelBand: UInt8
  let valid: Bool
  let responseCompleted: Bool
}

struct AlfaBlockAckActionTxRecord: Equatable, Sendable {
  let recordSequence: UInt64
  let baselineSequence: UInt64
  let txStatusSequence: UInt64
  let frameSequenceNumber: UInt16
  let statusCode: UInt16
  let startingSequenceNumber: UInt16
  let windowSize: UInt16
  let packetIdentifier: UInt8
  let action: UInt8
  let dialogToken: UInt8
  let trafficIdentifier: UInt8
  let extensionData: UInt8?
  let txStatusState: UInt8
  let transmissionCount: UInt8
  let valid: Bool
  let txStatusReceived: Bool
  let acknowledged: Bool
  let amsduSupported: Bool
}

struct AlfaBlockAckDiagnostics: Equatable, Sendable {
  let snapshotSequence: UInt64
  let request: AlfaBlockAckActionTxRecord
  let response: AlfaBlockAckActionTxRecord
}

struct AlfaCapturedRadiotapPacket: Equatable, Sendable {
  let bytes: Data
  let completionAbsoluteTime: UInt64
}

enum AlfaCaptureClientError: Error, Equatable {
  case invalidPacketLength(Int)
  case invalidSnapshotLength(Int)
  case unsupportedVersion(UInt32)
  case invalidRecordSize(UInt32)
  case invalidRecordCount(UInt32)
  case invalidSsidLength(UInt8)
  case invalidBand(UInt8)
  case invalidProbeResponse(UInt8)
  case malformedReservedBytes
  case invalidStatisticsLength(Int)
  case invalidStatisticsFieldCount(UInt32)
  case invalidRxPhyDiagnosticsLength(Int)
  case invalidRxPhyDiagnosticsFieldCount(UInt32)
  case invalidStationBssRlmDiagnosticsLength(Int)
  case invalidStationBssRlmDiagnosticsFieldCount(UInt32)
  case invalidRadioChannelCommandDiagnosticsLength(Int)
  case invalidRadioChannelCommandDiagnosticsFieldCount(UInt32)
  case invalidBlockAckDiagnosticsLength(Int)
  case invalidBlockAckDiagnosticsFieldCount(UInt32)
}

struct AlfaCaptureClient {
  static let maximumRadiotapPacketSize = 64 * 1024
  static let capturePacketHeaderSize = 16
  static let maximumCapturePacketWireSize =
    capturePacketHeaderSize + maximumRadiotapPacketSize
  static let maximumScanSnapshotSize = 16 + 256 * 96

  private enum Selector {
    static let nextPacket: UInt32 = 21
    static let scanSnapshot: UInt32 = 22
    static let statistics: UInt32 = 23
    static let rxPhyDiagnostics: UInt32 = 39
    static let stationBssRlmDiagnostics: UInt32 = 40
    static let radioChannelCommandDiagnostics: UInt32 = 41
    static let blockAckDiagnostics: UInt32 = 42
  }

  private let transport: any AlfaFirmwareControlTransport

  init(transport: any AlfaFirmwareControlTransport) {
    self.transport = transport
  }

  func nextRadiotapPacket() throws -> AlfaCapturedRadiotapPacket {
    let packet = try transport.call(
      selector: Selector.nextPacket,
      input: Data(),
      outputSize: Self.maximumCapturePacketWireSize
    )
    guard packet.count >= Self.capturePacketHeaderSize,
      packet.count <= Self.maximumCapturePacketWireSize
    else {
      throw AlfaCaptureClientError.invalidPacketLength(packet.count)
    }
    let bytes = [UInt8](packet)
    let version = bytes.readUInt32Capture(at: 0)
    guard version == 1 || version == 2 else {
      throw AlfaCaptureClientError.unsupportedVersion(version)
    }
    let packetLength = Int(bytes.readUInt32Capture(at: 4))
    let wireLength = Self.capturePacketHeaderSize + packetLength
    guard packetLength > 0,
      packetLength <= Self.maximumRadiotapPacketSize,
      wireLength <= packet.count
    else {
      throw AlfaCaptureClientError.invalidPacketLength(packetLength)
    }
    if version == 1 && !bytes[8..<16].allSatisfy({ $0 == 0 }) {
      throw AlfaCaptureClientError.malformedReservedBytes
    }
    guard bytes[wireLength...].allSatisfy({ $0 == 0 }) else {
      throw AlfaCaptureClientError.malformedReservedBytes
    }
    return AlfaCapturedRadiotapPacket(
      bytes: Data(bytes[Self.capturePacketHeaderSize..<wireLength]),
      completionAbsoluteTime:
        version == 2 ? bytes.readUInt64Capture(at: 8) : 0
    )
  }

  func scanSnapshot() throws -> [AlfaScanNetwork] {
    let data = try transport.call(
      selector: Selector.scanSnapshot,
      input: Data(),
      outputSize: Self.maximumScanSnapshotSize
    )
    return try Self.decodeScanSnapshot(data)
  }

  func statistics() throws -> AlfaCaptureStatistics {
    let data = try transport.call(
      selector: Selector.statistics,
      input: Data(),
      outputSize: 128
    )
    return try Self.decodeStatistics(data)
  }

  func rxPhyDiagnostics() throws -> AlfaRxPhyDiagnostics {
    let data = try transport.call(
      selector: Selector.rxPhyDiagnostics,
      input: Data(),
      outputSize: 1112
    )
    return try Self.decodeRxPhyDiagnostics(data)
  }

  func stationBssRlmDiagnostics() throws -> AlfaStationBssRlmDiagnostics {
    let data = try transport.call(
      selector: Selector.stationBssRlmDiagnostics,
      input: Data(),
      outputSize: 48
    )
    return try Self.decodeStationBssRlmDiagnostics(data)
  }

  func radioChannelCommandDiagnostics() throws
    -> AlfaRadioChannelCommandDiagnostics
  {
    let data = try transport.call(
      selector: Selector.radioChannelCommandDiagnostics,
      input: Data(),
      outputSize: 48
    )
    return try Self.decodeRadioChannelCommandDiagnostics(data)
  }

  func blockAckDiagnostics() throws -> AlfaBlockAckDiagnostics {
    let data = try transport.call(
      selector: Selector.blockAckDiagnostics,
      input: Data(),
      outputSize: 112
    )
    return try Self.decodeBlockAckDiagnostics(data)
  }

  private static func decodeScanSnapshot(_ data: Data) throws -> [AlfaScanNetwork] {
    guard data.count >= 16, data.count <= maximumScanSnapshotSize else {
      throw AlfaCaptureClientError.invalidSnapshotLength(data.count)
    }
    let bytes = [UInt8](data)
    let version = bytes.readUInt32Capture(at: 0)
    guard version == 1 || version == 2 else {
      throw AlfaCaptureClientError.unsupportedVersion(version)
    }
    let count = bytes.readUInt32Capture(at: 4)
    let recordSize = bytes.readUInt32Capture(at: 8)
    let expectedRecordSize: UInt32 = version == 1 ? 80 : 96
    guard recordSize == expectedRecordSize else {
      throw AlfaCaptureClientError.invalidRecordSize(recordSize)
    }
    guard count <= 256 else {
      throw AlfaCaptureClientError.invalidRecordCount(count)
    }
    let wireLength = 16 + Int(count) * Int(recordSize)
    guard bytes[12...15].allSatisfy({ $0 == 0 }),
      wireLength <= data.count,
      bytes[wireLength...].allSatisfy({ $0 == 0 })
    else {
      throw AlfaCaptureClientError.invalidSnapshotLength(data.count)
    }

    var networks: [AlfaScanNetwork] = []
    networks.reserveCapacity(Int(count))
    for index in 0..<Int(count) {
      let offset = 16 + index * Int(recordSize)
      let ssidLength = bytes[offset + 32]
      guard ssidLength <= 32 else {
        throw AlfaCaptureClientError.invalidSsidLength(ssidLength)
      }
      guard let band = AlfaRadioBand(rawValue: bytes[offset + 34]) else {
        throw AlfaCaptureClientError.invalidBand(bytes[offset + 34])
      }
      let probeRaw = bytes[offset + 35]
      guard probeRaw <= 1 else {
        throw AlfaCaptureClientError.invalidProbeResponse(probeRaw)
      }
      guard bytes[offset + 43] == 0 else {
        throw AlfaCaptureClientError.malformedReservedBytes
      }
      if version == 1 {
        guard bytes[(offset + 68)..<(offset + 80)].allSatisfy({ $0 == 0 }) else {
          throw AlfaCaptureClientError.malformedReservedBytes
        }
      } else {
        guard bytes[(offset + 84)..<(offset + 96)].allSatisfy({ $0 == 0 }) else {
          throw AlfaCaptureClientError.malformedReservedBytes
        }
      }
      networks.append(
        AlfaScanNetwork(
          ssid: Data(bytes[offset..<(offset + Int(ssidLength))]),
          security: bytes[offset + 33],
          channel: AlfaRadioChannel(
            number: bytes.readUInt16Capture(at: offset + 44),
            band: band
          ),
          bssid: Array(bytes[(offset + 36)..<(offset + 42)]),
          signalDbm: Int8(bitPattern: bytes[offset + 42]),
          probeResponse: probeRaw == 1,
          beaconInterval: bytes.readUInt16Capture(at: offset + 46),
          capabilityInformation: bytes.readUInt16Capture(at: offset + 48),
          securityCapabilities: bytes.readUInt16Capture(at: offset + 50),
          lastSeenSequence: bytes.readUInt64Capture(at: offset + 52),
          observationCount: bytes.readUInt64Capture(at: offset + 60),
          cumulativeSignalSum:
            version == 2
            ? Int64(bitPattern: bytes.readUInt64Capture(at: offset + 68)) : 0,
          validSignalSampleCount:
            version == 2 ? bytes.readUInt64Capture(at: offset + 76) : 0
        )
      )
    }
    return networks
  }

  private static func decodeStatistics(_ data: Data) throws -> AlfaCaptureStatistics {
    guard data.count == 128 else {
      throw AlfaCaptureClientError.invalidStatisticsLength(data.count)
    }
    let bytes = [UInt8](data)
    let version = bytes.readUInt32Capture(at: 0)
    guard version == 1 else {
      throw AlfaCaptureClientError.unsupportedVersion(version)
    }
    let fieldCount = bytes.readUInt32Capture(at: 4)
    guard fieldCount == 15 else {
      throw AlfaCaptureClientError.invalidStatisticsFieldCount(fieldCount)
    }
    guard bytes[124...127].allSatisfy({ $0 == 0 }) else {
      throw AlfaCaptureClientError.malformedReservedBytes
    }
    return AlfaCaptureStatistics(
      transfers: bytes.readUInt64Capture(at: 8),
      frames: bytes.readUInt64Capture(at: 16),
      scanObservations: bytes.readUInt64Capture(at: 24),
      txStatuses: bytes.readUInt64Capture(at: 32),
      mcuEvents: bytes.readUInt64Capture(at: 40),
      auxiliaryPipelinePackets: bytes.readUInt64Capture(at: 48),
      malformedTransfers: bytes.readUInt64Capture(at: 56),
      incompleteTransfers: bytes.readUInt64Capture(at: 64),
      radiotapFailures: bytes.readUInt64Capture(at: 72),
      droppedMcuPackets: bytes.readUInt64Capture(at: 80),
      droppedCapturePackets: bytes.readUInt64Capture(at: 88),
      receivedTxStatuses: bytes.readUInt64Capture(at: 96),
      auxiliaryPackets: bytes.readUInt64Capture(at: 104),
      lastTxStatusWord: bytes.readUInt64Capture(at: 112),
      lastIoError: Int32(bitPattern: bytes.readUInt32Capture(at: 120))
    )
  }

  private static func decodeRxPhyDiagnostics(_ data: Data) throws
    -> AlfaRxPhyDiagnostics
  {
    guard data.count == 1112 else {
      throw AlfaCaptureClientError.invalidRxPhyDiagnosticsLength(data.count)
    }
    let bytes = [UInt8](data)
    let version = bytes.readUInt32Capture(at: 0)
    guard version == 4 else {
      throw AlfaCaptureClientError.unsupportedVersion(version)
    }
    let fieldCount = bytes.readUInt32Capture(at: 4)
    guard fieldCount == 131 else {
      throw AlfaCaptureClientError.invalidRxPhyDiagnosticsFieldCount(fieldCount)
    }
    guard bytes[709..<720].allSatisfy({ $0 == 0 }) else {
      throw AlfaCaptureClientError.malformedReservedBytes
    }

    var offset = 8
    func readCounters(_ count: Int) -> [UInt64] {
      let values = (0..<count).map { index in
        bytes.readUInt64Capture(at: offset + index * 8)
      }
      offset += count * 8
      return values
    }

    let base = readCounters(14)
    let ampduGroups = readCounters(8)
    let phyModes = readCounters(8)
    let bandwidths = readCounters(4)
    let spatialStreams = readCounters(8)
    let mcs = readCounters(32)
    let flags = bytes[611]
    let signalPathSampleCounts = (0..<4).map {
      bytes.readUInt64Capture(at: 632 + $0 * 8)
    }
    let signalPathDbmSums = (0..<4).map {
      Int64(bitPattern: bytes.readUInt64Capture(at: 664 + $0 * 8))
    }
    let signalPathMinimumDbm = (0..<4).map {
      Int8(bitPattern: bytes[696 + $0])
    }
    let signalPathMaximumDbm = (0..<4).map {
      Int8(bitPattern: bytes[700 + $0])
    }
    let lastSignalPathDbm = (0..<4).map {
      Int8(bitPattern: bytes[704 + $0])
    }

    return AlfaRxPhyDiagnostics(
      snapshotSequence: base[0],
      targetDataFrames: base[1],
      ampduFrames: base[2],
      nonAmpduFrames: base[3],
      missingAmpduStatusFrames: base[4],
      rateVectorFrames: base[5],
      missingRateVectorFrames: base[6],
      missingSequenceFrames: base[7],
      ampduGroups: base[8],
      ampduMpdus: base[9],
      ampduDescriptorFrames: base[10],
      maximumMpdusPerAmpdu: base[11],
      ampduFramesMissingTimestamp: base[12],
      uncountedMcsFrames: base[13],
      targetDataRetryFrames: bytes.readUInt64Capture(at: 720),
      targetAmpduRetryFrames: bytes.readUInt64Capture(at: 728),
      blockAckRequestFrames: bytes.readUInt64Capture(at: 736),
      blockAckRequestRetryFrames: bytes.readUInt64Capture(at: 744),
      blockAckFrames: bytes.readUInt64Capture(at: 752),
      observedFrameDescriptors: bytes.readUInt64Capture(at: 792),
      fcsErrorFrames: bytes.readUInt64Capture(at: 800),
      fcsErrorRateVectorFrames: bytes.readUInt64Capture(at: 808),
      peerFcsErrorFrames: bytes.readUInt64Capture(at: 816),
      qosAckPolicyCounts: (0..<4).map {
        bytes.readUInt64Capture(at: 760 + $0 * 8)
      },
      fcsErrorBandwidthCounts: (0..<4).map {
        bytes.readUInt64Capture(at: 824 + $0 * 8)
      },
      fcsErrorMcsCounts: (0..<32).map {
        bytes.readUInt64Capture(at: 856 + $0 * 8)
      },
      ampduGroupCounts: ampduGroups,
      phyModeCounts: phyModes,
      bandwidthCounts: bandwidths,
      spatialStreamCounts: spatialStreams,
      mcsCounts: mcs,
      signalPathSampleCounts: signalPathSampleCounts,
      signalPathDbmSums: signalPathDbmSums,
      signalPathMinimumDbm: signalPathMinimumDbm,
      signalPathMaximumDbm: signalPathMaximumDbm,
      lastSignalPathDbm: lastSignalPathDbm,
      lastEnabledSignalPaths: bytes[708],
      lastHardwareTimestamp: bytes.readUInt32Capture(at: 600),
      lastSequenceNumber: (flags & 1) != 0 ? bytes.readUInt16Capture(at: 604) : nil,
      lastAmpduStatus: bytes[606],
      lastSpatialStreams: bytes[607],
      lastMcs: bytes[608],
      lastBandwidth: bytes[609],
      lastPhyMode: bytes[610],
      lastRateVectorPresent: (flags & 2) != 0,
      currentAmpduTimestamp: (flags & 4) != 0 ? bytes.readUInt32Capture(at: 612) : nil,
      currentAmpduDescriptorFrames: bytes.readUInt64Capture(at: 616),
      currentAmpduMpdus: bytes.readUInt64Capture(at: 624)
    )
  }

  private static func decodeStationBssRlmDiagnostics(_ data: Data) throws
    -> AlfaStationBssRlmDiagnostics
  {
    guard data.count == 48 else {
      throw AlfaCaptureClientError.invalidStationBssRlmDiagnosticsLength(
        data.count
      )
    }
    let bytes = [UInt8](data)
    let version = bytes.readUInt32Capture(at: 0)
    guard version == 1 else {
      throw AlfaCaptureClientError.unsupportedVersion(version)
    }
    let fieldCount = bytes.readUInt32Capture(at: 4)
    guard fieldCount == 13 else {
      throw AlfaCaptureClientError.invalidStationBssRlmDiagnosticsFieldCount(
        fieldCount
      )
    }
    let flags = bytes[32]
    guard (flags & 0xfc) == 0,
      (flags & 2) == 0 || (flags & 1) != 0,
      bytes[33..<48].allSatisfy({ $0 == 0 })
    else {
      throw AlfaCaptureClientError.malformedReservedBytes
    }
    return AlfaStationBssRlmDiagnostics(
      sequence: bytes.readUInt64Capture(at: 8),
      primaryChannel: bytes.readUInt16Capture(at: 16),
      centerChannel: bytes.readUInt16Capture(at: 18),
      firmwareError: Int32(bitPattern: bytes.readUInt32Capture(at: 20)),
      sourceBand: bytes[24],
      sourceWidth: bytes[25],
      encodedPrimaryChannel: bytes[26],
      encodedCenterChannel: bytes[27],
      encodedBandwidth: bytes[28],
      encodedHtOperation: bytes[29],
      encodedSecondaryOffset: bytes[30],
      encodedBand: bytes[31],
      valid: (flags & 1) != 0,
      firmwareAccepted: (flags & 2) != 0
    )
  }

  private static func decodeRadioChannelCommandDiagnostics(_ data: Data) throws
    -> AlfaRadioChannelCommandDiagnostics
  {
    guard data.count == 48 else {
      throw AlfaCaptureClientError.invalidRadioChannelCommandDiagnosticsLength(
        data.count
      )
    }
    let bytes = [UInt8](data)
    let version = bytes.readUInt32Capture(at: 0)
    guard version == 1 else {
      throw AlfaCaptureClientError.unsupportedVersion(version)
    }
    let fieldCount = bytes.readUInt32Capture(at: 4)
    guard fieldCount == 17 else {
      throw AlfaCaptureClientError.invalidRadioChannelCommandDiagnosticsFieldCount(
        fieldCount
      )
    }
    let flags = bytes[37]
    guard (flags & 0xfc) == 0,
      (flags & 2) == 0 || (flags & 1) != 0,
      bytes[38..<48].allSatisfy({ $0 == 0 })
    else {
      throw AlfaCaptureClientError.malformedReservedBytes
    }
    return AlfaRadioChannelCommandDiagnostics(
      sequence: bytes.readUInt64Capture(at: 8),
      primaryChannel: bytes.readUInt16Capture(at: 16),
      centerChannel: bytes.readUInt16Capture(at: 18),
      commandError: Int32(bitPattern: bytes.readUInt32Capture(at: 20)),
      sourceBand: bytes[24],
      sourceWidth: bytes[25],
      commandIdentifier: bytes.readUInt16Capture(at: 26),
      encodedControlChannel: bytes[28],
      encodedCenterChannel: bytes[29],
      encodedBandwidth: bytes[30],
      encodedTxStreams: bytes[31],
      encodedRxStreams: bytes[32],
      encodedSwitchReason: bytes[33],
      encodedBandIndex: bytes[34],
      encodedCenterChannel2: bytes[35],
      encodedChannelBand: bytes[36],
      valid: (flags & 1) != 0,
      responseCompleted: (flags & 2) != 0
    )
  }

  private static func decodeBlockAckDiagnostics(_ data: Data) throws
    -> AlfaBlockAckDiagnostics
  {
    guard data.count == 112 else {
      throw AlfaCaptureClientError.invalidBlockAckDiagnosticsLength(data.count)
    }
    let bytes = [UInt8](data)
    let version = bytes.readUInt32Capture(at: 0)
    guard version == 1 else {
      throw AlfaCaptureClientError.unsupportedVersion(version)
    }
    let fieldCount = bytes.readUInt32Capture(at: 4)
    guard fieldCount == 27 else {
      throw AlfaCaptureClientError.invalidBlockAckDiagnosticsFieldCount(
        fieldCount
      )
    }

    func decodeRecord(at offset: Int, expectedAction: UInt8)
      throws -> AlfaBlockAckActionTxRecord
    {
      let flags = bytes[offset + 39]
      let valid = (flags & 1) != 0
      guard (flags & 0xe0) == 0,
        (flags & 2) == 0 || valid,
        (flags & 4) == 0 || (flags & 2) != 0,
        !valid || bytes[offset + 33] == expectedAction,
        bytes[(offset + 40)..<(offset + 48)].allSatisfy({ $0 == 0 })
      else {
        throw AlfaCaptureClientError.malformedReservedBytes
      }
      return AlfaBlockAckActionTxRecord(
        recordSequence: bytes.readUInt64Capture(at: offset),
        baselineSequence: bytes.readUInt64Capture(at: offset + 8),
        txStatusSequence: bytes.readUInt64Capture(at: offset + 16),
        frameSequenceNumber: bytes.readUInt16Capture(at: offset + 24),
        statusCode: bytes.readUInt16Capture(at: offset + 26),
        startingSequenceNumber: bytes.readUInt16Capture(at: offset + 28),
        windowSize: bytes.readUInt16Capture(at: offset + 30),
        packetIdentifier: bytes[offset + 32],
        action: bytes[offset + 33],
        dialogToken: bytes[offset + 34],
        trafficIdentifier: bytes[offset + 35],
        extensionData: (flags & 16) != 0 ? bytes[offset + 36] : nil,
        txStatusState: bytes[offset + 37],
        transmissionCount: bytes[offset + 38],
        valid: valid,
        txStatusReceived: (flags & 2) != 0,
        acknowledged: (flags & 4) != 0,
        amsduSupported: (flags & 8) != 0
      )
    }

    return AlfaBlockAckDiagnostics(
      snapshotSequence: bytes.readUInt64Capture(at: 8),
      request: try decodeRecord(at: 16, expectedAction: 0),
      response: try decodeRecord(at: 64, expectedAction: 1)
    )
  }
}

extension [UInt8] {
  fileprivate func readUInt16Capture(at offset: Int) -> UInt16 {
    UInt16(self[offset]) | (UInt16(self[offset + 1]) << 8)
  }

  fileprivate func readUInt32Capture(at offset: Int) -> UInt32 {
    UInt32(self[offset])
      | (UInt32(self[offset + 1]) << 8)
      | (UInt32(self[offset + 2]) << 16)
      | (UInt32(self[offset + 3]) << 24)
  }

  fileprivate func readUInt64Capture(at offset: Int) -> UInt64 {
    var value: UInt64 = 0
    for index in 0..<8 {
      value |= UInt64(self[offset + index]) << UInt64(index * 8)
    }
    return value
  }
}
