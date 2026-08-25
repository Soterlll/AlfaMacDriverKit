import Foundation

@main
struct BluetoothHOGPTests {
  static func main() throws {
    try testServiceParsing()
    try test128BitServiceParsing()
    try testCharacteristicParsing()
    try test128BitCharacteristicParsing()
    try testDescriptorParsing()
    try test128BitDescriptorParsing()
    try testWriteWithoutResponsePacket()
    try testDellMouseExitSuspendCommand()
    testPeerDiscoveryRequestResponses()
  }

  private static func test128BitServiceParsing() throws {
    let uuid = Data(0..<16)
    let services = try AlfaBluetoothGATTClient.parseServiceResponse(
      Data([0x11, 0x14, 0x09, 0x00, 0x10, 0x00]) + uuid
    )
    precondition(
      services
        == [
          AlfaBluetoothGATTService(
            startHandle: 9,
            endHandle: 16,
            uuid128: uuid
          )
        ]
    )
  }

  private static func testServiceParsing() throws {
    let services = try AlfaBluetoothGATTClient.parseServiceResponse(
      Data([0x11, 0x06, 0x01, 0x00, 0x08, 0x00, 0x12, 0x18])
    )
    precondition(
      services == [
        AlfaBluetoothGATTService(
          startHandle: 1,
          endHandle: 8,
          uuid: 0x1812
        )
      ]
    )
  }

  private static func test128BitCharacteristicParsing() throws {
    let uuid = Data(0..<16)
    let characteristics =
      try AlfaBluetoothGATTClient
      .parseCharacteristicResponse(
        Data([0x09, 0x15, 0x11, 0x00, 0x10, 0x12, 0x00]) + uuid
      )
    precondition(
      characteristics
        == [
          AlfaBluetoothGATTCharacteristic(
            declarationHandle: 17,
            valueHandle: 18,
            properties: 0x10,
            uuid128: uuid
          )
        ]
    )
  }

  private static func testCharacteristicParsing() throws {
    let characteristics =
      try AlfaBluetoothGATTClient
      .parseCharacteristicResponse(
        Data([0x09, 0x07, 0x02, 0x00, 0x12, 0x03, 0x00, 0x4d, 0x2a])
      )
    precondition(
      characteristics == [
        AlfaBluetoothGATTCharacteristic(
          declarationHandle: 2,
          valueHandle: 3,
          properties: 0x12,
          uuid: 0x2a4d
        )
      ]
    )
  }

  private static func testDescriptorParsing() throws {
    let descriptors = try AlfaBluetoothGATTClient.parseDescriptorResponse(
      Data([0x05, 0x01, 0x04, 0x00, 0x02, 0x29, 0x05, 0x00, 0x08, 0x29])
    )
    precondition(
      descriptors == [
        AlfaBluetoothGATTDescriptor(handle: 4, uuid: 0x2902),
        AlfaBluetoothGATTDescriptor(handle: 5, uuid: 0x2908),
      ]
    )
  }

  private static func test128BitDescriptorParsing() throws {
    let uuid = Data(0..<16)
    let descriptors = try AlfaBluetoothGATTClient.parseDescriptorResponse(
      Data([0x05, 0x02, 0x06, 0x00]) + uuid
    )
    precondition(
      descriptors
        == [AlfaBluetoothGATTDescriptor(handle: 6, uuid128: uuid)]
    )
  }

  private static func testWriteWithoutResponsePacket() throws {
    let packet = try AlfaBluetoothGATTClient.writeWithoutResponsePacket(
      handle: 0x1234,
      value: Data([0x01]),
      mtu: 23
    )
    precondition(packet == Data([0x52, 0x34, 0x12, 0x01]))

    do {
      _ = try AlfaBluetoothGATTClient.writeWithoutResponsePacket(
        handle: 1,
        value: Data(repeating: 0, count: 21),
        mtu: 23
      )
      preconditionFailure("Expected an ATT MTU length error")
    } catch AlfaBluetoothGATTError.writeValueTooLong(21) {
    }
  }

  private static func testDellMouseExitSuspendCommand() throws {
    let characteristics =
      try AlfaBluetoothGATTClient.parseCharacteristicResponse(
        Data([
          0x09, 0x07,
          0x33, 0x00, 0x02, 0x34, 0x00, 0x4a, 0x2a,
          0x35, 0x00, 0x04, 0x36, 0x00, 0x4c, 0x2a,
        ])
      )
    let controlPoint = AlfaBluetoothHOGPProfile.hidControlPoint(
      in: characteristics
    )
    guard let controlPoint else {
      preconditionFailure("Expected the Dell mouse HID Control Point")
    }
    precondition(controlPoint.valueHandle == 0x0036)
    precondition(controlPoint.properties == 0x04)
    let packet = try AlfaBluetoothGATTClient.writeWithoutResponsePacket(
      handle: controlPoint.valueHandle,
      value: Data([0x01]),
      mtu: 23
    )
    precondition(packet == Data([0x52, 0x36, 0x00, 0x01]))

    let unsupported = AlfaBluetoothGATTCharacteristic(
      declarationHandle: 0x35,
      valueHandle: 0x36,
      properties: 0x02,
      uuid: 0x2a4c
    )
    precondition(
      AlfaBluetoothHOGPProfile.hidControlPoint(in: [unsupported]) == nil
    )
  }

  private static func testPeerDiscoveryRequestResponses() {
    precondition(
      AlfaBluetoothGATTClient.peerRequestErrorResponse(
        Data([0x04, 0x01, 0x00, 0xff, 0xff])
      ) == Data([0x01, 0x04, 0x01, 0x00, 0x0a])
    )
    precondition(
      AlfaBluetoothGATTClient.peerRequestErrorResponse(
        Data([0x06, 0x01, 0x00, 0xff, 0xff, 0x00, 0x28, 0x00, 0x18])
      ) == Data([0x01, 0x06, 0x01, 0x00, 0x0a])
    )
    precondition(
      AlfaBluetoothGATTClient.peerRequestErrorResponse(
        Data([0x08, 0x01, 0x00, 0xff, 0xff, 0x05, 0x2a])
      ) == Data([0x01, 0x08, 0x01, 0x00, 0x0a])
    )
    precondition(
      AlfaBluetoothGATTClient.peerRequestErrorResponse(
        Data([0x10, 0x01, 0x00, 0xff, 0xff, 0x00, 0x28])
      ) == Data([0x01, 0x10, 0x01, 0x00, 0x0a])
    )
    precondition(
      AlfaBluetoothGATTClient.peerRequestErrorResponse(
        Data([0x08, 0x00, 0x00, 0xff, 0xff, 0x05, 0x2a])
      ) == Data([0x01, 0x08, 0x00, 0x00, 0x01])
    )
    precondition(
      AlfaBluetoothGATTClient.peerRequestErrorResponse(
        Data([0x08, 0x02, 0x00, 0x01, 0x00, 0x05, 0x2a])
      ) == Data([0x01, 0x08, 0x02, 0x00, 0x01])
    )
    precondition(
      AlfaBluetoothGATTClient.peerRequestErrorResponse(Data([0x08]))
        == Data([0x01, 0x08, 0x00, 0x00, 0x04])
    )
    precondition(
      AlfaBluetoothGATTClient.peerRequestErrorResponse(
        Data([0x06, 0x01, 0x00, 0xff, 0xff])
      ) == Data([0x01, 0x06, 0x00, 0x00, 0x04])
    )
    precondition(
      AlfaBluetoothGATTClient.peerRequestErrorResponse(
        Data([0x0a, 0x01, 0x00])
      ) == nil
    )
  }
}
