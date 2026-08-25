import Foundation
import IOKit

enum AlfaBluetoothL2CAPError: Error, Equatable {
  case malformedACLPacket
  case unexpectedContinuation
  case oversizedPayload(Int)
  case malformedSignalingPacket
  case connectionRejected(UInt16)
  case configurationRejected(UInt16)
  case negotiationTimedOut
  case malformedSDPResponse
  case sdpError(UInt16)
  case unsupportedSDPElement
  case aclCreditWaitTimedOut
  case aclFlowStopped
  case aclPacketExceedsControllerLimit(Int)
}

final class AlfaBluetoothACLFlowController: @unchecked Sendable {
  struct Snapshot: Equatable, Sendable {
    let availableCredits: Int
    let totalCredits: Int
    let submittedPackets: Int
    let successfulEvents: Int
    let eventReadTimeouts: Int
    let completionEvents: Int
    let completedPackets: Int
    let creditWaits: Int
    let totalCreditWaitMilliseconds: Int
    let maximumCreditWaitMilliseconds: Int
  }

  let maximumACLDataLength: Int

  private let condition = NSCondition()
  private let totalCredits: Int
  private var availableCredits: Int
  private var stopped = false
  private var submittedPackets = 0
  private var successfulEvents = 0
  private var eventReadTimeouts = 0
  private var completionEvents = 0
  private var completedPackets = 0
  private var creditWaits = 0
  private var totalCreditWaitSeconds = 0.0
  private var maximumCreditWaitSeconds = 0.0

  init(bufferInfo: AlfaBluetoothBufferInfo) {
    maximumACLDataLength = Int(bufferInfo.aclDataPacketLength)
    totalCredits = Int(bufferInfo.totalACLDataPackets)
    availableCredits = totalCredits
  }

  func write(_ packet: Data, using client: AlfaBluetoothClient) throws {
    guard packet.count >= 4,
      packet.count - 4 <= maximumACLDataLength
    else {
      throw AlfaBluetoothL2CAPError.aclPacketExceedsControllerLimit(
        max(0, packet.count - 4)
      )
    }
    try reserveCredit()
    do {
      try client.writeAclPacket(packet)
      condition.lock()
      submittedPackets += 1
      condition.unlock()
    } catch {
      restoreCredit()
      throw error
    }
  }

  func consume(_ event: Data) {
    let completed = Self.completedPacketCount(in: event)
    condition.lock()
    successfulEvents += 1
    if let completed, completed > 0 {
      completionEvents += 1
      completedPackets += completed
      availableCredits = min(totalCredits, availableCredits + completed)
      condition.broadcast()
    }
    condition.unlock()
  }

  func recordEventReadTimeout() {
    condition.lock()
    eventReadTimeouts += 1
    condition.unlock()
  }

  func snapshot() -> Snapshot {
    condition.lock()
    defer { condition.unlock() }
    return Snapshot(
      availableCredits: availableCredits,
      totalCredits: totalCredits,
      submittedPackets: submittedPackets,
      successfulEvents: successfulEvents,
      eventReadTimeouts: eventReadTimeouts,
      completionEvents: completionEvents,
      completedPackets: completedPackets,
      creditWaits: creditWaits,
      totalCreditWaitMilliseconds: Int(totalCreditWaitSeconds * 1_000),
      maximumCreditWaitMilliseconds: Int(maximumCreditWaitSeconds * 1_000)
    )
  }

  func stop() {
    condition.lock()
    stopped = true
    condition.broadcast()
    condition.unlock()
  }

  func throwIfStopped() throws {
    condition.lock()
    let stopped = stopped
    condition.unlock()
    if stopped {
      throw AlfaBluetoothL2CAPError.aclFlowStopped
    }
  }

  static func completedPacketCount(in event: Data) -> Int? {
    let bytes = [UInt8](event)
    guard bytes.count >= 3, bytes[0] == 0x13,
      Int(bytes[1]) + 2 == bytes.count
    else {
      return nil
    }
    let handleCount = Int(bytes[2])
    guard bytes.count == 3 + handleCount * 4 else {
      return nil
    }
    var completed = 0
    for offset in stride(from: 3, to: bytes.count, by: 4) {
      completed += Int(Self.uint16(bytes, at: offset + 2))
    }
    return completed
  }

  private func reserveCredit() throws {
    let deadline = Date(timeIntervalSinceNow: 5)
    condition.lock()
    defer { condition.unlock() }
    let waitStarted =
      availableCredits == 0
      ? Date.timeIntervalSinceReferenceDate
      : nil
    if waitStarted != nil {
      creditWaits += 1
    }
    defer {
      if let waitStarted {
        let duration = Date.timeIntervalSinceReferenceDate - waitStarted
        totalCreditWaitSeconds += duration
        maximumCreditWaitSeconds = max(maximumCreditWaitSeconds, duration)
      }
    }
    while availableCredits == 0, !stopped {
      guard condition.wait(until: deadline) else {
        throw AlfaBluetoothL2CAPError.aclCreditWaitTimedOut
      }
    }
    guard !stopped else {
      throw AlfaBluetoothL2CAPError.aclFlowStopped
    }
    availableCredits -= 1
  }

  private func restoreCredit() {
    condition.lock()
    availableCredits = min(totalCredits, availableCredits + 1)
    condition.signal()
    condition.unlock()
  }

  private static func uint16(_ bytes: [UInt8], at offset: Int) -> UInt16 {
    UInt16(bytes[offset]) | (UInt16(bytes[offset + 1]) << 8)
  }
}

struct AlfaBluetoothL2CAPPacket: Equatable, Sendable {
  let handle: UInt16
  let channelID: UInt16
  let payload: Data
}

struct AlfaBluetoothACLReassembler {
  private struct PartialPacket {
    var bytes: Data
    let expectedLength: Int
  }

