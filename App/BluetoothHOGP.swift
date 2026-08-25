import Foundation
import IOKit
import OSLog

private let alfaBluetoothHOGPLogger = Logger(
  subsystem: "com.MohallabKanan.AlfaMacDriver",
  category: "BluetoothHOGP"
)

enum AlfaBluetoothGATTError: LocalizedError, Equatable {
  case malformedResponse
  case unexpectedResponse(UInt8)
  case attributeError(request: UInt8, handle: UInt16, error: UInt8)
  case serviceNotFound(UInt16)
  case characteristicNotFound(UInt16)
  case notificationDescriptorMissing(UInt16)
  case characteristicNotWritable(UInt16)
  case writeValueTooLong(Int)

  var errorDescription: String? {
    switch self {
    case .malformedResponse:
      "The Bluetooth LE device returned a malformed ATT response."
    case .unexpectedResponse(let opcode):
      "The Bluetooth LE device returned unexpected ATT opcode 0x\(String(opcode, radix: 16))."
    case .attributeError(let request, let handle, let error):
      "The Bluetooth LE device rejected ATT request 0x\(String(request, radix: 16)) at handle 0x\(String(handle, radix: 16)) with error 0x\(String(error, radix: 16))."
    case .serviceNotFound(let uuid):
      "The Bluetooth LE device does not expose service 0x\(String(uuid, radix: 16))."
    case .characteristicNotFound(let uuid):
      "The Bluetooth LE device does not expose characteristic 0x\(String(uuid, radix: 16))."
    case .notificationDescriptorMissing(let handle):
      "The Bluetooth LE input characteristic at handle 0x\(String(handle, radix: 16)) has no CCCD."
    case .characteristicNotWritable(let handle):
      "The Bluetooth LE characteristic at handle 0x\(String(handle, radix: 16)) is not writable."
    case .writeValueTooLong(let length):
      "The Bluetooth LE write value is too long for the negotiated ATT MTU: \(length) bytes."
    }
  }
}

struct AlfaBluetoothGATTService: Equatable, Sendable {
  let startHandle: UInt16
  let endHandle: UInt16
  let uuid: UInt16?
  let uuid128: Data?

  init(startHandle: UInt16, endHandle: UInt16, uuid: UInt16) {
    self.startHandle = startHandle
    self.endHandle = endHandle
    self.uuid = uuid
    uuid128 = nil
  }

  init(startHandle: UInt16, endHandle: UInt16, uuid128: Data) {
    self.startHandle = startHandle
    self.endHandle = endHandle
    uuid = nil
    self.uuid128 = uuid128
  }
}

struct AlfaBluetoothGATTCharacteristic: Equatable, Sendable {
  let declarationHandle: UInt16
  let valueHandle: UInt16
  let properties: UInt8
  let uuid: UInt16?
  let uuid128: Data?

  init(
    declarationHandle: UInt16,
    valueHandle: UInt16,
    properties: UInt8,
    uuid: UInt16
  ) {
    self.declarationHandle = declarationHandle
    self.valueHandle = valueHandle
    self.properties = properties
    self.uuid = uuid
    uuid128 = nil
  }

  init(
    declarationHandle: UInt16,
    valueHandle: UInt16,
    properties: UInt8,
    uuid128: Data
  ) {
    self.declarationHandle = declarationHandle
    self.valueHandle = valueHandle
    self.properties = properties
    uuid = nil
    self.uuid128 = uuid128
  }
}

struct AlfaBluetoothGATTDescriptor: Equatable, Sendable {
  let handle: UInt16
  let uuid: UInt16?
  let uuid128: Data?

  init(handle: UInt16, uuid: UInt16) {
    self.handle = handle
    self.uuid = uuid
    uuid128 = nil
  }

  init(handle: UInt16, uuid128: Data) {
    self.handle = handle
    uuid = nil
    self.uuid128 = uuid128
  }
}

struct AlfaBluetoothGATTNotification: Equatable, Sendable {
  let handle: UInt16
  let value: Data
}

final class AlfaBluetoothGATTClient {
  private static let attributeChannel: UInt16 = 0x0004

