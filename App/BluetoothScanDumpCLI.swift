import Foundation
import IOKit

enum AlfaBluetoothScanDumpCLI {
  private enum ProfileDumpError: Error {
    case invalidAddress
    case deviceNotFound
    case connectionFailed(UInt8)
    case connectionTimedOut
    case firmwareMissing
  }

  static func probeVirtualHID() throws {
    let trusted = AlfaBluetoothHIDBridge.hasAccessibilityPermission(
      prompt: true
    )
    print(trusted ? "bluetooth-hid-bridge-ready" : "accessibility-required")
  }

  static func printStatus() throws {
    let status = try AlfaBluetoothClient(
      transport: IOKitBluetoothControlTransport()
    ).status()
    print(
      "bluetooth-status state=\(status.state.rawValue) received=\(status.receivedBytes) device=0x\(String(status.deviceIdentifier, radix: 16)) error=\(status.initializationError)"
    )
  }

  static func printBufferSize() throws {
    let information = try AlfaBluetoothClient(
      transport: IOKitBluetoothControlTransport()
    ).readBufferSize()
    print(
      "bluetooth-buffer-size acl-length=\(information.aclDataPacketLength) acl-packets=\(information.totalACLDataPackets)"
    )
  }

  static func initializeController() throws {
    let client = AlfaBluetoothClient(
      transport: IOKitBluetoothControlTransport()
    )
    var status = try client.status()
    if status.state != .initialized {
      guard
        let firmwareURL = Bundle.main.url(
          forResource: "BT_RAM_CODE_MT7961_1_2_hdr",
          withExtension: "bin"
        )
      else {
        throw ProfileDumpError.firmwareMissing
      }
      status = try client.load(
        firmware: Data(contentsOf: firmwareURL, options: .mappedIfSafe)
      )
    }
    let controller = try client.initializeHci()
    print(
      "bluetooth-initialized state=\(status.state.rawValue) address=\(controller.address) manufacturer=0x\(String(controller.manufacturer, radix: 16))"
    )
  }

  static func cancelPendingOperation() {
    let client = AlfaBluetoothClient(
      transport: IOKitBluetoothControlTransport()
    )
    try? client.cancelPendingEventRead()
    try? client.cancelPendingAclRead()
    Thread.sleep(forTimeInterval: 0.1)
    try? client.cancelLowEnergyConnectionAndWait()
  }

  static func run(durationSeconds: Int = 30) throws {
    let client = AlfaBluetoothClient(
      transport: IOKitBluetoothControlTransport()
    )
    let status = try client.status()
    guard status.state == .initialized else {
      print("controller-not-initialized state=\(status.state.rawValue)")
      return
    }

    try? client.cancelClassicInquiry()
    try? client.stopDiscovery(extendedScanningPhys: 0x05)
    try? client.stopDiscovery()
    try client.configureClassicDiscovery()
    let scanningPhys = try client.startPreferredDiscovery()
    try client.startClassicInquiry()
    defer {
      try? client.cancelClassicInquiry()
      try? client.stopDiscovery(extendedScanningPhys: scanningPhys)
    }

    var accumulator = AlfaBluetoothAdvertisementAccumulator()
    var emittedReports = Set<String>()
    var unnamedTargets: [String: AlfaBluetoothAdvertisement] = [:]
    let deadline = ContinuousClock.now + .seconds(durationSeconds)
    while ContinuousClock.now < deadline {
      do {
        let event = try client.nextEvent()
        let reports = accumulator.consume(
          AlfaBluetoothAdvertisementParser.parse(event: event)
        )
        for report in reports {
          var reportLine = reportDescription(report)
          if reportLine.contains("malformed") {
            reportLine += " rawEvent=\(event.bluetoothHexadecimal)"
          }
          if emittedReports.insert(reportLine).inserted {
            emit(reportLine)
          }
          if report.addressType
            != AlfaBluetoothAdvertisement.classicAddressType,
            report.name == nil,
            report.isConnectable
          {
            unnamedTargets[report.address] = report
          }
        }
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      }
    }

    try? client.cancelClassicInquiry()
    try? client.stopDiscovery(extendedScanningPhys: scanningPhys)
    let targets = unnamedTargets.values.sorted {
      ($0.rssi ?? Int.min) > ($1.rssi ?? Int.min)
    }.prefix(4)
    for target in targets {
      diagnoseName(
        target,
        client: client,
        initiatingPhys: scanningPhys
      )
    }
  }