  private var partialPackets: [UInt16: PartialPacket] = [:]

  mutating func consume(_ packet: Data) throws -> [AlfaBluetoothL2CAPPacket] {
    let bytes = [UInt8](packet)
    guard bytes.count >= 4 else {
      throw AlfaBluetoothL2CAPError.malformedACLPacket
    }
    let header = Self.littleEndianUInt16(bytes, at: 0)
    let handle = header & 0x0fff
    let boundaryFlag = (header >> 12) & 0x03
    let payloadLength = Int(Self.littleEndianUInt16(bytes, at: 2))
    guard bytes.count == payloadLength + 4 else {
      throw AlfaBluetoothL2CAPError.malformedACLPacket
    }
    let payload = Data(bytes[4...])

    if boundaryFlag == 0x01 {
      guard var partial = partialPackets[handle] else {
        throw AlfaBluetoothL2CAPError.unexpectedContinuation
      }
      partial.bytes.append(payload)
      guard partial.bytes.count <= partial.expectedLength else {
        partialPackets.removeValue(forKey: handle)
        throw AlfaBluetoothL2CAPError.malformedACLPacket
      }
      if partial.bytes.count == partial.expectedLength {
        partialPackets.removeValue(forKey: handle)
        return try Self.decodeComplete(handle: handle, bytes: partial.bytes)
      }
      partialPackets[handle] = partial
      return []
    }

    guard boundaryFlag == 0x00 || boundaryFlag == 0x02 else {
      throw AlfaBluetoothL2CAPError.malformedACLPacket
    }
    guard payload.count >= 4 else {
      throw AlfaBluetoothL2CAPError.malformedACLPacket
    }
    let l2capLength = Int(Self.littleEndianUInt16([UInt8](payload), at: 0))
    let expectedLength = 4 + l2capLength
    guard payload.count <= expectedLength else {
      throw AlfaBluetoothL2CAPError.malformedACLPacket
    }
    if payload.count == expectedLength {
      return try Self.decodeComplete(handle: handle, bytes: payload)
    }
    partialPackets[handle] = PartialPacket(
      bytes: payload,
      expectedLength: expectedLength
    )
    return []
  }

  static func makeACLPacket(
    handle: UInt16,
    channelID: UInt16,
    payload: Data,
    maximumPayloadLength: Int = 4_091,
    flushable: Bool = false
  ) throws -> [Data] {
    guard payload.count <= Int(UInt16.max) else {
      throw AlfaBluetoothL2CAPError.oversizedPayload(payload.count)
    }
    var l2cap = Data()
    l2cap.appendBluetoothUInt16(UInt16(payload.count))
    l2cap.appendBluetoothUInt16(channelID)
    l2cap.append(payload)
    guard maximumPayloadLength >= 4 else {
      throw AlfaBluetoothL2CAPError.oversizedPayload(maximumPayloadLength)
    }

    var packets: [Data] = []
    var offset = 0
    while offset < l2cap.count {
      let end = min(offset + maximumPayloadLength, l2cap.count)
      let boundaryFlag: UInt16 =
        offset == 0
        ? (flushable ? 0x02 : 0x00)
        : 0x01
      let fragment = l2cap[offset..<end]
      var acl = Data()
      acl.appendBluetoothUInt16(
        (handle & 0x0fff) | (boundaryFlag << 12)
      )
      acl.appendBluetoothUInt16(UInt16(fragment.count))
      acl.append(fragment)
      packets.append(acl)
      offset = end
    }
    return packets
  }

  private static func decodeComplete(
    handle: UInt16,
    bytes: Data
  ) throws -> [AlfaBluetoothL2CAPPacket] {
    let values = [UInt8](bytes)
    guard values.count >= 4 else {
      throw AlfaBluetoothL2CAPError.malformedACLPacket
    }
    let length = Int(littleEndianUInt16(values, at: 0))
    guard values.count == length + 4 else {
      throw AlfaBluetoothL2CAPError.malformedACLPacket
    }
    return [
      AlfaBluetoothL2CAPPacket(
        handle: handle,
        channelID: littleEndianUInt16(values, at: 2),
        payload: Data(values[4...])
      )
    ]
  }

  private static func littleEndianUInt16(
    _ bytes: [UInt8],
    at offset: Int
  ) -> UInt16 {
    UInt16(bytes[offset]) | (UInt16(bytes[offset + 1]) << 8)
  }
}

struct AlfaBluetoothL2CAPSignal: Equatable, Sendable {
  let code: UInt8
  let identifier: UInt8
  let data: Data

  var encoded: Data {
    var result = Data([code, identifier])
    result.appendBluetoothUInt16(UInt16(data.count))
    result.append(data)
    return result
  }

  static func decode(_ payload: Data) throws -> [Self] {
    let bytes = [UInt8](payload)
    var offset = 0
    var signals: [Self] = []
    while offset < bytes.count {
      guard offset + 4 <= bytes.count else {
        throw AlfaBluetoothL2CAPError.malformedSignalingPacket
      }
      let length = Int(
        UInt16(bytes[offset + 2]) | (UInt16(bytes[offset + 3]) << 8)
      )
      let end = offset + 4 + length
      guard end <= bytes.count else {
        throw AlfaBluetoothL2CAPError.malformedSignalingPacket
      }
      signals.append(
        Self(
          code: bytes[offset],
          identifier: bytes[offset + 1],
          data: Data(bytes[(offset + 4)..<end])
        )
      )
      offset = end
    }
    return signals
  }

  static func connectionRequest(
    identifier: UInt8,
    psm: UInt16,
    sourceChannelID: UInt16
  ) -> Self {
    var data = Data()
    data.appendBluetoothUInt16(psm)
    data.appendBluetoothUInt16(sourceChannelID)
    return Self(code: 0x02, identifier: identifier, data: data)
  }

