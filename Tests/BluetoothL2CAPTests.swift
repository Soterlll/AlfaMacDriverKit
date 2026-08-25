import Foundation

extension Data {
  fileprivate mutating func appendTestUInt16(_ value: UInt16) {
    append(UInt8(truncatingIfNeeded: value))
    append(UInt8(value >> 8))
  }
}

private final class ScriptedL2CAPTransport: AlfaBluetoothControlTransport {
  private var aclReads: [Data]
  private(set) var aclWrites: [Data] = []

  init(aclReads: [Data]) {
    self.aclReads = aclReads
  }

  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    switch selector {
    case 16:
      precondition(!aclReads.isEmpty)
      return aclReads.removeFirst()
    case 17:
      aclWrites.append(input)
      return Data()
    default:
      preconditionFailure("Unexpected Bluetooth selector \(selector)")
    }
  }
}

@main
private enum BluetoothL2CAPTests {
  static func main() throws {
    let payload = Data((0..<20).map(UInt8.init))
    let fragments = try AlfaBluetoothACLReassembler.makeACLPacket(
      handle: 0x0123,
      channelID: 0x0040,
      payload: payload,
      maximumPayloadLength: 10
    )
    precondition(fragments.count == 3)
    precondition(fragments[0].prefix(2) == Data([0x23, 0x01]))
    precondition(fragments[1].prefix(2) == Data([0x23, 0x11]))

    let flushable = try AlfaBluetoothACLReassembler.makeACLPacket(
      handle: 0x0123,
      channelID: 0x0040,
      payload: Data([0xaa]),
      flushable: true
    )
    precondition(flushable[0].prefix(2) == Data([0x23, 0x21]))

    precondition(
      AlfaBluetoothACLFlowController.completedPacketCount(
        in: Data([
          0x13, 0x09, 0x02,
          0x23, 0x01, 0x04, 0x00,
          0x24, 0x01, 0x02, 0x00,
        ])
      ) == 6
    )
    precondition(
      AlfaBluetoothACLFlowController.completedPacketCount(
        in: Data([0x13, 0x05, 0x01, 0x23, 0x01])
      ) == nil
    )

    var reassembler = AlfaBluetoothACLReassembler()
    let firstFragmentResult = try reassembler.consume(fragments[0])
    let secondFragmentResult = try reassembler.consume(fragments[1])
    precondition(firstFragmentResult.isEmpty)
    precondition(secondFragmentResult.isEmpty)
    let reassembled = try reassembler.consume(fragments[2])
    precondition(
      reassembled == [
        AlfaBluetoothL2CAPPacket(
          handle: 0x0123,
          channelID: 0x0040,
          payload: payload
        )
      ]
    )

    let connection = AlfaBluetoothL2CAPSignal.connectionRequest(
      identifier: 7,
      psm: 0x0011,
      sourceChannelID: 0x0041
    )
    precondition(
      connection.encoded
        == Data([0x02, 0x07, 0x04, 0x00, 0x11, 0x00, 0x41, 0x00])
    )
    let decodedSignals = try AlfaBluetoothL2CAPSignal.decode(
      connection.encoded
    )
    precondition(decodedSignals == [connection])

    let refusedConnection = AlfaBluetoothL2CAPSignal.connectionResponse(
      identifier: 9,
      destinationChannelID: 0,
      sourceChannelID: 0x0480,
      result: 0x0002
    )
    precondition(
      refusedConnection.encoded
        == Data([
          0x03, 0x09, 0x08, 0x00,
          0x00, 0x00, 0x80, 0x04,
          0x02, 0x00, 0x00, 0x00,
        ])
    )

    var connectionParametersData = Data()
    connectionParametersData.appendTestUInt16(6)
    connectionParametersData.appendTestUInt16(12)
    connectionParametersData.appendTestUInt16(0)
    connectionParametersData.appendTestUInt16(500)
    let connectionParametersSignal = AlfaBluetoothL2CAPSignal(
      code: 0x12,
      identifier: 3,
      data: connectionParametersData
    )
    let connectionParameters =
      AlfaBluetoothLEConnectionParameters.connectionUpdateRequest(
        from: connectionParametersSignal
      )
    precondition(
      connectionParameters
        == AlfaBluetoothLEConnectionParameters(
          minimumInterval: 6,
          maximumInterval: 12,
          latency: 0,
          supervisionTimeout: 500
        )
    )
    precondition(connectionParameters?.isValid == true)
    precondition(
      AlfaBluetoothLEConnectionParameters.connectionUpdateResponse(
        identifier: 3,
        accepted: true
      ).encoded == Data([0x13, 0x03, 0x02, 0x00, 0x00, 0x00])
    )
    precondition(
      AlfaBluetoothLEConnectionParameters(
        minimumInterval: 12,
        maximumInterval: 6,
        latency: 0,
        supervisionTimeout: 500
      ).isValid == false
    )
    precondition(
      AlfaBluetoothLEConnectionParameters(
        minimumInterval: 6,
        maximumInterval: 12,
        latency: 499,
        supervisionTimeout: 10
      ).isValid == false
    )

    let configurationResponse =
      AlfaBluetoothL2CAPSignal.configurationResponse(
        identifier: 8,
        sourceChannelID: 0x0780
      )
    precondition(
      configurationResponse.encoded
        == Data([
          0x05, 0x08, 0x06, 0x00,
          0x80, 0x07, 0x00, 0x00, 0x00, 0x00,
        ])
    )

    let request = AlfaBluetoothSDP.serviceSearchAttributeRequest(
      transactionID: 0x1234,
      serviceUUID: 0x1124
    )
    precondition(
      request
        == Data([
          0x06, 0x12, 0x34, 0x00, 0x0f,
          0x35, 0x03, 0x19, 0x11, 0x24,
          0xff, 0xff,
          0x35, 0x05, 0x0a, 0x00, 0x00, 0xff, 0xff,
          0x00,
        ])
    )

    let descriptor = Data([0x05, 0x01, 0x09, 0x06])
    let attributeList =
      Data([
        0x35, 0x11,
        0x35, 0x0f,
        0x09, 0x02, 0x06,
        0x35, 0x0a,
        0x35, 0x08,
        0x08, 0x22,
        0x25, 0x04,
      ]) + descriptor
    let records = try AlfaBluetoothSDP.serviceRecords(from: attributeList)
    precondition(records.count == 1)
    precondition(
      AlfaBluetoothSDP.hidReportDescriptor(in: records[0]) == descriptor
    )

    var response = Data([0x07, 0x12, 0x34])
    let parametersLength = 2 + attributeList.count + 1
    response.append(UInt8(parametersLength >> 8))
    response.append(UInt8(parametersLength & 0xff))
    response.append(UInt8(attributeList.count >> 8))
    response.append(UInt8(attributeList.count & 0xff))
    response.append(attributeList)
    response.append(0)
    let parsed = try AlfaBluetoothSDP.parseSearchAttributeResponse(
      response,
      transactionID: 0x1234
    )
    precondition(parsed.attributes == attributeList)
    precondition(parsed.continuationState.isEmpty)

    try testAudioSourceSDPResponse()

    try testConfigurationResponseUsesPeerChannelID()

    try testSeparateReaderTransport()
  }

