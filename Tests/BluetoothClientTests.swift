import Foundation

private final class StubBluetoothTransport: AlfaBluetoothControlTransport {
  struct Call {
    let selector: UInt32
    let input: Data
    let outputSize: Int
  }

  private(set) var calls: [Call] = []
  var disconnectStatus: UInt8 = 0
  var events: [Data] = []
  var commandStatuses: [UInt16: [UInt8]] = [:]

  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    calls.append(Call(selector: selector, input: input, outputSize: outputSize))
    if selector == 4 {
      var status = Data()
      status.appendInteger(UInt32(1))
      status.appendInteger(UInt32(AlfaBluetoothFirmwareState.initialized.rawValue))
      status.appendInteger(UInt64(5_000))
      status.appendInteger(UInt64(5_000))
      status.appendInteger(UInt32(0x7961))
      status.appendInteger(UInt32(0x8a01))
      status.appendInteger(UInt32(0x20))
      status.appendInteger(UInt32(0))
      return status
    }
    let opcodes: [UInt32: UInt16] = [
      5: 0x0c03,
      13: 0x0c01,
      14: 0x2001,
    ]
    if let opcode = opcodes[selector] {
      return commandComplete(opcode: opcode, parameters: Data())
    }
    if selector == 6 {
      return commandComplete(
        opcode: 0x1001,
        parameters: Data([0x0d, 0x34, 0x12, 0x0d, 0x46, 0x00, 0x78, 0x56])
      )
    }
    if selector == 7 {
      return commandComplete(
        opcode: 0x1009,
        parameters: Data([0x66, 0x55, 0x44, 0x33, 0x22, 0x11])
      )
    }
    if selector == 15 {
      let bytes = [UInt8](input)
      let opcode = UInt16(bytes[0]) | (UInt16(bytes[1]) << 8)
      if opcode == 0x0401 {
        return Data([
          0x0f, 0x04, 0x00, 0x01,
          UInt8(truncatingIfNeeded: opcode), UInt8(opcode >> 8),
        ])
      }
      if opcode == 0x1005 {
        return commandComplete(
          opcode: opcode,
          parameters: Data([0xfd, 0x03, 0x00, 0x08, 0x00, 0x00, 0x00])
        )
      }
      if opcode == 0x0406 {
        return commandComplete(
          opcode: opcode,
          status: disconnectStatus,
          parameters: Data()
        )
      }
      if var statuses = commandStatuses[opcode], !statuses.isEmpty {
        let status = statuses.removeFirst()
        commandStatuses[opcode] = statuses
        return commandComplete(
          opcode: opcode,
          status: status,
          parameters: Data()
        )
      }
      return commandComplete(
        opcode: opcode,
        parameters: Data([0x34, 0x12])
      )
    }
    if selector == 16 {
      return Data([0x01, 0x20, 0x03, 0x00, 0xaa, 0xbb, 0xcc])
    }
    if selector == 11, !events.isEmpty {
      return events.removeFirst()
    }
    return Data()
  }

  private func commandComplete(
    opcode: UInt16,
    status: UInt8 = 0,
    parameters: Data
  ) -> Data {
    var event = Data([0x0e, UInt8(4 + parameters.count), 0x01])
    event.appendInteger(opcode)
    event.append(status)
    event.append(parameters)
    return event
  }
}

extension Data {
  fileprivate mutating func appendInteger<T: FixedWidthInteger>(_ value: T) {
    var littleEndian = value.littleEndian
    Swift.withUnsafeBytes(of: &littleEndian) { append(contentsOf: $0) }
  }
}