  static func connectionResponse(
    identifier: UInt8,
    destinationChannelID: UInt16,
    sourceChannelID: UInt16,
    result: UInt16,
    status: UInt16 = 0
  ) -> Self {
    var data = Data()
    data.appendBluetoothUInt16(destinationChannelID)
    data.appendBluetoothUInt16(sourceChannelID)
    data.appendBluetoothUInt16(result)
    data.appendBluetoothUInt16(status)
    return Self(code: 0x03, identifier: identifier, data: data)
  }

  static func configurationRequest(
    identifier: UInt8,
    destinationChannelID: UInt16,
    mtu: UInt16
  ) -> Self {
    var data = Data()
    data.appendBluetoothUInt16(destinationChannelID)
    data.appendBluetoothUInt16(0)
    data.append(contentsOf: [0x01, 0x02])
    data.appendBluetoothUInt16(mtu)
    return Self(code: 0x04, identifier: identifier, data: data)
  }

  static func configurationResponse(
    identifier: UInt8,
    sourceChannelID: UInt16,
    result: UInt16 = 0
  ) -> Self {
    var data = Data()
    data.appendBluetoothUInt16(sourceChannelID)
    data.appendBluetoothUInt16(0)
    data.appendBluetoothUInt16(result)
    return Self(code: 0x05, identifier: identifier, data: data)
  }
}

struct AlfaBluetoothLEConnectionParameters: Equatable, Sendable {
  let minimumInterval: UInt16
  let maximumInterval: UInt16
  let latency: UInt16
  let supervisionTimeout: UInt16

  var isValid: Bool {
    guard minimumInterval >= 6,
      minimumInterval <= maximumInterval,
      maximumInterval <= 3_200,
      latency <= 499,
      supervisionTimeout >= 10,
      supervisionTimeout <= 3_200,
      maximumInterval < supervisionTimeout * 8
    else {
      return false
    }
    let maximumLatency = supervisionTimeout * 4 / maximumInterval - 1
    return latency <= maximumLatency
  }

  static func connectionUpdateRequest(
    from signal: AlfaBluetoothL2CAPSignal
  ) -> Self? {
    guard signal.code == 0x12,
      signal.identifier != 0,
      signal.data.count == 8
    else {
      return nil
    }
    let bytes = [UInt8](signal.data)
    return Self(
      minimumInterval: uint16(bytes, at: 0),
      maximumInterval: uint16(bytes, at: 2),
      latency: uint16(bytes, at: 4),
      supervisionTimeout: uint16(bytes, at: 6)
    )
  }

  static func connectionUpdateResponse(
    identifier: UInt8,
    accepted: Bool
  ) -> AlfaBluetoothL2CAPSignal {
    var data = Data()
    data.appendBluetoothUInt16(accepted ? 0 : 1)
    return AlfaBluetoothL2CAPSignal(
      code: 0x13,
      identifier: identifier,
      data: data
    )
  }

  private static func uint16(_ bytes: [UInt8], at offset: Int) -> UInt16 {
    UInt16(bytes[offset]) | (UInt16(bytes[offset + 1]) << 8)
  }
}

struct AlfaBluetoothL2CAPChannel: Equatable, Sendable {
  let psm: UInt16
  let localChannelID: UInt16
  let remoteChannelID: UInt16
  let mtu: UInt16
}

final class AlfaBluetoothClassicL2CAPSession {
  private struct PeerChannel {
    let psm: UInt16
    let localChannelID: UInt16
    let remoteChannelID: UInt16
    var mtu: UInt16
  }

  private let client: AlfaBluetoothClient
  private let readerClient: AlfaBluetoothClient
  private let handle: UInt16
  private let flowController: AlfaBluetoothACLFlowController?
  private let trace: ((String) -> Void)?
  private var reassembler = AlfaBluetoothACLReassembler()
  private var queuedPackets: [AlfaBluetoothL2CAPPacket] = []
  private var nextIdentifier: UInt8 = 1
  private var nextChannelID: UInt16 = 0x0040
  private var remoteChannelIDsByLocalChannelID: [UInt16: UInt16] = [:]
  private var peerChannelsByLocalChannelID: [UInt16: PeerChannel] = [:]

  init(
    client: AlfaBluetoothClient,
    readerClient: AlfaBluetoothClient? = nil,
    handle: UInt16,
    flowController: AlfaBluetoothACLFlowController? = nil,
    trace: ((String) -> Void)? = nil
  ) {
    self.client = client
    self.readerClient = readerClient ?? client
    self.handle = handle
    self.flowController = flowController
    self.trace = trace
  }