  private let session: AlfaBluetoothLEFixedChannelSession
  private(set) var mtu: UInt16 = 23
  private var queuedNotifications: [AlfaBluetoothGATTNotification] = []

  init(session: AlfaBluetoothLEFixedChannelSession) {
    self.session = session
  }

  func exchangeMTU(_ requestedMTU: UInt16 = 247) throws {
    var request = Data([0x02])
    request.appendATTUInt16(requestedMTU)
    let response = try transact(request, expected: 0x03)
    guard response.count == 3 else {
      throw AlfaBluetoothGATTError.malformedResponse
    }
    mtu = max(23, min(requestedMTU, Self.uint16(response, at: 1)))
  }

  func primaryServices(uuid: UInt16) throws -> [AlfaBluetoothGATTService] {
    var startHandle: UInt16 = 0x0001
    var services: [AlfaBluetoothGATTService] = []
    while startHandle != 0 {
      var request = Data([0x10])
      request.appendATTUInt16(startHandle)
      request.appendATTUInt16(0xffff)
      request.appendATTUInt16(0x2800)
      let response: Data
      do {
        response = try transact(request, expected: 0x11)
      } catch AlfaBluetoothGATTError.attributeError(
        request: 0x10,
        handle: _,
        error: 0x0a
      ) {
        break
      }
      let parsed = try Self.parseServiceResponse(response)
      guard let last = parsed.last else {
        throw AlfaBluetoothGATTError.malformedResponse
      }
      services.append(contentsOf: parsed.filter { $0.uuid == uuid })
      startHandle =
        last.endHandle == UInt16.max
        ? 0
        : last.endHandle + 1
    }
    return services
  }

  func characteristics(
    in service: AlfaBluetoothGATTService
  ) throws -> [AlfaBluetoothGATTCharacteristic] {
    var startHandle = service.startHandle
    var characteristics: [AlfaBluetoothGATTCharacteristic] = []
    while startHandle <= service.endHandle {
      var request = Data([0x08])
      request.appendATTUInt16(startHandle)
      request.appendATTUInt16(service.endHandle)
      request.appendATTUInt16(0x2803)
      let response: Data
      do {
        response = try transact(request, expected: 0x09)
      } catch AlfaBluetoothGATTError.attributeError(
        request: 0x08,
        handle: _,
        error: 0x0a
      ) {
        break
      }
      let parsed = try Self.parseCharacteristicResponse(response)
      guard let last = parsed.last else {
        throw AlfaBluetoothGATTError.malformedResponse
      }
      characteristics.append(contentsOf: parsed)
      startHandle =
        last.declarationHandle == UInt16.max
        ? 0
        : last.declarationHandle + 1
      if startHandle == 0 {
        break
      }
    }
    return characteristics
  }

  func descriptors(
    after characteristic: AlfaBluetoothGATTCharacteristic,
    before nextDeclarationHandle: UInt16?,
    serviceEndHandle: UInt16
  ) throws -> [AlfaBluetoothGATTDescriptor] {
    guard characteristic.valueHandle < UInt16.max else {
      return []
    }
    var startHandle = characteristic.valueHandle + 1
    let endHandle =
      nextDeclarationHandle.map { $0 - 1 }
      ?? serviceEndHandle
    guard startHandle <= endHandle else {
      return []
    }
    var descriptors: [AlfaBluetoothGATTDescriptor] = []
    while startHandle <= endHandle {
      var request = Data([0x04])
      request.appendATTUInt16(startHandle)
      request.appendATTUInt16(endHandle)
      do {
        let parsed = try Self.parseDescriptorResponse(
          transact(request, expected: 0x05)
        )
        guard let last = parsed.last else {
          throw AlfaBluetoothGATTError.malformedResponse
        }
        descriptors.append(contentsOf: parsed)
        guard last.handle < endHandle, last.handle < UInt16.max else {
          break
        }
        startHandle = last.handle + 1
      } catch AlfaBluetoothGATTError.attributeError(
        request: 0x04,
        handle: _,
        error: 0x0a
      ) {
        break
      }
    }
    return descriptors
  }

