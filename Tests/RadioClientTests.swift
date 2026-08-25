import Foundation

private final class StubRadioTransport: AlfaFirmwareControlTransport {
  struct Call {
    let selector: UInt32
    let input: Data
    let outputSize: Int
  }

  private(set) var calls: [Call] = []

  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    calls.append(Call(selector: selector, input: input, outputSize: outputSize))
    if selector == 20 {
      return Data([
        1, 0, 0, 0,
        UInt8(AlfaRadioState.monitorReady.rawValue), 0, 0, 0,
        36, 0,
        AlfaRadioBand.band5GHz.rawValue,
        0, 0, 0, 0, 0,
      ])
    }
    if selector == 26 {
      var output = Data(repeating: 0, count: 8 + 128 * 4)
      output[0] = 1
      output[4] = 3
      output[8] = AlfaRadioBand.band2GHz.rawValue
      output[9] = 1
      output[10] = 1
      output[12] = AlfaRadioBand.band2GHz.rawValue
      output[14] = 6
      output[16] = AlfaRadioBand.band5GHz.rawValue
      output[17] = 1
      output[18] = 36
      return output
    }
    return Data()
  }
}

@main
private enum RadioClientTests {
  static func main() throws {
    let transport = StubRadioTransport()
    let client = AlfaRadioClient(transport: transport)
    let channels = [
      AlfaRadioChannel(number: 1, band: .band2GHz),
      AlfaRadioChannel(number: 6, band: .band2GHz),
      AlfaRadioChannel(number: 36, band: .band5GHz),
    ]
    try client.initialize(
      macAddress: [0x02, 0x11, 0x22, 0x33, 0x44, 0x55],
      countryCode: "DE",
      allowedChannels: channels,
      injectionChannels: [channels[0], channels[2]],
      initialChannel: channels[1]
    )
    precondition(transport.calls[0].selector == 16)
    precondition(transport.calls[0].input.count == 24 + channels.count * 4)
    let initializeBytes = [UInt8](transport.calls[0].input)
    precondition(initializeBytes[4] == 68)
    precondition(initializeBytes[5] == 69)
    precondition(initializeBytes[6] == 3)
    precondition(initializeBytes[8] == 0x02)
    precondition(initializeBytes[14] == 0)
    precondition(initializeBytes[16] == 6)
    precondition(initializeBytes[18] == 3)
    precondition(initializeBytes[24] == 0)
    precondition(initializeBytes[25] == 1)
    precondition(initializeBytes[26] == 1)
    precondition(initializeBytes[32] == 1)
    precondition(initializeBytes[33] == 1)
    precondition(initializeBytes[34] == 36)

    try client.enableMonitor()
    try client.setChannel(channels[2])
    let status = try client.status()
    let permissions = try client.channelPermissions()
    try client.disableMonitor()
    precondition(
      transport.calls.map(\.selector) == [16, 17, 19, 20, 26, 18]
    )
    precondition(status.state == .monitorReady)
    precondition(status.channel == channels[2])
    precondition(permissions.count == 3)
    precondition(permissions[0].channel == channels[0])
    precondition(permissions[0].injectionAllowed)
    precondition(!permissions[1].injectionAllowed)
    precondition(permissions[2].channel == channels[2])
    precondition(permissions[2].injectionAllowed)

    do {
      try client.initialize(
        macAddress: [1, 2],
        countryCode: "DE",
        allowedChannels: channels,
        initialChannel: channels[0]
      )
      assertionFailure("Expected invalid MAC")
    } catch let error as AlfaRadioClientError {
      precondition(error == .invalidMacAddress)
    }

    do {
      try client.initialize(
        macAddress: [2, 1, 2, 3, 4, 5],
        countryCode: "de",
        allowedChannels: channels,
        initialChannel: channels[0]
      )
      assertionFailure("Expected invalid country")
    } catch let error as AlfaRadioClientError {
      precondition(error == .invalidCountryCode)
    }

    do {
      try client.initialize(
        macAddress: [2, 1, 2, 3, 4, 5],
        countryCode: "DE",
        allowedChannels: [channels[0], channels[0]],
        initialChannel: channels[0]
      )
      assertionFailure("Expected duplicate channel")
    } catch let error as AlfaRadioClientError {
      precondition(error == .duplicateChannel(channels[0]))
    }

    let disallowed = AlfaRadioChannel(number: 44, band: .band5GHz)
    do {
      try client.initialize(
        macAddress: [2, 1, 2, 3, 4, 5],
        countryCode: "DE",
        allowedChannels: channels,
        injectionChannels: [disallowed],
        initialChannel: channels[0]
      )
      assertionFailure("Expected disallowed injection channel")
    } catch let error as AlfaRadioClientError {
      precondition(error == .injectionChannelNotAllowed(disallowed))
    }
  }
}
