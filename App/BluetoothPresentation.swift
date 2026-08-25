import Foundation

struct AlfaBluetoothAdvertisement: Equatable, Sendable {
  static let classicAddressType = UInt8.max

  let address: String
  let name: String?
  let rssi: Int?
  let isConnectable: Bool
  let addressType: UInt8
  let advertisementData: Data
  let dataStatus: UInt8
  let advertisingSid: UInt8?
  let isScanResponse: Bool
  let pageScanRepetitionMode: UInt8?
  let clockOffset: UInt16?
  let classOfDevice: UInt32?

  init(
    address: String,
    name: String?,
    rssi: Int?,
    isConnectable: Bool,
    addressType: UInt8,
    advertisementData: Data,
    dataStatus: UInt8 = 0,
    advertisingSid: UInt8? = nil,
    isScanResponse: Bool = false,
    pageScanRepetitionMode: UInt8? = nil,
    clockOffset: UInt16? = nil,
    classOfDevice: UInt32? = nil
  ) {
    self.address = address
    self.name = name
    self.rssi = rssi
    self.isConnectable = isConnectable
    self.addressType = addressType
    self.advertisementData = advertisementData
    self.dataStatus = dataStatus
    self.advertisingSid = advertisingSid
    self.isScanResponse = isScanResponse
    self.pageScanRepetitionMode = pageScanRepetitionMode
    self.clockOffset = clockOffset
    self.classOfDevice = classOfDevice
  }
}

enum AlfaBluetoothAdvertisementParser {
  static func parse(event: Data) -> [AlfaBluetoothAdvertisement] {
    let bytes = [UInt8](event)
    guard bytes.count >= 2,
      Int(bytes[1]) + 2 == bytes.count
    else {
      return []
    }
    switch bytes[0] {
    case 0x3e:
      guard bytes.count >= 4 else {
        return []
      }
      switch bytes[2] {
      case 0x02:
        return parseLegacyReports(bytes)
      case 0x0d:
        return parseExtendedReports(bytes)
      default:
        return []
      }
    case 0x02:
      return parseClassicInquiryReports(bytes, includesRssi: false)
    case 0x22:
      return parseClassicInquiryReports(bytes, includesRssi: true)
    case 0x2f:
      return parseExtendedInquiryResult(bytes)
    case 0x07:
      return parseRemoteNameComplete(bytes)
    default:
      return []
    }
  }

  private static func parseClassicInquiryReports(
    _ bytes: [UInt8],
    includesRssi: Bool
  ) -> [AlfaBluetoothAdvertisement] {
    guard bytes.count >= 3 else {
      return []
    }
    let reportCount = Int(bytes[2])
    let reportSize = includesRssi ? 14 : 13
    guard bytes.count == 3 + reportCount * reportSize else {
      return []
    }
    var reports: [AlfaBluetoothAdvertisement] = []
    reports.reserveCapacity(reportCount)
    var offset = 3
    for _ in 0..<reportCount {
      let classOfDevice =
        UInt32(bytes[offset + 8])
        | (UInt32(bytes[offset + 9]) << 8)
        | (UInt32(bytes[offset + 10]) << 16)
      reports.append(
        AlfaBluetoothAdvertisement(
          address: formatAddress(bytes[(offset)..<(offset + 6)]),
          name: nil,
          rssi: includesRssi ? signalStrength(bytes[offset + 13]) : nil,
          isConnectable: true,
          addressType: AlfaBluetoothAdvertisement.classicAddressType,
          advertisementData: Data(),
          pageScanRepetitionMode: bytes[offset + 6],
          clockOffset: readUInt16(bytes, at: offset + 11),
          classOfDevice: classOfDevice
        )
      )
      offset += reportSize
    }
    return reports
  }

  private static func parseExtendedInquiryResult(
    _ bytes: [UInt8]
  ) -> [AlfaBluetoothAdvertisement] {
    guard bytes.count == 257, bytes[2] == 1 else {
      return []
    }
    let classOfDevice =
      UInt32(bytes[11])
      | (UInt32(bytes[12]) << 8)
      | (UInt32(bytes[13]) << 16)
    let inquiryData = Data(bytes[17..<257])
    return [
      AlfaBluetoothAdvertisement(
        address: formatAddress(bytes[3..<9]),
        name: localName(in: inquiryData),
        rssi: signalStrength(bytes[16]),
        isConnectable: true,
        addressType: AlfaBluetoothAdvertisement.classicAddressType,
        advertisementData: inquiryData,
        pageScanRepetitionMode: bytes[9],
        clockOffset: readUInt16(bytes, at: 14),
        classOfDevice: classOfDevice
      )
    ]
  }

