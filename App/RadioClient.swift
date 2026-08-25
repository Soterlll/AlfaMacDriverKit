import Foundation

enum AlfaRadioBand: UInt8, Hashable, Sendable {
  case band2GHz = 0
  case band5GHz = 1
  case band6GHz = 2
}

struct AlfaRadioChannel: Equatable, Hashable, Sendable {
  let number: UInt16
  let band: AlfaRadioBand
}

enum AlfaRadioState: UInt32, Sendable {
  case idle = 0
  case firmwareReady = 1
  case radioInitializing = 2
  case radioReady = 3
  case monitorEnabling = 4
  case monitorReady = 5
  case recoveryRequired = 6
  case stationReady = 7
}

struct AlfaRadioStatus: Equatable, Sendable {
  let state: AlfaRadioState
  let channel: AlfaRadioChannel
}

struct AlfaRadioChannelPermission: Equatable, Sendable {
  let channel: AlfaRadioChannel
  let injectionAllowed: Bool
}

enum AlfaRadioClientError: Error, Equatable {
  case invalidMacAddress
  case invalidAntennaMask
  case invalidCountryCode
  case invalidChannelCount(Int)
  case duplicateChannel(AlfaRadioChannel)
  case initialChannelNotAllowed
  case injectionChannelNotAllowed(AlfaRadioChannel)
  case invalidStatusLength(Int)
  case unsupportedStatusVersion(UInt32)
  case invalidRadioState(UInt32)
  case invalidRadioBand(UInt8)
  case malformedStatus
  case invalidChannelPermissionsLength(Int)
  case invalidChannelPermissionsCount(Int)
  case malformedChannelPermissions
}

struct AlfaRadioClient {
  static let maximumChannels = 128
  private static let channelPermissionsWireSize =
    8 + maximumChannels * 4

  private enum Selector {
    static let initialize: UInt32 = 16
    static let enableMonitor: UInt32 = 17
    static let disableMonitor: UInt32 = 18
    static let setChannel: UInt32 = 19
    static let status: UInt32 = 20
    static let channels: UInt32 = 26
  }

  private let transport: any AlfaFirmwareControlTransport

  init(transport: any AlfaFirmwareControlTransport) {
    self.transport = transport
  }

  func initialize(
    macAddress: [UInt8],
    txAntennaMask: UInt8 = 0x03,
    rxAntennaMask: UInt8 = 0x03,
    countryCode: String,
    allowedChannels: [AlfaRadioChannel],
    injectionChannels: Set<AlfaRadioChannel> = [],
    initialChannel: AlfaRadioChannel
  ) throws {
    let request = try Self.initializeRequest(
      macAddress: macAddress,
      txAntennaMask: txAntennaMask,
      rxAntennaMask: rxAntennaMask,
      countryCode: countryCode,
      allowedChannels: allowedChannels,
      injectionChannels: injectionChannels,
      initialChannel: initialChannel
    )
    _ = try transport.call(
      selector: Selector.initialize,
      input: request,
      outputSize: 0
    )
  }

  func enableMonitor() throws {
    _ = try transport.call(
      selector: Selector.enableMonitor,
      input: Data(),
      outputSize: 0
    )
  }

  func disableMonitor() throws {
    _ = try transport.call(
      selector: Selector.disableMonitor,
      input: Data(),
      outputSize: 0
    )
  }

  func setChannel(_ channel: AlfaRadioChannel) throws {
    var request = Data()
    request.appendLittleEndianRadio(UInt32(1))
    request.append(channel.band.rawValue)
    request.append(0)
    request.appendLittleEndianRadio(channel.number)
    _ = try transport.call(
      selector: Selector.setChannel,
      input: request,
      outputSize: 0
    )
  }

  func status() throws -> AlfaRadioStatus {
    let data = try transport.call(
      selector: Selector.status,
      input: Data(),
      outputSize: 16
    )
    guard data.count == 16 else {
      throw AlfaRadioClientError.invalidStatusLength(data.count)
    }
    let bytes = [UInt8](data)
    let version = bytes.readUInt32Radio(at: 0)
    guard version == 1 else {
      throw AlfaRadioClientError.unsupportedStatusVersion(version)
    }
    let rawState = bytes.readUInt32Radio(at: 4)
    guard let state = AlfaRadioState(rawValue: rawState) else {
      throw AlfaRadioClientError.invalidRadioState(rawState)
    }
    guard let band = AlfaRadioBand(rawValue: bytes[10]) else {
      throw AlfaRadioClientError.invalidRadioBand(bytes[10])
    }
    guard bytes[11...15].allSatisfy({ $0 == 0 }) else {
      throw AlfaRadioClientError.malformedStatus
    }
    return AlfaRadioStatus(
      state: state,
      channel: AlfaRadioChannel(
        number: bytes.readUInt16Radio(at: 8),
        band: band
      )
    )
  }