  func openChannel(
    psm: UInt16,
    mtu: UInt16 = 1_024,
    timeout: Duration = .seconds(10)
  ) throws -> AlfaBluetoothL2CAPChannel {
    let localChannelID = nextChannelID
    nextChannelID &+= 1
    let connectionIdentifier = allocateIdentifier()
    try sendSignal(
      .connectionRequest(
        identifier: connectionIdentifier,
        psm: psm,
        sourceChannelID: localChannelID
      )
    )
    let deadline = ContinuousClock.now + timeout
    var remoteChannelID: UInt16?
    while ContinuousClock.now < deadline, remoteChannelID == nil {
      let signal = try nextSignal(until: deadline)
      guard signal.code == 0x03,
        signal.identifier == connectionIdentifier,
        signal.data.count >= 8
      else {
        try handlePeerSignal(signal)
        continue
      }
      let values = [UInt8](signal.data)
      let result = Self.uint16(values, at: 4)
      if result == 0 {
        remoteChannelID = Self.uint16(values, at: 0)
      } else if result != 1 {
        throw AlfaBluetoothL2CAPError.connectionRejected(result)
      }
    }
    guard let remoteChannelID else {
      throw AlfaBluetoothL2CAPError.negotiationTimedOut
    }
    remoteChannelIDsByLocalChannelID[localChannelID] = remoteChannelID

    let configurationIdentifier = allocateIdentifier()
    try sendSignal(
      .configurationRequest(
        identifier: configurationIdentifier,
        destinationChannelID: remoteChannelID,
        mtu: mtu
      )
    )
    var localConfigured = false
    var remoteConfigured = false
    var transmitMTU: UInt16 = 672
    while ContinuousClock.now < deadline,
      !localConfigured || !remoteConfigured
    {
      let signal = try nextSignal(until: deadline)
      let values = [UInt8](signal.data)
      if signal.code == 0x05,
        signal.identifier == configurationIdentifier,
        values.count >= 6
      {
        let result = Self.uint16(values, at: 4)
        guard result == 0 else {
          throw AlfaBluetoothL2CAPError.configurationRejected(result)
        }
        localConfigured = Self.uint16(values, at: 2) & 0x0001 == 0
      } else if signal.code == 0x04, values.count >= 4 {
        let destinationChannelID = Self.uint16(values, at: 0)
        guard destinationChannelID == localChannelID else {
          try handlePeerSignal(signal)
          continue
        }
        try sendSignal(
          .configurationResponse(
            identifier: signal.identifier,
            sourceChannelID: remoteChannelID
          )
        )
        transmitMTU = Self.configurationMTU(values) ?? transmitMTU
        remoteConfigured = Self.uint16(values, at: 2) & 0x0001 == 0
      } else {
        try handlePeerSignal(signal)
      }
    }
    guard localConfigured, remoteConfigured else {
      throw AlfaBluetoothL2CAPError.negotiationTimedOut
    }
    return AlfaBluetoothL2CAPChannel(
      psm: psm,
      localChannelID: localChannelID,
      remoteChannelID: remoteChannelID,
      mtu: transmitMTU
    )
  }

  func send(
    _ payload: Data,
    on channel: AlfaBluetoothL2CAPChannel,
    flushable: Bool = false
  ) throws {
    trace?(
      "tx-l2cap cid=0x\(String(channel.remoteChannelID, radix: 16)) payload=\(Self.hexadecimal(payload))"
    )
    for packet in try AlfaBluetoothACLReassembler.makeACLPacket(
      handle: handle,
      channelID: channel.remoteChannelID,
      payload: payload,
      maximumPayloadLength: flowController?.maximumACLDataLength ?? 4_091,
      flushable: flushable
    ) {
      if let flowController {
        try flowController.write(packet, using: client)
      } else {
        try client.writeAclPacket(packet)
      }
    }
  }

  func receive(
    on channel: AlfaBluetoothL2CAPChannel,
    timeout: Duration = .seconds(10)
  ) throws -> Data {
    let deadline = ContinuousClock.now + timeout
    while ContinuousClock.now < deadline {
      if let index = queuedPackets.firstIndex(where: {
        $0.channelID == channel.localChannelID
      }) {
        return queuedPackets.remove(at: index).payload
      }
      if try handleQueuedPeerSignals() {
        continue
      }
      if try handleQueuedPeerServicePackets() {
        continue
      }
      do {
        try readNextACLPacket()
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      }
    }
    throw AlfaBluetoothL2CAPError.negotiationTimedOut
  }

  @discardableResult
  private func handleQueuedPeerSignals() throws -> Bool {
    guard
      let index = queuedPackets.firstIndex(where: {
        $0.channelID == 0x0001
      })
    else {
      return false
    }
    let packet = queuedPackets.remove(at: index)
    for signal in try AlfaBluetoothL2CAPSignal.decode(packet.payload) {
      try handlePeerSignal(signal)
    }
    return true
  }

  @discardableResult
  private func handleQueuedPeerServicePackets() throws -> Bool {
    guard
      let index = queuedPackets.firstIndex(where: {
        peerChannelsByLocalChannelID[$0.channelID] != nil
      })
    else {
      return false
    }
    let packet = queuedPackets.remove(at: index)
    guard
      let peerChannel = peerChannelsByLocalChannelID[packet.channelID]
    else {
      return true
    }
    if peerChannel.psm == 0x0001 {
      let response = AlfaBluetoothSDP.audioSourceResponse(
        to: packet.payload
      )
      try send(
        response,
        on: AlfaBluetoothL2CAPChannel(
          psm: peerChannel.psm,
          localChannelID: peerChannel.localChannelID,
          remoteChannelID: peerChannel.remoteChannelID,
          mtu: peerChannel.mtu
        )
      )
    }
    return true
  }

  private func nextSignal(
    until deadline: ContinuousClock.Instant
  ) throws -> AlfaBluetoothL2CAPSignal {
    while ContinuousClock.now < deadline {
      if let index = queuedPackets.firstIndex(where: {
        $0.channelID == 0x0001
      }) {
        let packet = queuedPackets.remove(at: index)
        let signals = try AlfaBluetoothL2CAPSignal.decode(packet.payload)
        guard let first = signals.first else {
          continue
        }
        if signals.count > 1 {
          for signal in signals.dropFirst().reversed() {
            queuedPackets.insert(
              AlfaBluetoothL2CAPPacket(
                handle: handle,
                channelID: 0x0001,
                payload: signal.encoded
              ),
              at: 0
            )
          }
        }
        return first
      }
      do {
        try readNextACLPacket()
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      }
    }
    throw AlfaBluetoothL2CAPError.negotiationTimedOut
  }

  private func readNextACLPacket() throws {
    let acl = try readerClient.readAclData()
    trace?("rx-acl \(Self.hexadecimal(acl))")
    let packets = try reassembler.consume(acl)
    for packet in packets where packet.handle == handle {
      trace?(
        "rx-l2cap cid=0x\(String(packet.channelID, radix: 16)) payload=\(Self.hexadecimal(packet.payload))"
      )
      queuedPackets.append(packet)
    }
  }

