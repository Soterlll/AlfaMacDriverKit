import Foundation

@main
private enum BluetoothPresentationTests {
  static func main() {
    let event = Data([
      0x3e, 0x13, 0x02, 0x01,
      0x00, 0x01,
      0x66, 0x55, 0x44, 0x33, 0x22, 0x11,
      0x07,
      0x06, 0x09, 0x41, 0x6c, 0x66, 0x61, 0x42,
      0xd6,
    ])
    let reports = AlfaBluetoothAdvertisementParser.parse(event: event)
    precondition(reports.count == 1)
    precondition(reports[0].address == "11:22:33:44:55:66")
    precondition(reports[0].name == "AlfaB")
    precondition(reports[0].rssi == -42)
    precondition(reports[0].isConnectable)

    var unavailableSignal = event
    unavailableSignal[unavailableSignal.count - 1] = 0x7f
    precondition(
      AlfaBluetoothAdvertisementParser.parse(event: unavailableSignal)[0].rssi
        == nil
    )

    var malformed = event
    malformed[1] = 0xff
    precondition(AlfaBluetoothAdvertisementParser.parse(event: malformed).isEmpty)

    let inquiryWithRssi = Data([
      0x22, 0x0f, 0x01,
      0x66, 0x55, 0x44, 0x33, 0x22, 0x11,
      0x01, 0x00,
      0x04, 0x05, 0x06,
      0x78, 0x56,
      0xd0,
    ])
    let classicReports = AlfaBluetoothAdvertisementParser.parse(
      event: inquiryWithRssi
    )
    precondition(classicReports.count == 1)
    precondition(classicReports[0].address == "11:22:33:44:55:66")
    precondition(
      classicReports[0].addressType
        == AlfaBluetoothAdvertisement.classicAddressType
    )
    precondition(classicReports[0].rssi == -48)
    precondition(classicReports[0].pageScanRepetitionMode == 1)
    precondition(classicReports[0].clockOffset == 0x5678)
    precondition(classicReports[0].classOfDevice == 0x060504)

    var extendedInquiry = Data([
      0x2f, 0xff, 0x01,
      0x66, 0x55, 0x44, 0x33, 0x22, 0x11,
      0x01, 0x00,
      0x04, 0x05, 0x06,
      0x78, 0x56,
      0xd6,
      0x06, 0x09, 0x4d, 0x6f, 0x75, 0x73, 0x65,
    ])
    extendedInquiry.append(
      Data(repeating: 0, count: 257 - extendedInquiry.count)
    )
    let extendedReports = AlfaBluetoothAdvertisementParser.parse(
      event: extendedInquiry
    )
    precondition(extendedReports.count == 1)
    precondition(extendedReports[0].name == "Mouse")
    precondition(extendedReports[0].rssi == -42)

    var remoteName = Data([
      0x07, 0xff, 0x00,
      0x66, 0x55, 0x44, 0x33, 0x22, 0x11,
    ])
    remoteName.append(Data("Headphones".utf8))
    remoteName.append(Data(repeating: 0, count: 257 - remoteName.count))
    let namedReports = AlfaBluetoothAdvertisementParser.parse(
      event: remoteName
    )
    precondition(namedReports.count == 1)
    precondition(namedReports[0].name == "Headphones")

    let keyboardData = Data([
      0x03, 0x19, 0xc1, 0x03,
      0x03, 0x03, 0x12, 0x18,
    ])
    precondition(
      AlfaBluetoothAdvertisementParser.appearance(in: keyboardData) == 0x03c1
    )
    precondition(
      AlfaBluetoothAdvertisementParser.advertisesHumanInterfaceDevice(
        in: keyboardData
      )
    )

    let locationTrackerData = Data([
      0x1e, 0x16, 0xb2, 0xfc, 0x01, 0x00, 0xea, 0xe5,
      0x79, 0xf5, 0x78, 0x28, 0x30, 0x75, 0xfa, 0xec,
      0x67, 0x1b, 0x2a, 0x33, 0x7b, 0x45, 0xec, 0x90,
      0x46, 0xb1, 0xdd, 0x6e, 0xae, 0x01, 0x3c,
    ])
    precondition(
      AlfaBluetoothAdvertisementParser.serviceData16UUIDs(
        in: locationTrackerData
      ) == [0xfcb2]
    )
    precondition(
      AlfaBluetoothAdvertisementParser.advertisesLocationTracker(
        in: locationTrackerData
      )
    )
    precondition(
      !AlfaBluetoothAdvertisementParser.advertisesHumanInterfaceDevice(
        in: locationTrackerData
      )
    )

    var accumulator = AlfaBluetoothAdvertisementAccumulator()
    let firstFragment = AlfaBluetoothAdvertisement(
      address: "11:22:33:44:55:66",
      name: nil,
      rssi: -40,
      isConnectable: true,
      addressType: 1,
      advertisementData: Data([0x09, 0x09, 0x4b, 0x65, 0x79]),
      dataStatus: 1,
      advertisingSid: 3
    )
    let finalFragment = AlfaBluetoothAdvertisement(
      address: "11:22:33:44:55:66",
      name: nil,
      rssi: -41,
      isConnectable: true,
      addressType: 1,
      advertisementData: Data([0x62, 0x6f, 0x61, 0x72, 0x64]),
      advertisingSid: 3
    )
    precondition(accumulator.consume([firstFragment])[0].name == nil)
    let assembled = accumulator.consume([finalFragment])
    precondition(assembled.count == 1)
    precondition(assembled[0].name == "Keyboard")

    precondition(
      AlfaBluetoothAdvertisementParser.isValidAdvertisingData(keyboardData)
    )
    precondition(
      !AlfaBluetoothAdvertisementParser.isValidAdvertisingData(Data([0x62]))
    )
    let malformedExtendedEvent = Data([
      0x3e, 0x1b, 0x0d, 0x01, 0x13, 0x00, 0x01,
      0xa9, 0xd7, 0x43, 0x38, 0x00, 0xd1,
      0x01, 0x00, 0xff, 0x7f, 0xeb, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x01, 0x62,
    ])
    precondition(
      AlfaBluetoothAdvertisementParser.parse(event: malformedExtendedEvent)
        .isEmpty
    )
  }
}