  func channelPermissions() throws -> [AlfaRadioChannelPermission] {
    let data = try transport.call(
      selector: Selector.channels,
      input: Data(),
      outputSize: Self.channelPermissionsWireSize
    )
    guard data.count == Self.channelPermissionsWireSize else {
      throw AlfaRadioClientError.invalidChannelPermissionsLength(data.count)
    }
    let bytes = [UInt8](data)
    let version = bytes.readUInt32Radio(at: 0)
    guard version == 1 else {
      throw AlfaRadioClientError.unsupportedStatusVersion(version)
    }
    let count = Int(bytes.readUInt16Radio(at: 4))
    guard count <= Self.maximumChannels else {
      throw AlfaRadioClientError.invalidChannelPermissionsCount(count)
    }
    guard bytes[6] == 0, bytes[7] == 0 else {
      throw AlfaRadioClientError.malformedChannelPermissions
    }

    var permissions: [AlfaRadioChannelPermission] = []
    permissions.reserveCapacity(count)
    for index in 0..<count {
      let offset = 8 + index * 4
      guard let band = AlfaRadioBand(rawValue: bytes[offset]),
        bytes[offset + 1] <= 1
      else {
        throw AlfaRadioClientError.malformedChannelPermissions
      }
      permissions.append(
        AlfaRadioChannelPermission(
          channel: AlfaRadioChannel(
            number: bytes.readUInt16Radio(at: offset + 2),
            band: band
          ),
          injectionAllowed: bytes[offset + 1] == 1
        )
      )
    }
    let usedLength = 8 + count * 4
    guard bytes[usedLength...].allSatisfy({ $0 == 0 }) else {
      throw AlfaRadioClientError.malformedChannelPermissions
    }
    return permissions
  }

  private static func initializeRequest(
    macAddress: [UInt8],
    txAntennaMask: UInt8,
    rxAntennaMask: UInt8,
    countryCode: String,
    allowedChannels: [AlfaRadioChannel],
    injectionChannels: Set<AlfaRadioChannel>,
    initialChannel: AlfaRadioChannel
  ) throws -> Data {
    guard macAddress.count == 6,
      !macAddress.allSatisfy({ $0 == 0 }),
      macAddress[0] & 1 == 0
    else {
      throw AlfaRadioClientError.invalidMacAddress
    }
    guard txAntennaMask != 0, rxAntennaMask != 0 else {
      throw AlfaRadioClientError.invalidAntennaMask
    }
    let countryBytes = Array(countryCode.utf8)
    guard countryBytes.count == 2,
      countryBytes == [48, 48]
        || countryBytes.allSatisfy({ $0 >= 65 && $0 <= 90 })
    else {
      throw AlfaRadioClientError.invalidCountryCode
    }
    guard !allowedChannels.isEmpty,
      allowedChannels.count <= maximumChannels
    else {
      throw AlfaRadioClientError.invalidChannelCount(allowedChannels.count)
    }
    var uniqueChannels = Set<UInt32>()
    for channel in allowedChannels {
      let encoded = UInt32(channel.number) | (UInt32(channel.band.rawValue) << 16)
      guard uniqueChannels.insert(encoded).inserted else {
        throw AlfaRadioClientError.duplicateChannel(channel)
      }
    }
    guard allowedChannels.contains(initialChannel) else {
      throw AlfaRadioClientError.initialChannelNotAllowed
    }
    let allowedChannelSet = Set(allowedChannels)
    if let disallowed = injectionChannels.first(
      where: { !allowedChannelSet.contains($0) }
    ) {
      throw AlfaRadioClientError.injectionChannelNotAllowed(disallowed)
    }

    var request = Data()
    request.appendLittleEndianRadio(UInt32(1))
    request.append(contentsOf: countryBytes)
    request.append(txAntennaMask)
    request.append(rxAntennaMask)
    request.append(contentsOf: macAddress)
    request.append(initialChannel.band.rawValue)
    request.append(0)
    request.appendLittleEndianRadio(initialChannel.number)
    request.appendLittleEndianRadio(UInt16(allowedChannels.count))
    request.append(contentsOf: repeatElement(UInt8(0), count: 4))
    for channel in allowedChannels {
      request.append(channel.band.rawValue)
      request.append(injectionChannels.contains(channel) ? 1 : 0)
      request.appendLittleEndianRadio(channel.number)
    }
    return request
  }
}

extension Data {
  fileprivate mutating func appendLittleEndianRadio<T: FixedWidthInteger>(_ value: T) {
    var littleEndian = value.littleEndian
    Swift.withUnsafeBytes(of: &littleEndian) { append(contentsOf: $0) }
  }
}

extension [UInt8] {
  fileprivate func readUInt16Radio(at offset: Int) -> UInt16 {
    UInt16(self[offset]) | (UInt16(self[offset + 1]) << 8)
  }

  fileprivate func readUInt32Radio(at offset: Int) -> UInt32 {
    UInt32(self[offset])
      | (UInt32(self[offset + 1]) << 8)
      | (UInt32(self[offset + 2]) << 16)
      | (UInt32(self[offset + 3]) << 24)
  }
}