  func read(handle: UInt16) throws -> Data {
    var request = Data([0x0a])
    request.appendATTUInt16(handle)
    var value = Data(try transact(request, expected: 0x0b).dropFirst())
    while value.count >= Int(mtu) - 1 {
      guard value.count <= Int(UInt16.max) else {
        throw AlfaBluetoothGATTError.malformedResponse
      }
      var blobRequest = Data([0x0c])
      blobRequest.appendATTUInt16(handle)
      blobRequest.appendATTUInt16(UInt16(value.count))
      let response: Data
      do {
        response = try transact(blobRequest, expected: 0x0d)
      } catch AlfaBluetoothGATTError.attributeError(
        request: 0x0c,
        handle: _,
        error: 0x07
      ) {
        break
      }
      let fragment = Data(response.dropFirst())
      value.append(fragment)
      if fragment.count < Int(mtu) - 1 {
        break
      }
    }
    return value
  }

  func write(handle: UInt16, value: Data) throws {
    var request = Data([0x12])
    request.appendATTUInt16(handle)
    request.append(value)
    let response = try transact(request, expected: 0x13)
    guard response.count == 1 else {
      throw AlfaBluetoothGATTError.malformedResponse
    }
  }

  func writeWithoutResponse(handle: UInt16, value: Data) throws {
    try session.send(
      Self.writeWithoutResponsePacket(handle: handle, value: value, mtu: mtu),
      channelID: Self.attributeChannel
    )
  }

  func write(
    characteristic: AlfaBluetoothGATTCharacteristic,
    value: Data
  ) throws {
    if characteristic.properties & 0x04 != 0 {
      try writeWithoutResponse(
        handle: characteristic.valueHandle,
        value: value
      )
    } else if characteristic.properties & 0x08 != 0 {
      try write(handle: characteristic.valueHandle, value: value)
    } else {
      throw AlfaBluetoothGATTError.characteristicNotWritable(
        characteristic.valueHandle
      )
    }
  }

  func waitForNotification(
    timeout: Duration = .seconds(1)
  ) throws -> AlfaBluetoothGATTNotification? {
    if !queuedNotifications.isEmpty {
      return queuedNotifications.removeFirst()
    }
    let deadline = ContinuousClock.now + timeout
    while ContinuousClock.now < deadline {
      let packet = try session.receive(
        channelID: Self.attributeChannel,
        timeout: deadline - ContinuousClock.now
      )
      if try respondToPeerRequest(packet) {
        continue
      }
      if let notification = try consumeNotification(packet) {
        return notification
      }
    }
    return nil
  }

  static func writeWithoutResponsePacket(
    handle: UInt16,
    value: Data,
    mtu: UInt16
  ) throws -> Data {
    guard value.count <= Int(mtu) - 3 else {
      throw AlfaBluetoothGATTError.writeValueTooLong(value.count)
    }
    var packet = Data([0x52])
    packet.appendATTUInt16(handle)
    packet.append(value)
    return packet
  }

  static func peerRequestErrorResponse(_ request: Data) -> Data? {
    guard let opcode = request.first else {
      return nil
    }
    let hasValidLength: Bool
    switch opcode {
    case 0x04:
      hasValidLength = request.count == 5
    case 0x06:
      hasValidLength = request.count >= 7
    case 0x08, 0x10:
      hasValidLength = request.count == 7 || request.count == 21
    default:
      return nil
    }
    guard hasValidLength else {
      return Data([0x01, opcode, 0x00, 0x00, 0x04])
    }
    let startHandle = uint16(request, at: 1)
    let endHandle = uint16(request, at: 3)
    let errorCode: UInt8 =
      startHandle == 0 || startHandle > endHandle ? 0x01 : 0x0a
    return Data([
      0x01,
      opcode,
      UInt8(truncatingIfNeeded: startHandle),
      UInt8(startHandle >> 8),
      errorCode,
    ])
  }