  private static func testAudioSourceSDPResponse() throws {
    let request = AlfaBluetoothSDP.serviceSearchAttributeRequest(
      transactionID: 0x4567,
      serviceUUID: 0x110a
    )
    let response = AlfaBluetoothSDP.audioSourceResponse(to: request)
    let parsed = try AlfaBluetoothSDP.parseSearchAttributeResponse(
      response,
      transactionID: 0x4567
    )
    let records = try AlfaBluetoothSDP.serviceRecords(
      from: parsed.attributes
    )
    precondition(records.count == 1)
    precondition(
      records[0][0x0001]
        == .sequence([.uuid(Data([0x11, 0x0a]))])
    )
    precondition(
      records[0][0x0009]
        == .sequence([
          .sequence([
            .uuid(Data([0x11, 0x0d])),
            .unsigned(0x0103),
          ])
        ])
    )

    let unrelatedRequest = AlfaBluetoothSDP.serviceSearchAttributeRequest(
      transactionID: 0x4568,
      serviceUUID: 0x110e
    )
    let unrelatedResponse = AlfaBluetoothSDP.audioSourceResponse(
      to: unrelatedRequest
    )
    let unrelated = try AlfaBluetoothSDP.parseSearchAttributeResponse(
      unrelatedResponse,
      transactionID: 0x4568
    )
    let unrelatedRecords = try AlfaBluetoothSDP.serviceRecords(
      from: unrelated.attributes
    )
    precondition(unrelatedRecords.isEmpty)
  }

