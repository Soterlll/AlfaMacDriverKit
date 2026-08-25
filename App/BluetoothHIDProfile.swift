import Foundation
import IOKit

enum AlfaBluetoothHIDProfileError: LocalizedError, Equatable {
  case serviceNotFound
  case reportDescriptorMissing
  case malformedReportDescriptor
  case protocolRejected(UInt8)
  case malformedInterruptReport

  var errorDescription: String? {
    switch self {
    case .serviceNotFound:
      "The connected device does not expose the Bluetooth HID service."
    case .reportDescriptorMissing:
      "The Bluetooth HID service did not provide a report descriptor."
    case .malformedReportDescriptor:
      "The Bluetooth device provided a malformed HID report descriptor."
    case .protocolRejected(let result):
      "The Bluetooth HID device rejected protocol setup with result 0x\(String(result, radix: 16))."
    case .malformedInterruptReport:
      "The Bluetooth HID interrupt channel returned a malformed input report."
    }
  }
}

enum AlfaBluetoothHIDDeviceKind: Equatable, Sendable {
  case keyboard
  case mouse
  case combo
  case unknown

  init(classOfDevice: UInt32?) {
    guard let classOfDevice,
      (classOfDevice >> 8) & 0x1f == 0x05
    else {
      self = .unknown
      return
    }
    switch (classOfDevice >> 6) & 0x03 {
    case 1:
      self = .keyboard
    case 2:
      self = .mouse
    case 3:
      self = .combo
    default:
      self = .unknown
    }
  }
}

struct AlfaBluetoothHIDDecodedReport: Equatable, Sendable {
  let keyboard: AlfaBluetoothKeyboardInput?
  let mouse: AlfaBluetoothMouseInput?
}

struct AlfaBluetoothHIDReportDecoder: Sendable {
  private struct GlobalState: Sendable {
    var usagePage: UInt32 = 0
    var logicalMinimum: Int64 = 0
    var reportSize: Int = 0
    var reportCount: Int = 0
    var reportID: UInt8 = 0
  }

  private struct LocalState: Sendable {
    var usages: [UInt32] = []
    var usageMinimum: UInt32?
    var usageMaximum: UInt32?

    mutating func clear() {
      usages.removeAll(keepingCapacity: true)
      usageMinimum = nil
      usageMaximum = nil
    }
  }

  fileprivate struct InputField: Sendable {
    let reportID: UInt8
    let bitOffset: Int
    let bitSize: Int
    let count: Int
    let usagePage: UInt32
    let usages: [UInt32]
    let usageMinimum: UInt32?
    let isConstant: Bool
    let isVariable: Bool
    let isRelative: Bool
    let isSigned: Bool
  }

  private let fields: [InputField]
  private let usesReportIDs: Bool