  static func parseServiceResponse(
    _ response: Data
  ) throws -> [AlfaBluetoothGATTService] {
    guard response.count >= 2, response[0] == 0x11 else {
      throw AlfaBluetoothGATTError.malformedResponse
    }
    let length = Int(response[1])
    guard length == 6 || length == 20,
      (response.count - 2).isMultiple(of: length)
    else {
      throw AlfaBluetoothGATTError.malformedResponse
    }
    var services: [AlfaBluetoothGATTService] = []
    var offset = 2
    while offset < response.count {
      let startHandle = uint16(response, at: offset)
      let endHandle = uint16(response, at: offset + 2)
      if length == 6 {
        services.append(
          AlfaBluetoothGATTService(
            startHandle: startHandle,
            endHandle: endHandle,
            uuid: uint16(response, at: offset + 4)
          )
        )
      } else {
        services.append(
          AlfaBluetoothGATTService(
            startHandle: startHandle,
            endHandle: endHandle,
            uuid128: Data(response[(offset + 4)..<(offset + length)])
          )
        )
      }
      offset += length
    }
    return services
  }

  static func parseCharacteristicResponse(
    _ response: Data
  ) throws -> [AlfaBluetoothGATTCharacteristic] {
    guard response.count >= 2, response[0] == 0x09 else {
      throw AlfaBluetoothGATTError.malformedResponse
    }
    let length = Int(response[1])
    guard length == 7 || length == 21,
      (response.count - 2).isMultiple(of: length)
    else {
      throw AlfaBluetoothGATTError.malformedResponse
    }
    var characteristics: [AlfaBluetoothGATTCharacteristic] = []
    var offset = 2
    while offset < response.count {
      let declarationHandle = uint16(response, at: offset)
      let properties = response[offset + 2]
      let valueHandle = uint16(response, at: offset + 3)
      if length == 7 {
        characteristics.append(
          AlfaBluetoothGATTCharacteristic(
            declarationHandle: declarationHandle,
            valueHandle: valueHandle,
            properties: properties,
            uuid: uint16(response, at: offset + 5)
          )
        )
      } else {
        characteristics.append(
          AlfaBluetoothGATTCharacteristic(
            declarationHandle: declarationHandle,
            valueHandle: valueHandle,
            properties: properties,
            uuid128: Data(response[(offset + 5)..<(offset + length)])
          )
        )
      }
      offset += length
    }
    return characteristics
  }

  static func parseDescriptorResponse(
    _ response: Data
  ) throws -> [AlfaBluetoothGATTDescriptor] {
    guard response.count >= 2, response[0] == 0x05 else {
      throw AlfaBluetoothGATTError.malformedResponse
    }
    let format = response[1]
    let length = format == 0x01 ? 4 : format == 0x02 ? 18 : 0
    guard length != 0,
      (response.count - 2).isMultiple(of: length)
    else {
      throw AlfaBluetoothGATTError.malformedResponse
    }
    var descriptors: [AlfaBluetoothGATTDescriptor] = []
    var offset = 2
    while offset < response.count {
      let handle = uint16(response, at: offset)
      if format == 0x01 {
        descriptors.append(
          AlfaBluetoothGATTDescriptor(
            handle: handle,
            uuid: uint16(response, at: offset + 2)
          )
        )
      } else {
        descriptors.append(
          AlfaBluetoothGATTDescriptor(
            handle: handle,
            uuid128: Data(response[(offset + 2)..<(offset + length)])
          )
        )
      }
      offset += length
    }
    return descriptors
  }

  private func transact(_ request: Data, expected: UInt8) throws -> Data {
    let requestBytes = Self.hex(request)
    alfaBluetoothHOGPLogger.debug(
      "ATT TX expected=0x\(String(expected, radix: 16), privacy: .public) bytes=\(requestBytes, privacy: .private(mask: .hash))"
    )
    try session.send(request, channelID: Self.attributeChannel)
    while true {
      let response: Data
      do {
        response = try session.receive(channelID: Self.attributeChannel)
      } catch {
        alfaBluetoothHOGPLogger.error(
          "ATT RX failed request=\(requestBytes, privacy: .private(mask: .hash)) error=\(String(reflecting: error), privacy: .private(mask: .hash))"
        )
        throw error
      }
      alfaBluetoothHOGPLogger.debug(
        "ATT RX request=\(requestBytes, privacy: .private(mask: .hash)) bytes=\(Self.hex(response), privacy: .private(mask: .hash))"
      )
      guard let opcode = response.first else {
        throw AlfaBluetoothGATTError.malformedResponse
      }
      if try respondToPeerRequest(response) {
        continue
      }
      if opcode == 0x1b || opcode == 0x1d {
        if let notification = try consumeNotification(response) {
          queuedNotifications.append(notification)
        }
        continue
      }
      if opcode == 0x01 {
        guard response.count == 5 else {
          throw AlfaBluetoothGATTError.malformedResponse
        }
        throw AlfaBluetoothGATTError.attributeError(
          request: response[1],
          handle: Self.uint16(response, at: 2),
          error: response[4]
        )
      }
      guard opcode == expected else {
        throw AlfaBluetoothGATTError.unexpectedResponse(opcode)
      }
      return response
    }
  }