  private static func parseRemoteNameComplete(
    _ bytes: [UInt8]
  ) -> [AlfaBluetoothAdvertisement] {
    guard bytes.count == 257, bytes[2] == 0 else {
      return []
    }
    let rawName = bytes[9..<257].prefix { $0 != 0 }
    guard let name = String(bytes: rawName, encoding: .utf8),
      !name.isEmpty
    else {
      return []
    }
    return [
      AlfaBluetoothAdvertisement(
        address: formatAddress(bytes[3..<9]),
        name: name,
        rssi: nil,
        isConnectable: true,
        addressType: AlfaBluetoothAdvertisement.classicAddressType,
        advertisementData: Data()
      )
    ]
  }

  private static func parseLegacyReports(
    _ bytes: [UInt8]
  ) -> [AlfaBluetoothAdvertisement] {
    let reportCount = Int(bytes[3])
    var offset = 4
    var reports: [AlfaBluetoothAdvertisement] = []
    reports.reserveCapacity(reportCount)

    for _ in 0..<reportCount {
      guard offset + 10 <= bytes.count else {
        return []
      }
      let eventType = bytes[offset]
      let addressType = bytes[offset + 1]
      let address = formatAddress(bytes[(offset + 2)..<(offset + 8)])
      let dataLength = Int(bytes[offset + 8])
      let dataStart = offset + 9
      let dataEnd = dataStart + dataLength
      guard dataEnd < bytes.count else {
        return []
      }
      let advertisementData = Data(bytes[dataStart..<dataEnd])
      if isValidAdvertisingData(advertisementData) {
        reports.append(
          AlfaBluetoothAdvertisement(
            address: address,
            name: localName(in: advertisementData),
            rssi: signalStrength(bytes[dataEnd]),
            isConnectable: eventType == 0x00 || eventType == 0x01,
            addressType: addressType,
            advertisementData: advertisementData
          )
        )
      }
      offset = dataEnd + 1
    }
    return offset == bytes.count ? reports : []
  }

  private static func parseExtendedReports(
    _ bytes: [UInt8]
  ) -> [AlfaBluetoothAdvertisement] {
    let reportCount = Int(bytes[3])
    var offset = 4
    var reports: [AlfaBluetoothAdvertisement] = []
    reports.reserveCapacity(reportCount)

    for _ in 0..<reportCount {
      guard offset + 24 <= bytes.count else {
        return []
      }
      let eventType = UInt16(bytes[offset]) | (UInt16(bytes[offset + 1]) << 8)
      let dataStatus = (eventType >> 5) & 0x03
      guard dataStatus != 0x03 else {
        return []
      }
      let addressType = bytes[offset + 2]
      let address = formatAddress(bytes[(offset + 3)..<(offset + 9)])
      let advertisingSid = bytes[offset + 11]
      let dataLength = Int(bytes[offset + 23])
      let dataStart = offset + 24
      let dataEnd = dataStart + dataLength
      guard dataEnd <= bytes.count else {
        return []
      }
      let advertisementData = Data(bytes[dataStart..<dataEnd])
      if dataStatus == 1 || isValidAdvertisingData(advertisementData) {
        reports.append(
          AlfaBluetoothAdvertisement(
            address: address,
            name: dataStatus == 0 ? localName(in: advertisementData) : nil,
            rssi: signalStrength(bytes[offset + 13]),
            isConnectable: (eventType & 0x0001) != 0,
            addressType: addressType,
            advertisementData: advertisementData,
            dataStatus: UInt8(dataStatus),
            advertisingSid: advertisingSid == 0xff ? nil : advertisingSid,
            isScanResponse: (eventType & 0x0008) != 0
          )
        )
      }
      offset = dataEnd
    }
    return offset == bytes.count ? reports : []
  }

  private static func formatAddress(
    _ littleEndianBytes: ArraySlice<UInt8>
  ) -> String {
    littleEndianBytes.reversed().map { String(format: "%02X", $0) }
      .joined(separator: ":")
  }

  private static func signalStrength(_ value: UInt8) -> Int? {
    let signal = Int(Int8(bitPattern: value))
    return (-127...20).contains(signal) ? signal : nil
  }

  private static func readUInt16(
    _ bytes: [UInt8],
    at offset: Int
  ) -> UInt16 {
    UInt16(bytes[offset]) | (UInt16(bytes[offset + 1]) << 8)
  }

  static func localName(in advertisementData: Data) -> String? {
    let bytes = [UInt8](advertisementData)
    var offset = 0
    var shortenedName: String?
    while offset < bytes.count {
      let length = Int(bytes[offset])
      if length == 0 {
        break
      }
      guard length >= 1, offset + 1 + length <= bytes.count else {
        return nil
      }
      let type = bytes[offset + 1]
      if type == 0x08 || type == 0x09 {
        let nameBytes = bytes[(offset + 2)..<(offset + 1 + length)]
        if let name = String(bytes: nameBytes, encoding: .utf8), !name.isEmpty {
          if type == 0x09 {
            return name
          }
          shortenedName = name
        }
      }
      offset += length + 1
    }
    return shortenedName
  }