  init(descriptor: Data) throws {
    let bytes = [UInt8](descriptor)
    var offset = 0
    var global = GlobalState()
    var globalStack: [GlobalState] = []
    var local = LocalState()
    var reportOffsets: [UInt8: Int] = [:]
    var parsedFields: [InputField] = []

    while offset < bytes.count {
      let prefix = bytes[offset]
      offset += 1
      if prefix == 0xfe {
        guard offset + 2 <= bytes.count else {
          throw AlfaBluetoothHIDProfileError.malformedReportDescriptor
        }
        let length = Int(bytes[offset])
        offset += 2
        guard offset + length <= bytes.count else {
          throw AlfaBluetoothHIDProfileError.malformedReportDescriptor
        }
        offset += length
        continue
      }

      let encodedSize = Int(prefix & 0x03)
      let itemSize = encodedSize == 3 ? 4 : encodedSize
      guard offset + itemSize <= bytes.count else {
        throw AlfaBluetoothHIDProfileError.malformedReportDescriptor
      }
      let valueBytes = Array(bytes[offset..<(offset + itemSize)])
      offset += itemSize
      let unsignedValue = Self.unsignedValue(valueBytes)
      let signedValue = Self.signedValue(valueBytes)
      let itemType = (prefix >> 2) & 0x03
      let itemTag = prefix >> 4

      switch (itemType, itemTag) {
      case (1, 0):
        global.usagePage = unsignedValue
      case (1, 1):
        global.logicalMinimum = signedValue
      case (1, 7):
        guard unsignedValue <= 32 else {
          throw AlfaBluetoothHIDProfileError.malformedReportDescriptor
        }
        global.reportSize = Int(unsignedValue)
      case (1, 8):
        guard unsignedValue > 0, unsignedValue <= UInt32(UInt8.max) else {
          throw AlfaBluetoothHIDProfileError.malformedReportDescriptor
        }
        global.reportID = UInt8(unsignedValue)
      case (1, 9):
        guard unsignedValue <= 4_096 else {
          throw AlfaBluetoothHIDProfileError.malformedReportDescriptor
        }
        global.reportCount = Int(unsignedValue)
      case (1, 10):
        globalStack.append(global)
      case (1, 11):
        guard let restored = globalStack.popLast() else {
          throw AlfaBluetoothHIDProfileError.malformedReportDescriptor
        }
        global = restored
      case (2, 0):
        local.usages.append(
          Self.fullUsage(unsignedValue, usagePage: global.usagePage)
        )
      case (2, 1):
        local.usageMinimum = Self.fullUsage(
          unsignedValue,
          usagePage: global.usagePage
        )
      case (2, 2):
        local.usageMaximum = Self.fullUsage(
          unsignedValue,
          usagePage: global.usagePage
        )
      case (0, 8):
        guard global.reportSize >= 0, global.reportCount >= 0,
          global.reportSize == 0
            || global.reportCount <= Int.max / global.reportSize
        else {
          throw AlfaBluetoothHIDProfileError.malformedReportDescriptor
        }
        let bitOffset = reportOffsets[global.reportID, default: 0]
        parsedFields.append(
          InputField(
            reportID: global.reportID,
            bitOffset: bitOffset,
            bitSize: global.reportSize,
            count: global.reportCount,
            usagePage: global.usagePage,
            usages: local.usages,
            usageMinimum: local.usageMinimum,
            isConstant: unsignedValue & 0x01 != 0,
            isVariable: unsignedValue & 0x02 != 0,
            isRelative: unsignedValue & 0x04 != 0,
            isSigned: global.logicalMinimum < 0
          )
        )
        reportOffsets[global.reportID] =
          bitOffset + global.reportSize * global.reportCount
        local.clear()
      case (0, 9), (0, 11), (0, 10), (0, 12):
        local.clear()
      default:
        break
      }
    }

    guard !parsedFields.isEmpty else {
      throw AlfaBluetoothHIDProfileError.malformedReportDescriptor
    }
    fields = parsedFields
    usesReportIDs = parsedFields.contains { $0.reportID != 0 }
  }