  private func handlePeerSignal(
    _ signal: AlfaBluetoothL2CAPSignal
  ) throws {
    let values = [UInt8](signal.data)
    switch signal.code {
    case 0x02 where values.count == 4:
      let psm = Self.uint16(values, at: 0)
      let remoteChannelID = Self.uint16(values, at: 2)
      guard psm == 0x0001 else {
        try sendSignal(
          .connectionResponse(
            identifier: signal.identifier,
            destinationChannelID: 0,
            sourceChannelID: remoteChannelID,
            result: 0x0002
          )
        )
        return
      }
      let localChannelID = nextChannelID
      nextChannelID &+= 1
      remoteChannelIDsByLocalChannelID[localChannelID] = remoteChannelID
      peerChannelsByLocalChannelID[localChannelID] = PeerChannel(
        psm: psm,
        localChannelID: localChannelID,
        remoteChannelID: remoteChannelID,
        mtu: 672
      )
      try sendSignal(
        .connectionResponse(
          identifier: signal.identifier,
          destinationChannelID: localChannelID,
          sourceChannelID: remoteChannelID,
          result: 0
        )
      )
      try sendSignal(
        .configurationRequest(
          identifier: allocateIdentifier(),
          destinationChannelID: remoteChannelID,
          mtu: 672
        )
      )
    case 0x04 where values.count >= 4:
      let localChannelID = Self.uint16(values, at: 0)
      guard
        let remoteChannelID = remoteChannelIDsByLocalChannelID[
          localChannelID
        ]
      else {
        return
      }
      try sendSignal(
        .configurationResponse(
          identifier: signal.identifier,
          sourceChannelID: remoteChannelID
        )
      )
      if var peerChannel = peerChannelsByLocalChannelID[localChannelID] {
        peerChannel.mtu = Self.configurationMTU(values) ?? peerChannel.mtu
        peerChannelsByLocalChannelID[localChannelID] = peerChannel
      }
    case 0x06 where values.count == 4:
      try sendSignal(
        AlfaBluetoothL2CAPSignal(
          code: 0x07,
          identifier: signal.identifier,
          data: signal.data
        )
      )
      let localChannelID = Self.uint16(values, at: 0)
      peerChannelsByLocalChannelID.removeValue(forKey: localChannelID)
      remoteChannelIDsByLocalChannelID.removeValue(forKey: localChannelID)
    case 0x08:
      try sendSignal(
        AlfaBluetoothL2CAPSignal(
          code: 0x09,
          identifier: signal.identifier,
          data: signal.data
        )
      )
    case 0x0a where values.count == 2:
      var response = signal.data
      response.appendBluetoothUInt16(1)
      try sendSignal(
        AlfaBluetoothL2CAPSignal(
          code: 0x0b,
          identifier: signal.identifier,
          data: response
        )
      )
    default:
      break
    }
  }

  private func sendSignal(_ signal: AlfaBluetoothL2CAPSignal) throws {
    trace?(
      "tx-signal code=0x\(String(signal.code, radix: 16)) id=\(signal.identifier) data=\(Self.hexadecimal(signal.data))"
    )
    for packet in try AlfaBluetoothACLReassembler.makeACLPacket(
      handle: handle,
      channelID: 0x0001,
      payload: signal.encoded
    ) {
      if let flowController {
        try flowController.write(packet, using: client)
      } else {
        try client.writeAclPacket(packet)
      }
    }
  }

  private func allocateIdentifier() -> UInt8 {
    let identifier = nextIdentifier
    nextIdentifier = nextIdentifier == UInt8.max ? 1 : nextIdentifier + 1
    return identifier
  }

  private static func uint16(_ bytes: [UInt8], at offset: Int) -> UInt16 {
    UInt16(bytes[offset]) | (UInt16(bytes[offset + 1]) << 8)
  }

  private static func configurationMTU(_ bytes: [UInt8]) -> UInt16? {
    var offset = 4
    while offset + 2 <= bytes.count {
      let type = bytes[offset] & 0x7f
      let length = Int(bytes[offset + 1])
      offset += 2
      guard offset + length <= bytes.count else {
        return nil
      }
      if type == 0x01, length == 2 {
        return uint16(bytes, at: offset)
      }
      offset += length
    }
    return nil
  }

  private static func hexadecimal(_ data: Data) -> String {
    data.map { String(format: "%02x", $0) }.joined()
  }
}

indirect enum AlfaBluetoothSDPElement: Equatable, Sendable {
  case nilValue
  case unsigned(UInt64)
  case signed(Int64)
  case uuid(Data)
  case text(Data)
  case boolean(Bool)
  case sequence([Self])
  case alternative([Self])
  case url(Data)
}

enum AlfaBluetoothSDP {
  private static let audioSourceRecordHandle: UInt32 = 0x0001_0001

  static func serviceSearchAttributeRequest(
    transactionID: UInt16,
    serviceUUID: UInt16,
    continuationState: Data = Data()
  ) -> Data {
    var parameters = Data([
      0x35, 0x03, 0x19,
      UInt8(serviceUUID >> 8), UInt8(truncatingIfNeeded: serviceUUID),
      0xff, 0xff,
      0x35, 0x05, 0x0a, 0x00, 0x00, 0xff, 0xff,
      UInt8(continuationState.count),
    ])
    parameters.append(continuationState)
    var request = Data([0x06])
    request.appendBluetoothBigEndian(transactionID)
    request.appendBluetoothBigEndian(UInt16(parameters.count))
    request.append(parameters)
    return request
  }

