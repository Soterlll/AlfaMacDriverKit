import Foundation

private func network(
  ssid: Data,
  security: UInt8 = AlfaNetworkSecurity.wpa2Personal.rawValue,
  channel: AlfaRadioChannel = AlfaRadioChannel(number: 6, band: .band2GHz),
  bssid: [UInt8] = [0x00, 0x11, 0x22, 0x33, 0x44, 0x55],
  signalDbm: Int8 = -52,
  securityCapabilities: UInt16 = 0
) -> AlfaScanNetwork {
  AlfaScanNetwork(
    ssid: ssid,
    security: security,
    channel: channel,
    bssid: bssid,
    signalDbm: signalDbm,
    probeResponse: false,
    beaconInterval: 100,
    capabilityInformation: 0,
    securityCapabilities: securityCapabilities,
    lastSeenSequence: 1,
    observationCount: 1
  )
}

@main
private enum NetworkPresentationTests {
  static func main() {
    let observedAt = Date(timeIntervalSince1970: 1_700_000_000)
    let items = AlfaNetworkPresentation.makeItems(
      from: [
        network(
          ssid: Data("Guest".utf8),
          security: AlfaNetworkSecurity.open.rawValue,
          channel: AlfaRadioChannel(number: 11, band: .band2GHz),
          bssid: [0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB],
          signalDbm: -71
        ),
        network(
          ssid: Data(),
          security: AlfaNetworkSecurity.mixed.rawValue,
          channel: AlfaRadioChannel(number: 44, band: .band5GHz),
          signalDbm: -48,
          securityCapabilities: 1 << 3 | 1 << 5
        ),
        network(
          ssid: Data([0xFF, 0xFE]),
          security: 255,
          channel: AlfaRadioChannel(number: 5, band: .band6GHz),
          bssid: [0x10, 0x20, 0x30, 0x40, 0x50, 0x60],
          signalDbm: -59
        ),
      ],
      observedAt: observedAt
    )

    precondition(items.map(\.signalDbm) == [-48, -59, -71])
    precondition(items[0].ssid == "Hidden network")
    precondition(items[0].bssid == "00:11:22:33:44:55")
    precondition(items[1].ssid == "SSID 0xFFFE")
    precondition(items[1].security == .unknown)
    precondition(items[2].security == .open)
    precondition(items.allSatisfy { $0.observedAt == observedAt })
    precondition(items[0].isManagedStationChannel)
    precondition(items[0].supportsWPA2Personal)
    precondition(!items[1].isManagedStationChannel)
    precondition(items[2].isManagedStationChannel)

    let filtered = AlfaNetworkPresentation.filter(
      items,
      query: "30:40",
      band: .band6GHz
    )
    precondition(filtered.count == 1)
    precondition(filtered[0].channel == 5)

    let summary = AlfaNetworkPresentation.summary(for: items)
    precondition(summary.networkCount == 3)
    precondition(summary.securedCount == 2)
    precondition(summary.bandCount == 3)
    precondition(summary.strongestSignal == -48)

  }
}