  static func dumpClassicProfiles(address requestedAddress: String) throws {
    let address = requestedAddress.uppercased()
    guard address.split(separator: ":").count == 6 else {
      throw ProfileDumpError.invalidAddress
    }
    let client = AlfaBluetoothClient(
      transport: IOKitBluetoothControlTransport()
    )
    let status = try client.status()
    guard status.state == .initialized else {
      print("controller-not-initialized state=\(status.state.rawValue)")
      return
    }
    try? client.cancelClassicInquiry()
    try? client.stopDiscovery(extendedScanningPhys: 0x05)
    try? client.stopDiscovery()
    try client.configureClassicDiscovery()
    try client.startClassicInquiry()
    defer { try? client.cancelClassicInquiry() }

    var target: AlfaBluetoothAdvertisement?
    let scanDeadline = ContinuousClock.now + .seconds(15)
    while ContinuousClock.now < scanDeadline, target == nil {
      do {
        let event = try client.nextEvent()
        target = AlfaBluetoothAdvertisementParser.parse(event: event)
          .first {
            $0.address == address
              && $0.addressType
                == AlfaBluetoothAdvertisement.classicAddressType
          }
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      }
    }
    try? client.cancelClassicInquiry()
    guard
      let target,
      let pageScanRepetitionMode = target.pageScanRepetitionMode,
      let clockOffset = target.clockOffset
    else {
      throw ProfileDumpError.deviceNotFound
    }

    try client.prepareClassicPairing()
    try client.createClassicConnection(
      address: address,
      pageScanRepetitionMode: pageScanRepetitionMode,
      clockOffset: clockOffset
    )
    var connection: AlfaBluetoothConnectionComplete?
    let connectionDeadline = ContinuousClock.now + .seconds(20)
    while ContinuousClock.now < connectionDeadline, connection == nil {
      do {
        let event = try client.nextEvent()
        guard
          let completed = AlfaBluetoothClient.parseConnectionComplete(event),
          completed.address == address
        else {
          continue
        }
        guard completed.status == 0 else {
          throw ProfileDumpError.connectionFailed(completed.status)
        }
        connection = completed
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      }
    }
    guard let connection else {
      throw ProfileDumpError.connectionTimedOut
    }
    defer { try? client.disconnect(handle: connection.handle) }

    let pairing = try client.pairClassic(
      connection: connection,
      keyStore: AlfaBluetoothLinkKeyStore()
    )
    emit(
      "profile-link address=\(address) handle=\(connection.handle) encrypted=\(pairing.encrypted)"
    )
    let session = AlfaBluetoothClassicL2CAPSession(
      client: client,
      handle: connection.handle,
      trace: { emit("l2cap \($0)") }
    )
    var sdp = try AlfaBluetoothSDPClient(session: session)
    for (name, uuid): (String, UInt16) in [
      ("hid", 0x1124),
      ("audio-sink", 0x110b),
    ] {
      let records = try sdp.records(serviceUUID: uuid)
      emit(
        "profile-service name=\(name) uuid=0x\(String(uuid, radix: 16)) records=\(records.count)"
      )
      for (index, record) in records.enumerated() {
        let attributes = record.keys.sorted().map {
          String(format: "0x%04x", $0)
        }.joined(separator: ",")
        emit(
          "profile-record name=\(name) index=\(index) attributes=\(attributes)"
        )
        if let descriptor = AlfaBluetoothSDP.hidReportDescriptor(in: record) {
          emit(
            "profile-hid-descriptor bytes=\(descriptor.count) hex=\(descriptor.bluetoothHexadecimal)"
          )
        }
      }
    }
    let avdtp = try AlfaBluetoothA2DPSignalingSession(session: session)
    let sinks = try avdtp.discoverSinks()
    emit("profile-a2dp-sinks count=\(sinks.count)")
    for sink in sinks {
      emit(
        "profile-a2dp-sink seid=\(sink.endpoint.seid) delayReporting=\(sink.supportsDelayReporting)"
      )
      for codec in sink.codecs {
        emit(
          "profile-a2dp-codec type=0x\(String(codec.codecType, radix: 16)) information=\(codec.information.bluetoothHexadecimal)"
        )
      }
    }
  }

