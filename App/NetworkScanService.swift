import CoreWLAN
import Foundation
import IOKit

struct AlfaRegulatoryProfile: Equatable, Sendable {
  let countryCode: String
  let channels: [AlfaRadioChannel]
  let initialChannel: AlfaRadioChannel
}

enum AlfaRegulatoryProfileProvider {
    private static let fallbackChannels: [AlfaRadioChannel] =
    (Array(1...13) + [
      36, 40, 44, 48, 52, 56, 60, 64,
      100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140,
      149, 153, 157, 161, 165,
    ])
    .map { (number: Int) -> AlfaRadioChannel in
      AlfaRadioChannel(number: UInt16(number), band: number > 14 ? .band5GHz : .band2GHz)
    }

  static func current() -> AlfaRegulatoryProfile {
    guard let interface = CWWiFiClient.shared().interface(),
      let supportedChannels = interface.supportedWLANChannels()
    else {
      return fallback()
    }

    let channels = Set(
      supportedChannels.compactMap { channel in
        guard (1...Int(UInt16.max)).contains(channel.channelNumber) else {
          return nil
        }
        let band: AlfaRadioBand
        switch channel.channelBand {
        case .band2GHz:
          band = .band2GHz
        case .band5GHz:
          band = .band5GHz
        case .band6GHz:
          band = .band6GHz
        default:
          return nil
        }
        return AlfaRadioChannel(
          number: UInt16(channel.channelNumber),
          band: band
        )
      }
    ).sorted(by: channelOrder)
    guard !channels.isEmpty else {
      return fallback()
    }

    let countryCode = normalizedCountryCode(interface.countryCode()) ?? "00"
    let preferred = AlfaRadioChannel(number: 6, band: .band2GHz)
    return AlfaRegulatoryProfile(
      countryCode: countryCode,
      channels: channels,
      initialChannel: channels.contains(preferred) ? preferred : channels[0]
    )
  }

  private static func fallback() -> AlfaRegulatoryProfile {
    AlfaRegulatoryProfile(
      countryCode: "00",
      channels: fallbackChannels,
      initialChannel: AlfaRadioChannel(number: 6, band: .band2GHz)
    )
  }

  private static func normalizedCountryCode(_ value: String?) -> String? {
    guard let value else {
      return nil
    }
    let normalized = value.uppercased()
    guard normalized.utf8.count == 2,
      normalized.utf8.allSatisfy({ $0 >= 65 && $0 <= 90 })
    else {
      return nil
    }
    return normalized
  }

  private static func channelOrder(
    _ left: AlfaRadioChannel,
    _ right: AlfaRadioChannel
  ) -> Bool {
    if left.band.rawValue != right.band.rawValue {
      return left.band.rawValue < right.band.rawValue
    }
    return left.number < right.number
  }
}

struct AlfaNetworkScanProgress: Equatable, Sendable {
  let completedChannels: Int
  let totalChannels: Int
  let currentChannel: AlfaRadioChannel
}

struct AlfaNetworkScanResult: Equatable, Sendable {
  let networks: [AlfaScanNetwork]
  let statistics: AlfaCaptureStatistics?
  let scannedChannels: [AlfaRadioChannel]
  let startedAt: Date
  let finishedAt: Date
}

enum AlfaNetworkScanServiceError: Error, Equatable, LocalizedError {
  case radioNotReady(AlfaRadioState)
  case noConfiguredChannels
  case bundledFirmwareMissing(String)

  var errorDescription: String? {
    switch self {
    case .radioNotReady(let state):
      "The radio is not ready for scanning. Current state: \(state.displayName)."
    case .noConfiguredChannels:
      "The radio has no configured channels to scan."
    case .bundledFirmwareMissing(let name):
      "The bundled firmware image is missing: \(name)."
    }
  }
}

extension AlfaRadioState {
  fileprivate var displayName: String {
    switch self {
    case .idle:
      "Idle"
    case .firmwareReady:
      "Firmware ready"
    case .radioInitializing:
      "Radio initializing"
    case .radioReady:
      "Radio ready"
    case .monitorEnabling:
      "Enabling monitor mode"
    case .monitorReady:
      "Monitor ready"
    case .recoveryRequired:
      "Recovery required"
    case .stationReady:
      "Station ready"
    }
  }
}