  func decode(_ report: Data) throws -> AlfaBluetoothHIDDecodedReport {
    guard !report.isEmpty else {
      throw AlfaBluetoothHIDProfileError.malformedInterruptReport
    }
    let reportID: UInt8
    let payload: Data
    if usesReportIDs {
      reportID = report[report.startIndex]
      payload = Data(report.dropFirst())
    } else {
      reportID = 0
      payload = report
    }

    var modifierMask: UInt8 = 0
    var keys: Set<UInt8> = []
    var hasKeyboard = false
    var buttons: UInt8 = 0
    var deltaX: Int32 = 0
    var deltaY: Int32 = 0
    var wheel: Int32 = 0
    var hasMouse = false
    var updatesMouseButtons = false

    for field in fields where field.reportID == reportID && !field.isConstant {
      guard field.bitSize <= 32 else {
        continue
      }
      for index in 0..<field.count {
        let bitOffset = field.bitOffset + index * field.bitSize
        guard
          let rawValue = Self.readBits(
            payload,
            offset: bitOffset,
            count: field.bitSize
          )
        else {
          throw AlfaBluetoothHIDProfileError.malformedInterruptReport
        }
        let value =
          field.isSigned
          ? Self.signExtend(rawValue, bitCount: field.bitSize)
          : Int32(bitPattern: rawValue)

        if field.isVariable {
          guard let usage = field.usage(at: index) else {
            continue
          }
          let usagePage = usage >> 16
          let usageID = UInt16(truncatingIfNeeded: usage)
          switch (usagePage, usageID) {
          case (0x07, 0xe0...0xe7):
            hasKeyboard = true
            if rawValue != 0 {
              modifierMask |= 1 << UInt8(usageID - 0xe0)
            }
          case (0x07, _):
            hasKeyboard = true
            if rawValue != 0, usageID <= UInt8.max {
              keys.insert(UInt8(usageID))
            }
          case (0x09, 1...8):
            hasMouse = true
            updatesMouseButtons = true
            if rawValue != 0 {
              buttons |= 1 << UInt8(usageID - 1)
            }
          case (0x01, 0x30):
            hasMouse = true
            if field.isRelative {
              deltaX = value
            }
          case (0x01, 0x31):
            hasMouse = true
            if field.isRelative {
              deltaY = value
            }
          case (0x01, 0x38):
            hasMouse = true
            if field.isRelative {
              wheel = value
            }
          default:
            break
          }
        } else if field.usagePage == 0x07 {
          hasKeyboard = true
          let usage = UInt8(truncatingIfNeeded: rawValue)
          if usage > 3 {
            keys.insert(usage)
          }
        }
      }
    }

    return AlfaBluetoothHIDDecodedReport(
      keyboard: hasKeyboard
        ? AlfaBluetoothKeyboardInput(
          modifierMask: modifierMask,
          keys: keys
        ) : nil,
      mouse: hasMouse
        ? AlfaBluetoothMouseInput(
          buttons: buttons,
          deltaX: deltaX,
          deltaY: deltaY,
          wheel: wheel,
          updatesButtons: updatesMouseButtons
        ) : nil
    )
  }

  static func decodeBootReport(
    _ report: Data,
    kind: AlfaBluetoothHIDDeviceKind
  ) throws -> AlfaBluetoothHIDDecodedReport {
    let bytes = [UInt8](report)
    switch kind {
    case .keyboard:
      guard bytes.count >= 8 else {
        throw AlfaBluetoothHIDProfileError.malformedInterruptReport
      }
      return AlfaBluetoothHIDDecodedReport(
        keyboard: AlfaBluetoothKeyboardInput(
          modifierMask: bytes[0],
          keys: Set(bytes[2..<8].filter { $0 > 3 })
        ),
        mouse: nil
      )
    case .mouse:
      guard bytes.count >= 3 else {
        throw AlfaBluetoothHIDProfileError.malformedInterruptReport
      }
      return AlfaBluetoothHIDDecodedReport(
        keyboard: nil,
        mouse: AlfaBluetoothMouseInput(
          buttons: bytes[0],
          deltaX: Int32(Int8(bitPattern: bytes[1])),
          deltaY: Int32(Int8(bitPattern: bytes[2])),
          wheel: bytes.count > 3 ? Int32(Int8(bitPattern: bytes[3])) : 0
        )
      )
    case .combo, .unknown:
      throw AlfaBluetoothHIDProfileError.reportDescriptorMissing
    }
  }

  private static func unsignedValue(_ bytes: [UInt8]) -> UInt32 {
    bytes.enumerated().reduce(UInt32(0)) {
      $0 | (UInt32($1.element) << UInt32($1.offset * 8))
    }
  }

  private static func signedValue(_ bytes: [UInt8]) -> Int64 {
    guard !bytes.isEmpty else {
      return 0
    }
    let value = UInt64(unsignedValue(bytes))
    let bitCount = bytes.count * 8
    if bitCount < 64, value & (UInt64(1) << UInt64(bitCount - 1)) != 0 {
      return Int64(bitPattern: value | (~UInt64(0) << UInt64(bitCount)))
    }
    return Int64(bitPattern: value)
  }

  private static func fullUsage(
    _ value: UInt32,
    usagePage: UInt32
  ) -> UInt32 {
    value > UInt16.max ? value : (usagePage << 16) | value
  }