  private static func diagnoseName(
    _ target: AlfaBluetoothAdvertisement,
    client: AlfaBluetoothClient,
    initiatingPhys: UInt8?
  ) {
    emit("connect-start address=\(target.address)")
    do {
      try client.createLowEnergyConnection(
        address: target.address,
        addressType: target.addressType,
        initiatingPhys: initiatingPhys
      )
      let connectionDeadline = ContinuousClock.now + .seconds(8)
      var connection: AlfaBluetoothConnectionComplete?
      while ContinuousClock.now < connectionDeadline {
        do {
          let event = try client.nextEvent()
          guard
            let completed = AlfaBluetoothClient.parseConnectionComplete(event),
            completed.address == target.address
          else {
            continue
          }
          emit(
            "connect-complete address=\(target.address) status=\(completed.status) handle=\(completed.handle)"
          )
          if completed.status == 0 {
            connection = completed
          }
          break
        } catch IOKitBluetoothControlTransportError.requestFailed(
          _,
          let result
        ) where result == kIOReturnTimeout {
          continue
        }
      }
      guard let connection else {
        try? client.cancelLowEnergyConnection()
        emit("connect-no-link address=\(target.address)")
        return
      }

      let request = AlfaBluetoothClient.makeGapDeviceNameRequest(
        handle: connection.handle
      )
      emit(
        "att-name-request address=\(target.address) packet=\(request.bluetoothHexadecimal)"
      )
      try client.writeAclPacket(request)
      let responseDeadline = ContinuousClock.now + .seconds(5)
      var receivedPacket = false
      while ContinuousClock.now < responseDeadline {
        do {
          let packet = try client.readAclData()
          receivedPacket = true
          let name = AlfaBluetoothClient.parseGapDeviceName(
            packet,
            handle: connection.handle
          )
          emit(
            "acl-response address=\(target.address) packet=\(packet.bluetoothHexadecimal) name=\(name ?? "<none>")"
          )
          if name != nil {
            break
          }
        } catch IOKitBluetoothControlTransportError.requestFailed(
          _,
          let result
        ) where result == kIOReturnTimeout {
          continue
        }
      }
      if !receivedPacket {
        emit("acl-no-response address=\(target.address)")
      }
      try? client.disconnect(handle: connection.handle)
    } catch {
      try? client.cancelLowEnergyConnection()
      emit("connect-error address=\(target.address) error=\(error)")
    }
  }

  private static func reportDescription(
    _ report: AlfaBluetoothAdvertisement
  ) -> String {
    let transport =
      report.addressType == AlfaBluetoothAdvertisement.classicAddressType
      ? "classic" : "le"
    let name = report.name ?? "<none>"
    let rssi = report.rssi.map(String.init) ?? "<none>"
    let appearance =
      AlfaBluetoothAdvertisementParser.appearance(
        in: report.advertisementData
      ).map { String(format: "0x%04x", $0) } ?? "<none>"
    let hid = AlfaBluetoothAdvertisementParser.advertisesHumanInterfaceDevice(
      in: report.advertisementData
    )
    let classOfDevice =
      report.classOfDevice.map {
        String(format: "0x%06x", $0)
      } ?? "<none>"
    return [
      "transport=\(transport)",
      "address=\(report.address)",
      "addressType=\(report.addressType)",
      "name=\(name)",
      "rssi=\(rssi)",
      "connectable=\(report.isConnectable)",
      "dataStatus=\(report.dataStatus)",
      "sid=\(report.advertisingSid.map(String.init) ?? "<none>")",
      "scanResponse=\(report.isScanResponse)",
      "appearance=\(appearance)",
      "hid=\(hid)",
      "class=\(classOfDevice)",
      "ad=\(report.advertisementData.bluetoothHexadecimal)",
      "fields=\(advertisingFields(report.advertisementData))",
    ].joined(separator: " ")
  }

  private static func advertisingFields(_ data: Data) -> String {
    let bytes = [UInt8](data)
    var fields: [String] = []
    var offset = 0
    while offset < bytes.count {
      let length = Int(bytes[offset])
      if length == 0 {
        fields.append("end")
        break
      }
      guard length >= 1, offset + 1 + length <= bytes.count else {
        fields.append("malformed@\(offset)")
        break
      }
      let type = bytes[offset + 1]
      let value = Data(bytes[(offset + 2)..<(offset + 1 + length)])
      fields.append(
        String(format: "%02x:%@", type, value.bluetoothHexadecimal)
      )
      offset += length + 1
    }
    return fields.joined(separator: ",")
  }

  private static func emit(_ line: String) {
    FileHandle.standardOutput.write(Data("\(line)\n".utf8))
  }
}

extension Data {
  fileprivate var bluetoothHexadecimal: String {
    map { String(format: "%02x", $0) }.joined()
  }
}