actor AlfaNetworkScanService {
  private static let defaultDwellNanoseconds: UInt64 = 240_000_000
  private static let stationAddress: [UInt8] = [0x02, 0x41, 0x4c, 0x46, 0x41, 0x35]

  private let transport: any AlfaFirmwareControlTransport
  private let dwellNanoseconds: UInt64
  private let firmwareImages: @Sendable () throws -> (romPatch: Data, wmRam: Data)
  private let regulatoryProfile: @Sendable () -> AlfaRegulatoryProfile

  init() {
    transport = IOKitFirmwareControlTransport()
    dwellNanoseconds = Self.defaultDwellNanoseconds
    firmwareImages = {
      try AlfaNetworkScanService.loadBundledFirmware()
    }
    regulatoryProfile = {
      AlfaRegulatoryProfileProvider.current()
    }
  }

  init(
    transport: any AlfaFirmwareControlTransport,
    dwellNanoseconds: UInt64,
    regulatoryProfile:
      @escaping @Sendable () -> AlfaRegulatoryProfile = {
        AlfaRegulatoryProfileProvider.current()
      }
  ) {
    self.transport = transport
    self.dwellNanoseconds = dwellNanoseconds
    firmwareImages = {
      try AlfaNetworkScanService.loadBundledFirmware()
    }
    self.regulatoryProfile = regulatoryProfile
  }

  init(
    transport: any AlfaFirmwareControlTransport,
    dwellNanoseconds: UInt64,
    regulatoryProfile:
      @escaping @Sendable () -> AlfaRegulatoryProfile = {
        AlfaRegulatoryProfileProvider.current()
      },
    firmwareImages:
      @escaping @Sendable () throws -> (
        romPatch: Data,
        wmRam: Data
      )
  ) {
    self.transport = transport
    self.dwellNanoseconds = dwellNanoseconds
    self.regulatoryProfile = regulatoryProfile
    self.firmwareImages = firmwareImages
  }

  func scan(
    progress: @escaping @Sendable (AlfaNetworkScanProgress) async -> Void
  ) async throws -> AlfaNetworkScanResult {
    let radio = AlfaRadioClient(transport: transport)
    let capture = AlfaCaptureClient(transport: transport)
    let initialStatus = try prepareRadioIfNeeded(radio)
    guard
      initialStatus.state == .radioReady
        || initialStatus.state == .monitorReady
    else {
      throw AlfaNetworkScanServiceError.radioNotReady(initialStatus.state)
    }

    let channels = try orderedUniqueChannels(
      radio.channelPermissions().map(\.channel)
    )
    guard !channels.isEmpty else {
      throw AlfaNetworkScanServiceError.noConfiguredChannels
    }

    let baseline = try capture.scanSnapshot()
    let startedAt = Date()
    var ownsMonitorMode = false

    do {
      if initialStatus.state == .radioReady {
        try radio.enableMonitor()
        ownsMonitorMode = true
      }

      for (index, channel) in channels.enumerated() {
        try Task.checkCancellation()
        try radio.setChannel(channel)
        await progress(
          AlfaNetworkScanProgress(
            completedChannels: index,
            totalChannels: channels.count,
            currentChannel: channel
          )
        )
        try await Task.sleep(nanoseconds: dwellNanoseconds)
      }

      let current = try capture.scanSnapshot()
      let networks = AlfaScanCycleFilter.freshResults(
        baseline: baseline,
        current: current,
        requestedChannels: Set(channels)
      )
      let statistics = try? capture.statistics()
      try restoreRadio(
        radio,
        originalChannel: initialStatus.channel,
        ownsMonitorMode: ownsMonitorMode
      )
      await progress(
        AlfaNetworkScanProgress(
          completedChannels: channels.count,
          totalChannels: channels.count,
          currentChannel: initialStatus.channel
        )
      )
      return AlfaNetworkScanResult(
        networks: networks,
        statistics: statistics,
        scannedChannels: channels,
        startedAt: startedAt,
        finishedAt: Date()
      )
    } catch {
      try? restoreRadio(
        radio,
        originalChannel: initialStatus.channel,
        ownsMonitorMode: ownsMonitorMode
      )
      throw error
    }
  }

  private func prepareRadioIfNeeded(
    _ radio: AlfaRadioClient
  ) throws -> AlfaRadioStatus {
    var status = try radio.status()

    if status.state == .idle {
      let firmware = AlfaFirmwareClient(transport: transport)
      let firmwareStatus = try firmware.status()
      if firmwareStatus.state != .initialized {
        do {
          try firmware.adoptRunningFirmware()
        } catch IOKitFirmwareControlTransportError.requestFailed(let result)
          where result == kIOReturnNotPermitted
        {
          let images = try firmwareImages()
          try firmware.load(
            romPatch: images.romPatch,
            wmRam: images.wmRam
          )
        }
      }

      // The radio controller remains idle after firmware staging completes.
      // Its initialize selector promotes idle to firmwareReady internally, so
      // waiting for a separate firmwareReady status here would leave scans
      // permanently blocked after reconnecting the adapter.
      try initializeRadio(radio)
      status = try radio.status()
    } else if status.state == .firmwareReady {
      try initializeRadio(radio)
      status = try radio.status()
    }

    return status
  }

  private func initializeRadio(_ radio: AlfaRadioClient) throws {
    let profile = regulatoryProfile()
    try radio.initialize(
      macAddress: Self.stationAddress,
      countryCode: profile.countryCode,
      allowedChannels: profile.channels,
      initialChannel: profile.initialChannel
    )
  }

  private static func loadBundledFirmware() throws -> (
    romPatch: Data,
    wmRam: Data
  ) {
    let patchName = "WIFI_MT7961_patch_mcu_1_2_hdr"
    let ramName = "WIFI_RAM_CODE_MT7961_1"
    guard
      let patchURL = Bundle.main.url(
        forResource: patchName,
        withExtension: "bin"
      )
    else {
      throw AlfaNetworkScanServiceError.bundledFirmwareMissing(
        "\(patchName).bin"
      )
    }
    guard
      let ramURL = Bundle.main.url(
        forResource: ramName,
        withExtension: "bin"
      )
    else {
      throw AlfaNetworkScanServiceError.bundledFirmwareMissing(
        "\(ramName).bin"
      )
    }
    return (
      romPatch: try Data(contentsOf: patchURL, options: .mappedIfSafe),
      wmRam: try Data(contentsOf: ramURL, options: .mappedIfSafe)
    )
  }

  private func restoreRadio(
    _ radio: AlfaRadioClient,
    originalChannel: AlfaRadioChannel,
    ownsMonitorMode: Bool
  ) throws {
    try radio.setChannel(originalChannel)
    if ownsMonitorMode {
      try radio.disableMonitor()
    }
  }

  private func orderedUniqueChannels(
    _ channels: [AlfaRadioChannel]
  ) throws -> [AlfaRadioChannel] {
    Array(Set(channels)).sorted { left, right in
      if left.band.rawValue != right.band.rawValue {
        return left.band.rawValue < right.band.rawValue
      }
      return left.number < right.number
    }
  }
}