  private static func readBits(
    _ data: Data,
    offset: Int,
    count: Int
  ) -> UInt32? {
    guard count >= 0, count <= 32, offset >= 0,
      offset + count <= data.count * 8
    else {
      return nil
    }
    var value: UInt32 = 0
    for bit in 0..<count {
      let sourceBit = offset + bit
      if data[data.startIndex + sourceBit / 8] & (1 << (sourceBit % 8)) != 0 {
        value |= 1 << UInt32(bit)
      }
    }
    return value
  }

  private static func signExtend(
    _ value: UInt32,
    bitCount: Int
  ) -> Int32 {
    guard bitCount > 0, bitCount < 32 else {
      return Int32(bitPattern: value)
    }
    let signBit = UInt32(1) << UInt32(bitCount - 1)
    let extended =
      value & signBit == 0
      ? value
      : value | (~UInt32(0) << UInt32(bitCount))
    return Int32(bitPattern: extended)
  }
}

extension AlfaBluetoothHIDReportDecoder.InputField {
  fileprivate func usage(at index: Int) -> UInt32? {
    if index < usages.count {
      return usages[index]
    }
    if let usageMinimum {
      return usageMinimum + UInt32(index)
    }
    return nil
  }
}

final class AlfaBluetoothClassicHIDProfile {
  private let session: AlfaBluetoothClassicL2CAPSession
  private let bridge: AlfaBluetoothHIDBridge

  init(
    session: AlfaBluetoothClassicL2CAPSession,
    bridge: AlfaBluetoothHIDBridge = AlfaBluetoothHIDBridge()
  ) {
    self.session = session
    self.bridge = bridge
  }

  func run(
    kind: AlfaBluetoothHIDDeviceKind,
    ready: (String) -> Void
  ) throws {
    var sdp = try AlfaBluetoothSDPClient(session: session)
    let records = try sdp.records(serviceUUID: 0x1124)
    guard let record = records.first else {
      throw AlfaBluetoothHIDProfileError.serviceNotFound
    }
    let descriptor = AlfaBluetoothSDP.hidReportDescriptor(in: record)
    let supportsBootProtocol: Bool
    if case .boolean(let enabled)? = record[0x020d] {
      supportsBootProtocol = enabled
    } else {
      supportsBootProtocol = false
    }
    let useBootProtocol =
      supportsBootProtocol
      && (kind == .keyboard || kind == .mouse)
    let decoder = try descriptor.map(AlfaBluetoothHIDReportDecoder.init)
    if !useBootProtocol, decoder == nil {
      throw AlfaBluetoothHIDProfileError.reportDescriptorMissing
    }

    let controlChannel = try session.openChannel(psm: 0x0011, mtu: 672)
    let interruptChannel = try session.openChannel(psm: 0x0013, mtu: 672)
    try session.send(
      Data([useBootProtocol ? 0x70 : 0x71]),
      on: controlChannel
    )
    let handshake = try session.receive(
      on: controlChannel,
      timeout: .seconds(3)
    )
    guard let result = handshake.first, result >> 4 == 0 else {
      throw AlfaBluetoothHIDProfileError.protocolRejected(
        handshake.first ?? UInt8.max
      )
    }

    ready(useBootProtocol ? "HID Boot Protocol" : "HID Report Protocol")
    while !Task.isCancelled {
      do {
        let packet = try session.receive(
          on: interruptChannel,
          timeout: .seconds(1)
        )
        guard packet.first == 0xa1, packet.count > 1 else {
          throw AlfaBluetoothHIDProfileError.malformedInterruptReport
        }
        let report = Data(packet.dropFirst())
        let decoded =
          if useBootProtocol {
            try AlfaBluetoothHIDReportDecoder.decodeBootReport(
              report,
              kind: kind
            )
          } else {
            try decoder!.decode(report)
          }
        if let keyboard = decoded.keyboard {
          try bridge.submit(keyboard: keyboard)
        }
        if let mouse = decoded.mouse {
          try bridge.submit(mouse: mouse)
        }
      } catch IOKitBluetoothControlTransportError.requestFailed(
        _,
        let result
      ) where result == kIOReturnTimeout {
        continue
      } catch AlfaBluetoothL2CAPError.negotiationTimedOut {
        continue
      }
    }
  }
}
