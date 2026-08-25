import Foundation

private final class StubInjectionTransport: AlfaFirmwareControlTransport {
  struct Call {
    let selector: UInt32
    let input: Data
    let outputSize: Int
  }

  private(set) var calls: [Call] = []

  func call(selector: UInt32, input: Data, outputSize: Int) throws -> Data {
    calls.append(Call(selector: selector, input: input, outputSize: outputSize))
    if selector == 24 {
      return Data([
        1, 0, 0, 0,
        7,
        AlfaTxQueue.bestEffort.rawValue,
        0, 0,
        96, 0, 0, 0,
        0, 0, 0, 0,
        1, 0, 0, 0, 0, 0, 0, 0,
      ])
    }
    if selector == 27 {
      return Data([
        1, 0, 0, 0,
        1,
        0,
        2,
        3,
        7, 0,
        0x12, 0,
        0x78, 0x56, 0x34, 0x12,
        0x41, 0x01,
        4,
        2,
        1,
        0,
        0x01, 0x02,
        42, 0, 0, 0, 0, 0, 0, 0,
        3, 0, 0, 0, 0, 0, 0, 0,
      ])
    }
    return Data([
      1, 0, 0, 0,
      6, 0, 0, 0,
      2, 0, 0, 0, 0, 0, 0, 0,
      1, 0, 0, 0, 0, 0, 0, 0,
      96, 0, 0, 0,
      0, 0, 0, 0,
      7,
      AlfaTxQueue.bestEffort.rawValue,
      0, 0, 0, 0, 0, 0,
    ])
  }
}

@main
private enum InjectionClientTests {
  static func main() throws {
    let transport = StubInjectionTransport()
    let client = AlfaInjectionClient(transport: transport)
    let channel = AlfaRadioChannel(number: 6, band: .band2GHz)
    var options = AlfaInjectionOptions(
      channel: channel,
      rate: AlfaTxRate(mode: .cck, index: 0, spatialStreams: 1)
    )
    options.packetIdentifier = 7

    var frame = Data(repeating: 0, count: 24)
    frame[0] = 0x40
    frame[4] = 0x02
    frame[22] = 0x30
    frame[23] = 0x12
    let receipt = try client.inject(frame: frame, options: options)
    precondition(receipt.packetIdentifier == 7)
    precondition(receipt.queue == .bestEffort)
    precondition(receipt.usbPacketLength == 96)
    precondition(receipt.submissionSequence == 1)

    let call = transport.calls[0]
    precondition(call.selector == 24)
    precondition(call.outputSize == 24)
    let request = [UInt8](call.input)
    precondition(request.count == 48)
    precondition(request[4] == 6)
    precondition(request[6] == AlfaRadioBand.band2GHz.rawValue)
    precondition(request[7] == AlfaTxPhyMode.cck.rawValue)
    precondition(request[9] == 1)
    precondition(request[13] == 7)
    precondition(request[15] == 0x06)
    precondition(request[16] == 24)
    precondition(request[24] == 0x40)

    let statistics = try client.statistics()
    precondition(statistics.submissions == 2)
    precondition(statistics.failures == 1)
    precondition(statistics.lastUsbPacketLength == 96)
    precondition(statistics.lastPacketIdentifier == 7)
    precondition(statistics.lastQueue == .bestEffort)

    let status = try client.txStatus(packetIdentifier: 7)
    precondition(status?.packetIdentifier == 7)
    precondition(status?.finalRate == 0x12)
    precondition(status?.timestampMicroseconds == 0x1234_5678)
    precondition(status?.airtimeMicroseconds == 321)
    precondition(status?.queue == 4)
    precondition(status?.state == 2)
    precondition(status?.transmissionCount == 3)
    precondition(status?.finalBandwidth == 2)
    precondition(status?.finalGuardInterval == 1)
    precondition(status?.wirelessClientIndex == 513)
    precondition(status?.acknowledged == false)
    precondition(status?.ampdu == true)
    precondition(status?.blockAckError == true)
    precondition(status?.sequence == 42)
    let statusCall = transport.calls[2]
    precondition(statusCall.selector == 27)
    precondition(statusCall.outputSize == 40)
    precondition([UInt8](statusCall.input) == [1, 0, 0, 0, 7, 0, 0, 0])

    options.packetIdentifier = 0
    do {
      _ = try client.inject(frame: frame, options: options)
      assertionFailure("Expected invalid packet identifier")
    } catch let error as AlfaInjectionClientError {
      precondition(error == .invalidPacketIdentifier(0))
    }

    do {
      _ = try client.txStatus(packetIdentifier: 128)
      assertionFailure("Expected invalid packet identifier")
    } catch let error as AlfaInjectionClientError {
      precondition(error == .invalidPacketIdentifier(128))
    }
  }
}