@main
private enum BluetoothClientTests {
  static func main() throws {
    let transport = StubBluetoothTransport()
    let firmware = Data((0..<5_000).map { UInt8(truncatingIfNeeded: $0) })
    let status = try AlfaBluetoothClient(transport: transport).load(
      firmware: firmware
    )

    precondition(transport.calls.map(\.selector) == [1, 2, 2, 3, 4])
    precondition(transport.calls[0].input.count == 16)
    precondition(transport.calls[1].input.count == 4_096)
    precondition(transport.calls[2].input.count == 16 + 920)
    precondition(status.deviceIdentifier == 0x7961)
    precondition(status.firmwareVersion == 0x8a01)
    precondition(status.firmwareFlavor == 0x20)

    let controller = try AlfaBluetoothClient(
      transport: transport
    ).initializeHci()
    precondition(
      Array(transport.calls.suffix(5)).map(\.selector) == [
        5, 13, 14, 6, 7,
      ])
    precondition(controller.address == "11:22:33:44:55:66")
    precondition(controller.hciVersion == 0x0d)
    precondition(controller.hciRevision == 0x1234)
    precondition(controller.manufacturer == 0x0046)
    precondition(controller.lmpVersion == 0x0d)
    precondition(controller.lmpSubversion == 0x5678)

    try AlfaBluetoothClient(transport: transport).cancelPendingEventRead()
    precondition(transport.calls.last?.selector == 12)
    precondition(transport.calls.last?.input.isEmpty == true)
    precondition(transport.calls.last?.outputSize == 0)

    let inquiry = try AlfaBluetoothClient(
      transport: transport
    ).sendCommand(
      opcode: 0x0401,
      parameters: Data([0x33, 0x8b, 0x9e, 0x08, 0x00])
    )
    precondition(inquiry.kind == .status)
    precondition(inquiry.opcode == 0x0401)
    precondition(inquiry.status == 0)
    precondition(transport.calls.last?.selector == 15)
    precondition(
      transport.calls.last?.input
        == Data([0x01, 0x04, 0x05, 0x33, 0x8b, 0x9e, 0x08, 0x00])
    )

    let complete = try AlfaBluetoothClient(
      transport: transport
    ).sendCommand(opcode: 0x1004)
    precondition(complete.kind == .complete)
    precondition(complete.parameters == Data([0x34, 0x12]))

    let bufferInfo = try AlfaBluetoothClient(
      transport: transport
    ).readBufferSize()
    precondition(
      bufferInfo
        == AlfaBluetoothBufferInfo(
          aclDataPacketLength: 1_021,
          totalACLDataPackets: 8
        )
    )

    try AlfaBluetoothClient(
      transport: transport
    ).configureClassicDiscovery()
    precondition(
      transport.calls.last?.input == Data([0x45, 0x0c, 0x01, 0x02])
    )

    let extendedScanningPhys = try AlfaBluetoothClient(
      transport: transport
    ).startPreferredDiscovery()
    precondition(extendedScanningPhys == 0x05)
    precondition(
      transport.calls.suffix(2).map(\.input)
        == [
          Data([
            0x41, 0x20, 0x0d,
            0x00, 0x00, 0x05,
            0x01, 0x60, 0x00, 0x30, 0x00,
            0x01, 0x60, 0x00, 0x30, 0x00,
          ]),
          Data([0x42, 0x20, 0x06, 0x01, 0, 0, 0, 0, 0]),
        ]
    )
    try AlfaBluetoothClient(
      transport: transport
    ).stopDiscovery(extendedScanningPhys: extendedScanningPhys)
    precondition(
      transport.calls.last?.input
        == Data([0x42, 0x20, 0x06, 0x00, 0, 0, 0, 0, 0])
    )

    try AlfaBluetoothClient(transport: transport).createClassicConnection(
      address: "11:22:33:44:55:66",
      pageScanRepetitionMode: 1,
      clockOffset: 0x5678
    )
    precondition(
      transport.calls.last?.input
        == Data([
          0x05, 0x04, 0x0d,
          0x66, 0x55, 0x44, 0x33, 0x22, 0x11,
          0x18, 0xcc, 0x01, 0x00, 0x78, 0xd6, 0x01,
        ])
    )

    try AlfaBluetoothClient(transport: transport).prepareClassicAudioLink(
      handle: 0x0234
    )
    precondition(
      transport.calls.suffix(2).map(\.input)
        == [
          Data([0x0d, 0x08, 0x04, 0x34, 0x02, 0x01, 0x00]),
          Data([0x04, 0x08, 0x02, 0x34, 0x02]),
        ]
    )

    try AlfaBluetoothClient(transport: transport).disconnect(handle: 0x0234)
    precondition(
      transport.calls.last?.input == Data([0x06, 0x04, 0x03, 0x34, 0x02, 0x13])
    )
    transport.disconnectStatus = 0x02
    try AlfaBluetoothClient(transport: transport).disconnect(handle: 0x0234)
    transport.disconnectStatus = 0x0c
    do {
      try AlfaBluetoothClient(transport: transport).disconnect(handle: 0x0234)
      assertionFailure("Expected disconnect rejection")
    } catch let error as AlfaBluetoothClientError {
      precondition(error == .hciCommandFailed(0x0406, 0x0c))
    }
    transport.disconnectStatus = 0

    try AlfaBluetoothClient(transport: transport).createLowEnergyConnection(
      address: "11:22:33:44:55:66",
      addressType: 1
    )
    precondition(transport.calls.last?.input.prefix(3) == Data([0x0d, 0x20, 0x19]))
    precondition(transport.calls.last?.input.count == 28)

    try AlfaBluetoothClient(transport: transport).updateLowEnergyConnection(
      handle: 0x0345,
      parameters: AlfaBluetoothLEConnectionParameters(
        minimumInterval: 6,
        maximumInterval: 12,
        latency: 0,
        supervisionTimeout: 500
      )
    )
    precondition(
      transport.calls.last?.input
        == Data([
          0x13, 0x20, 0x0e,
          0x45, 0x03,
          0x06, 0x00,
          0x0c, 0x00,
          0x00, 0x00,
          0xf4, 0x01,
          0x00, 0x00,
          0x00, 0x00,
        ])
    )

    try AlfaBluetoothClient(transport: transport).createLowEnergyConnection(
      address: "11:22:33:44:55:66",
      addressType: 1,
      initiatingPhys: 0x05
    )
    precondition(transport.calls.last?.input.prefix(3) == Data([0x43, 0x20, 0x2a]))
    precondition(transport.calls.last?.input.count == 45)
    precondition(
      transport.calls.last?.input[3..<13]
        == Data([
          0x00, 0x00, 0x01,
          0x66, 0x55, 0x44, 0x33, 0x22, 0x11,
          0x05,
        ])
    )

    transport.commandStatuses = [
      0x200d: [0x0c],
      0x2043: [0x0c, 0x00],
    ]
    transport.events = [
      Data([
        0x3e, 0x13, 0x01, 0x02, 0x00, 0x00, 0x00, 0x01,
        0x66, 0x55, 0x44, 0x33, 0x22, 0x11,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      ])
    ]
    try AlfaBluetoothClient(transport: transport).createLowEnergyConnection(
      address: "11:22:33:44:55:66",
      addressType: 1
    )
    precondition(
      transport.calls.suffix(5).map(\.selector) == [15, 15, 15, 11, 15]
    )
    precondition(
      transport.calls.suffix(5).compactMap { call -> UInt16? in
        guard call.selector == 15 else {
          return nil
        }
        return UInt16(call.input[0]) | (UInt16(call.input[1]) << 8)
      } == [0x200d, 0x2043, 0x200e, 0x2043]
    )
    transport.commandStatuses = [:]

    transport.events = [
      Data([
        0x3e, 0x13, 0x01, 0x02, 0x00, 0x00, 0x00, 0x01,
        0x66, 0x55, 0x44, 0x33, 0x22, 0x11,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      ])
    ]
    try AlfaBluetoothClient(
      transport: transport
    ).cancelLowEnergyConnectionAndWait()
    precondition(
      transport.calls.suffix(2).map(\.selector) == [15, 11]
    )
    precondition(
      transport.calls.dropLast().last?.input == Data([0x0e, 0x20, 0x00])
    )

    transport.events = [
      Data([
        0x3e, 0x13, 0x01, 0x00, 0x45, 0x03, 0x00, 0x01,
        0x66, 0x55, 0x44, 0x33, 0x22, 0x11,
        0x18, 0x00, 0x00, 0x00, 0xf4, 0x01, 0x00,
      ])
    ]
    try AlfaBluetoothClient(
      transport: transport
    ).cancelLowEnergyConnectionAndWait()
    precondition(
      transport.calls.suffix(3).map(\.selector) == [15, 11, 15]
    )
    precondition(
      transport.calls.last?.input
        == Data([0x06, 0x04, 0x03, 0x45, 0x03, 0x13])
    )

    let classicConnection = AlfaBluetoothClient.parseConnectionComplete(
      Data([
        0x03, 0x0b, 0x00, 0x34, 0x02,
        0x66, 0x55, 0x44, 0x33, 0x22, 0x11,
        0x01, 0x00,
      ])
    )
    precondition(classicConnection?.status == 0)
    precondition(classicConnection?.handle == 0x0234)
    precondition(classicConnection?.address == "11:22:33:44:55:66")
    precondition(classicConnection?.transport == .classic)

    let lowEnergyConnection = AlfaBluetoothClient.parseConnectionComplete(
      Data([
        0x3e, 0x13, 0x01, 0x00, 0x45, 0x03, 0x00, 0x01,
        0x66, 0x55, 0x44, 0x33, 0x22, 0x11,
        0x18, 0x00, 0x00, 0x00, 0xf4, 0x01, 0x00,
      ])
    )
    precondition(lowEnergyConnection?.handle == 0x0345)
    precondition(lowEnergyConnection?.addressType == 1)
    precondition(lowEnergyConnection?.transport == .lowEnergy)

    let confirmation = AlfaBluetoothClient.parseSecurityEvent(
      Data([
        0x33, 0x0a,
        0x66, 0x55, 0x44, 0x33, 0x22, 0x11,
        0x40, 0xe2, 0x01, 0x00,
      ])
    )
    precondition(
      confirmation
        == .userConfirmationRequest(
          address: "11:22:33:44:55:66",
          numericValue: 123_456
        )
    )

    let linkKey = Data((0..<16).map(UInt8.init))
    let notification = AlfaBluetoothClient.parseSecurityEvent(
      Data([0x18, 0x17, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11])
        + linkKey + Data([0x08])
    )
    precondition(
      notification
        == .linkKeyNotification(
          address: "11:22:33:44:55:66",
          key: linkKey,
          keyType: 0x08
        )
    )

    let encrypted = AlfaBluetoothClient.parseSecurityEvent(
      Data([0x08, 0x04, 0x00, 0x34, 0x02, 0x01])
    )
    precondition(
      encrypted
        == .encryptionChanged(status: 0, handle: 0x0234, enabled: true)
    )

    let refreshed = AlfaBluetoothClient.parseSecurityEvent(
      Data([0x30, 0x03, 0x00, 0x34, 0x02])
    )
    precondition(
      refreshed
        == .encryptionKeyRefreshed(status: 0, handle: 0x0234)
    )

    let disconnected = AlfaBluetoothClient.parseSecurityEvent(
      Data([0x05, 0x04, 0x00, 0x34, 0x02, 0x3d])
    )
    precondition(
      disconnected
        == .disconnectionComplete(
          status: 0,
          handle: 0x0234,
          reason: 0x3d
        )
    )

    var eventTracker = AlfaBluetoothHCIConnectionEventTracker(
      handle: 0x0234
    )
    eventTracker.consume(Data([0x13, 0x05, 0x01, 0x34, 0x02, 0x01, 0x00]))
    eventTracker.consume(
      Data([
        0x3e, 0x0a, 0x03, 0x00, 0x34, 0x02,
        0x06, 0x00, 0x14, 0x00, 0x2c, 0x01,
      ])
    )
    eventTracker.consume(
      Data([0x05, 0x04, 0x00, 0x35, 0x02, 0x08])
    )
    eventTracker.consume(
      Data([0x05, 0x04, 0x00, 0x34, 0x02, 0x3d])
    )
    precondition(
      eventTracker.snapshot
        == AlfaBluetoothHCIConnectionEventSnapshot(
          completedPacketEvents: 1,
          connectionUpdateEvents: 1,
          otherEvents: 1,
          disconnection: AlfaBluetoothLinkDisconnection(
            status: 0,
            handle: 0x0234,
            reason: 0x3d
          )
        )
    )

    let acl = try AlfaBluetoothClient(transport: transport).readAclData()
    precondition(acl == Data([0x01, 0x20, 0x03, 0x00, 0xaa, 0xbb, 0xcc]))
    try AlfaBluetoothClient(transport: transport).writeAclPacket(acl)
    precondition(transport.calls.last?.selector == 17)
    precondition(transport.calls.last?.input == acl)
    try AlfaBluetoothClient(transport: transport).cancelPendingAclRead()
    precondition(transport.calls.last?.selector == 18)

    let gapNameRequest = AlfaBluetoothClient.makeGapDeviceNameRequest(
      handle: 0x0345
    )
    precondition(
      gapNameRequest
        == Data([
          0x45, 0x03, 0x0b, 0x00,
          0x07, 0x00, 0x04, 0x00,
          0x08, 0x01, 0x00, 0xff, 0xff, 0x00, 0x2a,
        ])
    )
    let gapNameResponse = Data([
      0x45, 0x23, 0x10, 0x00,
      0x0c, 0x00, 0x04, 0x00,
      0x09, 0x0a, 0x03, 0x00,
      0x4d, 0x58, 0x20, 0x4d, 0x6f, 0x75, 0x73, 0x65,
    ])
    precondition(
      AlfaBluetoothClient.parseGapDeviceName(
        gapNameResponse,
        handle: 0x0345
      ) == "MX Mouse"
    )
    precondition(
      AlfaBluetoothClient.parseGapDeviceName(
        gapNameResponse,
        handle: 0x0346
      ) == nil
    )

    do {
      try AlfaBluetoothClient(transport: transport).writeAclPacket(
        Data([0x01, 0x20, 0x04, 0x00, 0xaa])
      )
      assertionFailure("Expected malformed ACL packet")
    } catch let error as AlfaBluetoothClientError {
      precondition(error == .malformedAclPacket)
    }

    do {
      _ = try AlfaBluetoothClient(transport: transport).load(firmware: Data())
      assertionFailure("Expected invalid firmware size")
    } catch let error as AlfaBluetoothClientError {
      precondition(error == .invalidFirmwareSize(0))
    }
  }
}