  private func respondToPeerRequest(_ request: Data) throws -> Bool {
    guard let response = Self.peerRequestErrorResponse(request) else {
      return false
    }
    alfaBluetoothHOGPLogger.notice(
      "ATT peer request bytes=\(Self.hex(request), privacy: .private(mask: .hash)) response=\(Self.hex(response), privacy: .private(mask: .hash))"
    )
    try session.send(response, channelID: Self.attributeChannel)
    return true
  }

  private func consumeNotification(
    _ packet: Data
  ) throws -> AlfaBluetoothGATTNotification? {
    guard let opcode = packet.first, opcode == 0x1b || opcode == 0x1d else {
      return nil
    }
    guard packet.count >= 3 else {
      throw AlfaBluetoothGATTError.malformedResponse
    }
    if opcode == 0x1d {
      try session.send(Data([0x1e]), channelID: Self.attributeChannel)
    }
    return AlfaBluetoothGATTNotification(
      handle: Self.uint16(packet, at: 1),
      value: Data(packet.dropFirst(3))
    )
  }

  private static func uint16(_ data: Data, at offset: Int) -> UInt16 {
    UInt16(data[offset]) | (UInt16(data[offset + 1]) << 8)
  }

  private static func hex(_ data: Data) -> String {
    data.map { String(format: "%02x", $0) }.joined(separator: " ")
  }
}

final class AlfaBluetoothHOGPProfile {
  private static let hidControlPointUUID: UInt16 = 0x2a4c
  private static let exitSuspendCommand = Data([0x01])

  private enum InputKind {
    case report(UInt8)
    case bootKeyboard
    case bootMouse
  }

  private struct InputEndpoint {
    let handle: UInt16
    let kind: InputKind
  }

  private let gatt: AlfaBluetoothGATTClient
  private let bridge: AlfaBluetoothHIDBridge

  init(
    session: AlfaBluetoothLEFixedChannelSession,
    bridge: AlfaBluetoothHIDBridge = AlfaBluetoothHIDBridge()
  ) {
    gatt = AlfaBluetoothGATTClient(session: session)
    self.bridge = bridge
  }