  static func audioSourceResponse(to request: Data) -> Data {
    let bytes = [UInt8](request)
    guard bytes.count >= 5 else {
      return errorResponse(transactionID: 0, code: 0x0003)
    }
    let transactionID = bigEndianUInt16(bytes, at: 1)
    guard Int(bigEndianUInt16(bytes, at: 3)) == bytes.count - 5 else {
      return errorResponse(transactionID: transactionID, code: 0x0003)
    }

    do {
      switch bytes[0] {
      case 0x02:
        var offset = 5
        let pattern = try parseElement(request, offset: &offset)
        guard offset + 3 <= bytes.count else {
          throw AlfaBluetoothL2CAPError.malformedSDPResponse
        }
        let maximumCount = Int(bigEndianUInt16(bytes, at: offset))
        let matches = searchPatternMatchesAudioSource(pattern)
        var parameters = Data()
        parameters.appendBluetoothBigEndian(UInt16(matches ? 1 : 0))
        parameters.appendBluetoothBigEndian(
          UInt16(matches && maximumCount > 0 ? 1 : 0)
        )
        if matches, maximumCount > 0 {
          appendBigEndian(audioSourceRecordHandle, to: &parameters)
        }
        parameters.append(0)
        return response(
          pdu: 0x03,
          transactionID: transactionID,
          parameters: parameters
        )
      case 0x04:
        guard bytes.count >= 12 else {
          throw AlfaBluetoothL2CAPError.malformedSDPResponse
        }
        let handle = bigEndianUInt32(bytes, at: 5)
        let maximumBytes = Int(bigEndianUInt16(bytes, at: 9))
        var offset = 11
        _ = try parseElement(request, offset: &offset)
        let continuationStart = try continuationOffset(
          bytes,
          at: offset
        )
        let attributes =
          handle == audioSourceRecordHandle
          ? audioSourceAttributeList()
          : sequence(Data())
        return attributeResponse(
          pdu: 0x05,
          transactionID: transactionID,
          attributes: attributes,
          maximumBytes: maximumBytes,
          offset: continuationStart
        )
      case 0x06:
        var offset = 5
        let pattern = try parseElement(request, offset: &offset)
        guard offset + 3 <= bytes.count else {
          throw AlfaBluetoothL2CAPError.malformedSDPResponse
        }
        let maximumBytes = Int(bigEndianUInt16(bytes, at: offset))
        offset += 2
        _ = try parseElement(request, offset: &offset)
        let continuationStart = try continuationOffset(
          bytes,
          at: offset
        )
        let attributes =
          searchPatternMatchesAudioSource(pattern)
          ? sequence(audioSourceAttributeList())
          : sequence(Data())
        return attributeResponse(
          pdu: 0x07,
          transactionID: transactionID,
          attributes: attributes,
          maximumBytes: maximumBytes,
          offset: continuationStart
        )
      default:
        return errorResponse(transactionID: transactionID, code: 0x0003)
      }
    } catch {
      return errorResponse(transactionID: transactionID, code: 0x0003)
    }
  }

  static func parseSearchAttributeResponse(
    _ response: Data,
    transactionID: UInt16
  ) throws -> (attributes: Data, continuationState: Data) {
    let bytes = [UInt8](response)
    guard bytes.count >= 8 else {
      throw AlfaBluetoothL2CAPError.malformedSDPResponse
    }
    if bytes[0] == 0x01, bytes.count >= 7 {
      throw AlfaBluetoothL2CAPError.sdpError(
        bigEndianUInt16(bytes, at: 5)
      )
    }
    guard bytes[0] == 0x07,
      bigEndianUInt16(bytes, at: 1) == transactionID,
      Int(bigEndianUInt16(bytes, at: 3)) == bytes.count - 5
    else {
      throw AlfaBluetoothL2CAPError.malformedSDPResponse
    }
    let attributeLength = Int(bigEndianUInt16(bytes, at: 5))
    let continuationOffset = 7 + attributeLength
    guard continuationOffset < bytes.count else {
      throw AlfaBluetoothL2CAPError.malformedSDPResponse
    }
    let continuationLength = Int(bytes[continuationOffset])
    guard continuationOffset + 1 + continuationLength == bytes.count else {
      throw AlfaBluetoothL2CAPError.malformedSDPResponse
    }
    return (
      Data(bytes[7..<continuationOffset]),
      Data(bytes[(continuationOffset + 1)...])
    )
  }

  static func parseElement(_ data: Data) throws -> AlfaBluetoothSDPElement {
    var offset = 0
    let element = try parseElement(data, offset: &offset)
    guard offset == data.count else {
      throw AlfaBluetoothL2CAPError.unsupportedSDPElement
    }
    return element
  }

  static func serviceRecords(
    from attributes: Data
  ) throws -> [[UInt16: AlfaBluetoothSDPElement]] {
    guard case .sequence(let records) = try parseElement(attributes) else {
      throw AlfaBluetoothL2CAPError.malformedSDPResponse
    }
    return try records.map { record in
      guard case .sequence(let fields) = record, fields.count.isMultiple(of: 2)
      else {
        throw AlfaBluetoothL2CAPError.malformedSDPResponse
      }
      var result: [UInt16: AlfaBluetoothSDPElement] = [:]
      var index = 0
      while index < fields.count {
        guard case .unsigned(let identifier) = fields[index],
          identifier <= UInt16.max
        else {
          throw AlfaBluetoothL2CAPError.malformedSDPResponse
        }
        result[UInt16(identifier)] = fields[index + 1]
        index += 2
      }
      return result
    }
  }

  static func hidReportDescriptor(
    in record: [UInt16: AlfaBluetoothSDPElement]
  ) -> Data? {
    guard case .sequence(let descriptors)? = record[0x0206] else {
      return nil
    }
    for descriptor in descriptors {
      guard case .sequence(let fields) = descriptor,
        fields.count >= 2,
        case .unsigned(let descriptorType) = fields[0],
        descriptorType == 0x22,
        case .text(let bytes) = fields[1]
      else {
        continue
      }
      return bytes
    }
    return nil
  }