  private static func testConfigurationResponseUsesPeerChannelID() throws {
    let handle: UInt16 = 0x0123
    let localChannelID: UInt16 = 0x0040
    let remoteChannelID: UInt16 = 0x0080

    var connectionData = Data()
    connectionData.appendTestUInt16(remoteChannelID)
    connectionData.appendTestUInt16(localChannelID)
    connectionData.appendTestUInt16(0)
    connectionData.appendTestUInt16(0)
    let connectionResponse = AlfaBluetoothL2CAPSignal(
      code: 0x03,
      identifier: 1,
      data: connectionData
    )

    var configurationResponseData = Data()
    configurationResponseData.appendTestUInt16(remoteChannelID)
    configurationResponseData.appendTestUInt16(0)
    configurationResponseData.appendTestUInt16(0)
    let configurationResponse = AlfaBluetoothL2CAPSignal(
      code: 0x05,
      identifier: 3,
      data: configurationResponseData
    )

    var peerConfigurationData = Data()
    peerConfigurationData.appendTestUInt16(localChannelID)
    peerConfigurationData.appendTestUInt16(0)
    peerConfigurationData.append(contentsOf: [0x01, 0x02])
    peerConfigurationData.appendTestUInt16(1_008)
    let peerConfigurationRequest = AlfaBluetoothL2CAPSignal(
      code: 0x04,
      identifier: 9,
      data: peerConfigurationData
    )
    let repeatedPeerConfigurationRequest = AlfaBluetoothL2CAPSignal(
      code: 0x04,
      identifier: 10,
      data: peerConfigurationData
    )
    let unsupportedPeerConnection = AlfaBluetoothL2CAPSignal.connectionRequest(
      identifier: 11,
      psm: 0x0017,
      sourceChannelID: 0x04c3
    )
    let sdpPeerConnection = AlfaBluetoothL2CAPSignal.connectionRequest(
      identifier: 12,
      psm: 0x0001,
      sourceChannelID: 0x0480
    )
    var sdpConfigurationData = Data()
    sdpConfigurationData.appendTestUInt16(0x0041)
    sdpConfigurationData.appendTestUInt16(0)
    sdpConfigurationData.append(contentsOf: [0x01, 0x02])
    sdpConfigurationData.appendTestUInt16(672)
    let sdpConfigurationRequest = AlfaBluetoothL2CAPSignal(
      code: 0x04,
      identifier: 13,
      data: sdpConfigurationData
    )
    let channelPayload = Data([0xaa, 0xbb])

    let negotiationSignals = [
      sdpPeerConnection,
      unsupportedPeerConnection,
      connectionResponse,
      configurationResponse,
      peerConfigurationRequest,
    ]
    var incomingACL = try negotiationSignals.map { signal in
      try AlfaBluetoothACLReassembler.makeACLPacket(
        handle: handle,
        channelID: 0x0001,
        payload: signal.encoded
      )[0]
    }
    incomingACL.append(
      try AlfaBluetoothACLReassembler.makeACLPacket(
        handle: handle,
        channelID: 0x0001,
        payload: repeatedPeerConfigurationRequest.encoded
      )[0]
    )
    incomingACL.append(
      try AlfaBluetoothACLReassembler.makeACLPacket(
        handle: handle,
        channelID: 0x0001,
        payload: sdpConfigurationRequest.encoded
      )[0]
    )
    incomingACL.append(
      try AlfaBluetoothACLReassembler.makeACLPacket(
        handle: handle,
        channelID: 0x0041,
        payload: AlfaBluetoothSDP.serviceSearchAttributeRequest(
          transactionID: 0x789a,
          serviceUUID: 0x110a
        )
      )[0]
    )
    incomingACL.append(
      try AlfaBluetoothACLReassembler.makeACLPacket(
        handle: handle,
        channelID: localChannelID,
        payload: channelPayload
      )[0]
    )
    let transport = ScriptedL2CAPTransport(aclReads: incomingACL)
    let session = AlfaBluetoothClassicL2CAPSession(
      client: AlfaBluetoothClient(transport: transport),
      handle: handle
    )

    let channel = try session.openChannel(psm: 0x0019, mtu: 1_008)
    precondition(channel.localChannelID == localChannelID)
    precondition(channel.remoteChannelID == remoteChannelID)
    precondition(channel.mtu == 1_008)
    let receivedPayload = try session.receive(on: channel)
    precondition(receivedPayload == channelPayload)

    var reassembler = AlfaBluetoothACLReassembler()
    let outgoingPackets = try transport.aclWrites.flatMap { packet in
      try reassembler.consume(packet)
    }
    let outgoingSignals = try outgoingPackets.filter {
      $0.channelID == 0x0001
    }.flatMap { packet in
      try AlfaBluetoothL2CAPSignal.decode(packet.payload)
    }
    guard
      let response = outgoingSignals.first(where: {
        $0.code == 0x05 && $0.identifier == 9
      })
    else {
      preconditionFailure("Missing L2CAP configuration response")
    }
    precondition(response.data.prefix(2) == Data([0x80, 0x00]))
    guard
      let repeatedResponse = outgoingSignals.first(where: {
        $0.code == 0x05 && $0.identifier == 10
      })
    else {
      preconditionFailure("Missing repeated L2CAP configuration response")
    }
    precondition(repeatedResponse.data.prefix(2) == Data([0x80, 0x00]))
    guard
      let refusedPeerConnection = outgoingSignals.first(where: {
        $0.code == 0x03 && $0.identifier == 11
      })
    else {
      preconditionFailure("Missing unsupported peer connection response")
    }
    precondition(
      refusedPeerConnection.data
        == Data([
          0x00, 0x00, 0xc3, 0x04,
          0x02, 0x00, 0x00, 0x00,
        ])
    )
    guard
      let acceptedSDPConnection = outgoingSignals.first(where: {
        $0.code == 0x03 && $0.identifier == 12
      })
    else {
      preconditionFailure("Missing SDP peer connection response")
    }
    precondition(
      acceptedSDPConnection.data
        == Data([
          0x41, 0x00, 0x80, 0x04,
          0x00, 0x00, 0x00, 0x00,
        ])
    )
    guard
      let sdpResponse = outgoingPackets.first(where: {
        $0.channelID == 0x0480
      })
    else {
      preconditionFailure("Missing SDP Audio Source response")
    }
    let parsedSDPResponse = try AlfaBluetoothSDP.parseSearchAttributeResponse(
      sdpResponse.payload,
      transactionID: 0x789a
    )
    let parsedSDPRecords = try AlfaBluetoothSDP.serviceRecords(
      from: parsedSDPResponse.attributes
    )
    precondition(parsedSDPRecords.count == 1)
  }

  private static func testSeparateReaderTransport() throws {
    let handle: UInt16 = 0x0123
    let channel = AlfaBluetoothL2CAPChannel(
      psm: 0x0019,
      localChannelID: 0x0040,
      remoteChannelID: 0x0080,
      mtu: 672
    )
    let incomingPayload = Data([0xaa, 0xbb])
    let incomingACL = try AlfaBluetoothACLReassembler.makeACLPacket(
      handle: handle,
      channelID: channel.localChannelID,
      payload: incomingPayload
    )
    let writerTransport = ScriptedL2CAPTransport(aclReads: [])
    let readerTransport = ScriptedL2CAPTransport(aclReads: incomingACL)
    let session = AlfaBluetoothClassicL2CAPSession(
      client: AlfaBluetoothClient(transport: writerTransport),
      readerClient: AlfaBluetoothClient(transport: readerTransport),
      handle: handle
    )

    let receivedPayload = try session.receive(on: channel)
    precondition(receivedPayload == incomingPayload)
    try session.send(Data([0xcc]), on: channel)
    precondition(writerTransport.aclWrites.count == 1)
    precondition(readerTransport.aclWrites.isEmpty)
  }
}