  func run(
    progress: (String) -> Void = { _ in },
    ready: (String) -> Void
  ) throws {
    progress("Negotiating the ATT MTU.")
    try gatt.exchangeMTU()
    progress("Discovering the HID service and its characteristics.")
    guard let service = try gatt.primaryServices(uuid: 0x1812).first else {
      throw AlfaBluetoothGATTError.serviceNotFound(0x1812)
    }
    let characteristics = try gatt.characteristics(in: service)
    guard
      let reportMap = characteristics.first(where: { $0.uuid == 0x2a4b })
    else {
      throw AlfaBluetoothGATTError.characteristicNotFound(0x2a4b)
    }
    progress("Reading the HID report map.")
    let decoder = try AlfaBluetoothHIDReportDecoder(
      descriptor: gatt.read(handle: reportMap.valueHandle)
    )

    progress("Enabling HID input notifications.")
    var endpoints: [InputEndpoint] = []
    let reportCharacteristics = characteristics.enumerated().filter {
      $0.element.uuid == 0x2a4d && $0.element.properties & 0x10 != 0
    }
    for (index, characteristic) in reportCharacteristics {
      let descriptors = try gatt.descriptors(
        after: characteristic,
        before: characteristics.dropFirst(index + 1).first?.declarationHandle,
        serviceEndHandle: service.endHandle
      )
      guard let cccd = descriptors.first(where: { $0.uuid == 0x2902 }) else {
        throw AlfaBluetoothGATTError.notificationDescriptorMissing(
          characteristic.valueHandle
        )
      }
      let reportReference = try descriptors.first(where: {
        $0.uuid == 0x2908
      }).map { try gatt.read(handle: $0.handle) }
      guard let reportReference, reportReference.count == 2,
        reportReference[1] == 0x01
      else {
        continue
      }
      try gatt.write(handle: cccd.handle, value: Data([0x01, 0x00]))
      endpoints.append(
        InputEndpoint(
          handle: characteristic.valueHandle,
          kind: .report(reportReference[0])
        )
      )
    }

    if endpoints.isEmpty {
      if let protocolMode = characteristics.first(where: {
        $0.uuid == 0x2a4e
      }) {
        try gatt.write(characteristic: protocolMode, value: Data([0x00]))
      }
      for (index, characteristic) in characteristics.enumerated()
      where characteristic.uuid == 0x2a22
        || characteristic.uuid == 0x2a33
      {
        let descriptors = try gatt.descriptors(
          after: characteristic,
          before: characteristics.dropFirst(index + 1).first?.declarationHandle,
          serviceEndHandle: service.endHandle
        )
        guard let cccd = descriptors.first(where: { $0.uuid == 0x2902 })
        else {
          throw AlfaBluetoothGATTError.notificationDescriptorMissing(
            characteristic.valueHandle
          )
        }
        try gatt.write(handle: cccd.handle, value: Data([0x01, 0x00]))
        endpoints.append(
          InputEndpoint(
            handle: characteristic.valueHandle,
            kind: characteristic.uuid == 0x2a22
              ? .bootKeyboard
              : .bootMouse
          )
        )
      }
    } else if let protocolMode = characteristics.first(where: {
      $0.uuid == 0x2a4e
    }) {
      try gatt.write(characteristic: protocolMode, value: Data([0x01]))
    }
    guard !endpoints.isEmpty else {
      throw AlfaBluetoothGATTError.characteristicNotFound(0x2a4d)
    }

    if let controlPoint = Self.hidControlPoint(in: characteristics) {
      progress("Taking the HID device out of suspend mode.")
      try gatt.write(
        characteristic: controlPoint,
        value: Self.exitSuspendCommand
      )
    }

    ready("HID over GATT Profile")
    while !Task.isCancelled {
      do {
        guard let notification = try gatt.waitForNotification(),
          let endpoint = endpoints.first(where: {
            $0.handle == notification.handle
          })
        else {
          continue
        }
        let decoded: AlfaBluetoothHIDDecodedReport
        switch endpoint.kind {
        case .report(let reportID):
          var report = notification.value
          if reportID != 0 {
            report.insert(reportID, at: report.startIndex)
          }
          decoded = try decoder.decode(report)
        case .bootKeyboard:
          decoded = try AlfaBluetoothHIDReportDecoder.decodeBootReport(
            notification.value,
            kind: .keyboard
          )
        case .bootMouse:
          decoded = try AlfaBluetoothHIDReportDecoder.decodeBootReport(
            notification.value,
            kind: .mouse
          )
        }
        if let keyboard = decoded.keyboard {
          try bridge.submit(keyboard: keyboard)
        }
        if let mouse = decoded.mouse {
          try bridge.submit(mouse: mouse)
        }
      } catch AlfaBluetoothSMPError.timedOut {
        continue
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      }
    }
  }

  static func hidControlPoint(
    in characteristics: [AlfaBluetoothGATTCharacteristic]
  ) -> AlfaBluetoothGATTCharacteristic? {
    characteristics.first(where: { characteristic in
      characteristic.uuid == hidControlPointUUID
        && characteristic.properties & 0x0c != 0
    })
  }
}

extension Data {
  fileprivate mutating func appendATTUInt16(_ value: UInt16) {
    append(UInt8(truncatingIfNeeded: value))
    append(UInt8(value >> 8))
  }
}