  private static func parseElement(
    _ data: Data,
    offset: inout Int
  ) throws -> AlfaBluetoothSDPElement {
    let bytes = [UInt8](data)
    guard offset < bytes.count else {
      throw AlfaBluetoothL2CAPError.unsupportedSDPElement
    }
    let descriptor = bytes[offset]
    offset += 1
    let type = descriptor >> 3
    let sizeIndex = descriptor & 0x07
    let length: Int
    switch sizeIndex {
    case 0...4:
      length = 1 << sizeIndex
    case 5:
      guard offset < bytes.count else {
        throw AlfaBluetoothL2CAPError.unsupportedSDPElement
      }
      length = Int(bytes[offset])
      offset += 1
    case 6:
      guard offset + 2 <= bytes.count else {
        throw AlfaBluetoothL2CAPError.unsupportedSDPElement
      }
      length = Int(bigEndianUInt16(bytes, at: offset))
      offset += 2
    case 7:
      guard offset + 4 <= bytes.count else {
        throw AlfaBluetoothL2CAPError.unsupportedSDPElement
      }
      let value = bigEndianUInt32(bytes, at: offset)
      guard value <= Int.max else {
        throw AlfaBluetoothL2CAPError.unsupportedSDPElement
      }
      length = Int(value)
      offset += 4
    default:
      throw AlfaBluetoothL2CAPError.unsupportedSDPElement
    }
    if type == 0 {
      guard sizeIndex == 0 else {
        throw AlfaBluetoothL2CAPError.unsupportedSDPElement
      }
      return .nilValue
    }
    guard offset + length <= bytes.count else {
      throw AlfaBluetoothL2CAPError.unsupportedSDPElement
    }
    let value = Data(bytes[offset..<(offset + length)])
    offset += length
    switch type {
    case 1:
      return .unsigned(unsignedInteger(value))
    case 2:
      return .signed(signedInteger(value))
    case 3:
      return .uuid(value)
    case 4:
      return .text(value)
    case 5 where length == 1:
      return .boolean(value[0] != 0)
    case 6, 7:
      var childOffset = 0
      var children: [AlfaBluetoothSDPElement] = []
      while childOffset < value.count {
        children.append(try parseElement(value, offset: &childOffset))
      }
      return type == 6 ? .sequence(children) : .alternative(children)
    case 8:
      return .url(value)
    default:
      throw AlfaBluetoothL2CAPError.unsupportedSDPElement
    }
  }

  private static func searchPatternMatchesAudioSource(
    _ pattern: AlfaBluetoothSDPElement
  ) -> Bool {
    guard case .sequence(let elements) = pattern, !elements.isEmpty else {
      return false
    }
    let recordUUIDs: Set<UInt16> = [
      0x0019,
      0x0100,
      0x1002,
      0x110a,
      0x110d,
    ]
    return elements.allSatisfy { element in
      guard case .uuid(let data) = element,
        let uuid = bluetoothUUID16(data)
      else {
        return false
      }
      return recordUUIDs.contains(uuid)
    }
  }

  private static func bluetoothUUID16(_ data: Data) -> UInt16? {
    let bytes = [UInt8](data)
    if bytes.count == 2 {
      return bigEndianUInt16(bytes, at: 0)
    }
    if bytes.count == 4, bytes[0] == 0, bytes[1] == 0 {
      return bigEndianUInt16(bytes, at: 2)
    }
    return nil
  }

  private static func audioSourceAttributeList() -> Data {
    var attributes = Data()
    appendAttribute(
      0x0000,
      value: unsigned32(audioSourceRecordHandle),
      to: &attributes
    )
    appendAttribute(
      0x0001,
      value: sequence(uuid16(0x110a)),
      to: &attributes
    )

    var l2capDescriptor = Data()
    l2capDescriptor.append(uuid16(0x0100))
    l2capDescriptor.append(unsigned16(0x0019))
    var avdtpDescriptor = Data()
    avdtpDescriptor.append(uuid16(0x0019))
    avdtpDescriptor.append(unsigned16(0x0103))
    var protocols = Data()
    protocols.append(sequence(l2capDescriptor))
    protocols.append(sequence(avdtpDescriptor))
    appendAttribute(
      0x0004,
      value: sequence(protocols),
      to: &attributes
    )
    appendAttribute(
      0x0005,
      value: sequence(uuid16(0x1002)),
      to: &attributes
    )

    var profile = Data()
    profile.append(uuid16(0x110d))
    profile.append(unsigned16(0x0103))
    appendAttribute(
      0x0009,
      value: sequence(sequence(profile)),
      to: &attributes
    )
    appendAttribute(
      0x0100,
      value: text("Alfa Bluetooth Audio Source"),
      to: &attributes
    )
    appendAttribute(
      0x0311,
      value: unsigned16(0x0001),
      to: &attributes
    )
    return sequence(attributes)
  }

  private static func appendAttribute(
    _ identifier: UInt16,
    value: Data,
    to attributes: inout Data
  ) {
    attributes.append(unsigned16(identifier))
    attributes.append(value)
  }

  private static func unsigned16(_ value: UInt16) -> Data {
    Data([0x09, UInt8(value >> 8), UInt8(truncatingIfNeeded: value)])
  }

  private static func unsigned32(_ value: UInt32) -> Data {
    Data([
      0x0a,
      UInt8(truncatingIfNeeded: value >> 24),
      UInt8(truncatingIfNeeded: value >> 16),
      UInt8(truncatingIfNeeded: value >> 8),
      UInt8(truncatingIfNeeded: value),
    ])
  }

  private static func uuid16(_ value: UInt16) -> Data {
    Data([0x19, UInt8(value >> 8), UInt8(truncatingIfNeeded: value)])
  }