  static func isValidAdvertisingData(_ advertisementData: Data) -> Bool {
    let bytes = [UInt8](advertisementData)
    var offset = 0
    while offset < bytes.count {
      let length = Int(bytes[offset])
      if length == 0 {
        return bytes[(offset + 1)...].allSatisfy { $0 == 0 }
      }
      guard length >= 1, offset + 1 + length <= bytes.count else {
        return false
      }
      offset += length + 1
    }
    return true
  }

  static func appearance(in advertisementData: Data) -> UInt16? {
    value16(forType: 0x19, in: advertisementData)
  }

  static func advertisesHumanInterfaceDevice(
    in advertisementData: Data
  ) -> Bool {
    let bytes = [UInt8](advertisementData)
    var offset = 0
    while offset < bytes.count {
      let length = Int(bytes[offset])
      if length == 0 {
        break
      }
      guard length >= 1, offset + 1 + length <= bytes.count else {
        return false
      }
      let type = bytes[offset + 1]
      if type == 0x02 || type == 0x03 {
        var valueOffset = offset + 2
        let valueEnd = offset + 1 + length
        while valueOffset + 1 < valueEnd {
          if readUInt16(bytes, at: valueOffset) == 0x1812 {
            return true
          }
          valueOffset += 2
        }
      }
      offset += length + 1
    }
    return false
  }

  static func advertisesLocationTracker(
    in advertisementData: Data
  ) -> Bool {
    serviceData16UUIDs(in: advertisementData).contains(0xfcb2)
  }

  static func serviceData16UUIDs(
    in advertisementData: Data
  ) -> [UInt16] {
    let bytes = [UInt8](advertisementData)
    var offset = 0
    var uuids: [UInt16] = []
    while offset < bytes.count {
      let length = Int(bytes[offset])
      if length == 0 {
        break
      }
      guard length >= 1, offset + 1 + length <= bytes.count else {
        return []
      }
      if bytes[offset + 1] == 0x16, length >= 3 {
        uuids.append(readUInt16(bytes, at: offset + 2))
      }
      offset += length + 1
    }
    return uuids
  }

  private static func value16(
    forType expectedType: UInt8,
    in advertisementData: Data
  ) -> UInt16? {
    let bytes = [UInt8](advertisementData)
    var offset = 0
    while offset < bytes.count {
      let length = Int(bytes[offset])
      if length == 0 {
        break
      }
      guard length >= 1, offset + 1 + length <= bytes.count else {
        return nil
      }
      if bytes[offset + 1] == expectedType, length >= 3 {
        return readUInt16(bytes, at: offset + 2)
      }
      offset += length + 1
    }
    return nil
  }
}

struct AlfaBluetoothAdvertisementAccumulator {
  private struct FragmentKey: Hashable {
    let address: String
    let addressType: UInt8
    let advertisingSid: UInt8?
    let isScanResponse: Bool
  }

  private var fragments: [FragmentKey: Data] = [:]

  mutating func consume(
    _ reports: [AlfaBluetoothAdvertisement]
  ) -> [AlfaBluetoothAdvertisement] {
    reports.map { report in
      let key = FragmentKey(
        address: report.address,
        addressType: report.addressType,
        advertisingSid: report.advertisingSid,
        isScanResponse: report.isScanResponse
      )
      guard report.advertisingSid != nil else {
        return report
      }
      if report.dataStatus == 1 {
        var data = fragments[key] ?? Data()
        data.append(report.advertisementData)
        fragments[key] = data.count <= 1_650 ? data : report.advertisementData
        return report
      }
      guard report.dataStatus == 0, let prefix = fragments.removeValue(forKey: key)
      else {
        fragments[key] = nil
        return report
      }
      var advertisementData = prefix
      advertisementData.append(report.advertisementData)
      return AlfaBluetoothAdvertisement(
        address: report.address,
        name: AlfaBluetoothAdvertisementParser.localName(
          in: advertisementData
        ),
        rssi: report.rssi,
        isConnectable: report.isConnectable,
        addressType: report.addressType,
        advertisementData: advertisementData,
        dataStatus: 0,
        advertisingSid: report.advertisingSid,
        isScanResponse: report.isScanResponse,
        pageScanRepetitionMode: report.pageScanRepetitionMode,
        clockOffset: report.clockOffset,
        classOfDevice: report.classOfDevice
      )
    }
  }
}