  private static func text(_ value: String) -> Data {
    let bytes = Data(value.utf8)
    guard bytes.count <= UInt8.max else {
      return Data([0x25, 0])
    }
    return Data([0x25, UInt8(bytes.count)]) + bytes
  }

  private static func sequence(_ contents: Data) -> Data {
    if contents.count <= UInt8.max {
      return Data([0x35, UInt8(contents.count)]) + contents
    }
    return Data([
      0x36,
      UInt8(truncatingIfNeeded: contents.count >> 8),
      UInt8(truncatingIfNeeded: contents.count),
    ]) + contents
  }

  private static func attributeResponse(
    pdu: UInt8,
    transactionID: UInt16,
    attributes: Data,
    maximumBytes: Int,
    offset: Int
  ) -> Data {
    guard maximumBytes > 0, offset <= attributes.count else {
      return errorResponse(transactionID: transactionID, code: 0x0005)
    }
    let count = min(attributes.count - offset, maximumBytes)
    let nextOffset = offset + count
    var parameters = Data()
    parameters.appendBluetoothBigEndian(UInt16(count))
    parameters.append(attributes[offset..<nextOffset])
    if nextOffset == attributes.count {
      parameters.append(0)
    } else {
      parameters.append(2)
      parameters.appendBluetoothBigEndian(UInt16(nextOffset))
    }
    return response(
      pdu: pdu,
      transactionID: transactionID,
      parameters: parameters
    )
  }

  private static func continuationOffset(
    _ bytes: [UInt8],
    at offset: Int
  ) throws -> Int {
    guard offset < bytes.count else {
      throw AlfaBluetoothL2CAPError.malformedSDPResponse
    }
    let length = Int(bytes[offset])
    guard offset + 1 + length == bytes.count else {
      throw AlfaBluetoothL2CAPError.malformedSDPResponse
    }
    if length == 0 {
      return 0
    }
    guard length == 2 else {
      throw AlfaBluetoothL2CAPError.malformedSDPResponse
    }
    return Int(bigEndianUInt16(bytes, at: offset + 1))
  }

  private static func errorResponse(
    transactionID: UInt16,
    code: UInt16
  ) -> Data {
    var parameters = Data()
    parameters.appendBluetoothBigEndian(code)
    return response(
      pdu: 0x01,
      transactionID: transactionID,
      parameters: parameters
    )
  }

  private static func response(
    pdu: UInt8,
    transactionID: UInt16,
    parameters: Data
  ) -> Data {
    var result = Data([pdu])
    result.appendBluetoothBigEndian(transactionID)
    result.appendBluetoothBigEndian(UInt16(parameters.count))
    result.append(parameters)
    return result
  }

  private static func appendBigEndian(
    _ value: UInt32,
    to data: inout Data
  ) {
    data.append(UInt8(truncatingIfNeeded: value >> 24))
    data.append(UInt8(truncatingIfNeeded: value >> 16))
    data.append(UInt8(truncatingIfNeeded: value >> 8))
    data.append(UInt8(truncatingIfNeeded: value))
  }

  private static func unsignedInteger(_ data: Data) -> UInt64 {
    data.suffix(8).reduce(UInt64(0)) { ($0 << 8) | UInt64($1) }
  }

  private static func signedInteger(_ data: Data) -> Int64 {
    let unsigned = unsignedInteger(data)
    let bits = min(data.count, 8) * 8
    guard bits > 0, bits < 64, unsigned & (UInt64(1) << (bits - 1)) != 0
    else {
      return Int64(bitPattern: unsigned)
    }
    return Int64(bitPattern: unsigned | (~UInt64(0) << bits))
  }

  private static func bigEndianUInt16(
    _ bytes: [UInt8],
    at offset: Int
  ) -> UInt16 {
    (UInt16(bytes[offset]) << 8) | UInt16(bytes[offset + 1])
  }

  private static func bigEndianUInt32(
    _ bytes: [UInt8],
    at offset: Int
  ) -> UInt32 {
    (UInt32(bytes[offset]) << 24)
      | (UInt32(bytes[offset + 1]) << 16)
      | (UInt32(bytes[offset + 2]) << 8)
      | UInt32(bytes[offset + 3])
  }
}

struct AlfaBluetoothSDPClient {
  private let session: AlfaBluetoothClassicL2CAPSession
  private let channel: AlfaBluetoothL2CAPChannel
  private var nextTransactionID: UInt16 = 1

  init(session: AlfaBluetoothClassicL2CAPSession) throws {
    self.session = session
    channel = try session.openChannel(psm: 0x0001)
  }

  mutating func records(
    serviceUUID: UInt16
  ) throws -> [[UInt16: AlfaBluetoothSDPElement]] {
    let transactionID = nextTransactionID
    nextTransactionID &+= 1
    var continuation = Data()
    var attributes = Data()
    repeat {
      try session.send(
        AlfaBluetoothSDP.serviceSearchAttributeRequest(
          transactionID: transactionID,
          serviceUUID: serviceUUID,
          continuationState: continuation
        ),
        on: channel
      )
      let response = try session.receive(on: channel)
      let parsed = try AlfaBluetoothSDP.parseSearchAttributeResponse(
        response,
        transactionID: transactionID
      )
      attributes.append(parsed.attributes)
      continuation = parsed.continuationState
    } while !continuation.isEmpty
    return try AlfaBluetoothSDP.serviceRecords(from: attributes)
  }
}

extension Data {
  fileprivate mutating func appendBluetoothUInt16(_ value: UInt16) {
    append(UInt8(truncatingIfNeeded: value))
    append(UInt8(value >> 8))
  }

  fileprivate mutating func appendBluetoothBigEndian(_ value: UInt16) {
    append(UInt8(value >> 8))
    append(UInt8(truncatingIfNeeded: value))
  }
}
