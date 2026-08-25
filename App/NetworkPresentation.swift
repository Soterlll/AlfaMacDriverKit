import Foundation

enum AlfaNetworkSecurity: UInt8, Sendable {
  case open = 0
  case wep = 1
  case wpaPersonal = 2
  case wpaEnterprise = 3
  case wpa2Personal = 4
  case wpa2Enterprise = 5
  case wpa3Personal = 6
  case wpa3Enterprise = 7
  case owe = 8
  case mixed = 9
  case unknown = 10

  var displayName: String {
    switch self {
    case .open:
      "Open"
    case .wep:
      "WEP"
    case .wpaPersonal:
      "WPA Personal"
    case .wpaEnterprise:
      "WPA Enterprise"
    case .wpa2Personal:
      "WPA2 Personal"
    case .wpa2Enterprise:
      "WPA2 Enterprise"
    case .wpa3Personal:
      "WPA3 Personal"
    case .wpa3Enterprise:
      "WPA3 Enterprise"
    case .owe:
      "Enhanced Open"
    case .mixed:
      "Mixed Security"
    case .unknown:
      "Unknown"
    }
  }

  var isSecured: Bool {
    self != .open
  }
}

enum AlfaNetworkBandFilter: String, CaseIterable, Identifiable, Sendable {
  case all
  case band2GHz
  case band5GHz
  case band6GHz

  var id: Self { self }

  var displayName: String {
    switch self {
    case .all:
      "All bands"
    case .band2GHz:
      "2.4 GHz"
    case .band5GHz:
      "5 GHz"
    case .band6GHz:
      "6 GHz"
    }
  }

  func contains(_ band: AlfaRadioBand) -> Bool {
    switch self {
    case .all:
      true
    case .band2GHz:
      band == .band2GHz
    case .band5GHz:
      band == .band5GHz
    case .band6GHz:
      band == .band6GHz
    }
  }
}

struct AlfaNetworkDisplayItem: Identifiable, Equatable, Sendable {
  let id: String
  let ssid: String
  let bssid: String
  let ssidBytes: Data
  let bssidBytes: [UInt8]
  let security: AlfaNetworkSecurity
  let securityCapabilities: UInt16
  let channel: UInt16
  let band: AlfaRadioBand
  let signalDbm: Int8
  let observationCount: UInt64
  let probeResponse: Bool
  let beaconInterval: UInt16
  let observedAt: Date

  var securityName: String {
    security.displayName
  }

  var bandName: String {
    switch band {
    case .band2GHz:
      "2.4 GHz"
    case .band5GHz:
      "5 GHz"
    case .band6GHz:
      "6 GHz"
    }
  }

  var channelName: String {
    "\(bandName) · \(channel)"
  }

  var signalName: String {
    "\(signalDbm) dBm"
  }

  var signalQualityName: String {
    switch signalDbm {
    case -50...Int8.max:
      "Excellent"
    case -60 ..< -50:
      "Good"
    case -70 ..< -60:
      "Fair"
    default:
      "Weak"
    }
  }

  var signalLevel: Int {
    switch signalDbm {
    case -50...Int8.max:
      4
    case -60 ..< -50:
      3
    case -70 ..< -60:
      2
    default:
      1
    }
  }

  var isHidden: Bool {
    ssid == "Hidden network"
  }

  var searchableText: String {
    "\(ssid) \(bssid) \(securityName) \(bandName) \(channel)"
      .localizedLowercase
  }
}

extension AlfaNetworkDisplayItem {
  var supportsWPA2Personal: Bool {
    let rsnPersonalCapability = UInt16(1 << 3)
    return security == .wpa2Personal
      || (security == .mixed
        && (securityCapabilities & rsnPersonalCapability) != 0)
  }

  var isManagedStationChannel: Bool {
    switch band {
    case .band2GHz:
      (1...14).contains(channel)
    case .band5GHz:
      [
        36, 40, 44, 48,
        52, 56, 60, 64,
        100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140,
        144, 149, 153, 157, 161, 165, 169, 173, 177,
      ].contains(channel)
    case .band6GHz:
      false
    }
  }
}

struct AlfaNetworkSummary: Equatable, Sendable {
  let networkCount: Int
  let securedCount: Int
  let bandCount: Int
  let strongestSignal: Int8?
}

enum AlfaNetworkPresentation {
  static func makeItems(
    from networks: [AlfaScanNetwork],
    observedAt: Date = Date()
  ) -> [AlfaNetworkDisplayItem] {
    networks
      .map { network in
        let bssid = network.bssid
          .map { String(format: "%02X", $0) }
          .joined(separator: ":")
        return AlfaNetworkDisplayItem(
          id: bssid,
          ssid: displaySsid(network.ssid),
          bssid: bssid,
          ssidBytes: network.ssid,
          bssidBytes: network.bssid,
          security: AlfaNetworkSecurity(rawValue: network.security) ?? .unknown,
          securityCapabilities: network.securityCapabilities,
          channel: network.channel.number,
          band: network.channel.band,
          signalDbm: network.signalDbm,
          observationCount: network.observationCount,
          probeResponse: network.probeResponse,
          beaconInterval: network.beaconInterval,
          observedAt: observedAt
        )
      }
      .sorted {
        if $0.signalDbm != $1.signalDbm {
          return $0.signalDbm > $1.signalDbm
        }
        let nameOrder = $0.ssid.localizedCaseInsensitiveCompare($1.ssid)
        if nameOrder != .orderedSame {
          return nameOrder == .orderedAscending
        }
        return $0.bssid < $1.bssid
      }
  }

  static func filter(
    _ items: [AlfaNetworkDisplayItem],
    query: String,
    band: AlfaNetworkBandFilter
  ) -> [AlfaNetworkDisplayItem] {
    let normalizedQuery =
      query
      .trimmingCharacters(in: .whitespacesAndNewlines)
      .localizedLowercase
    return items.filter { item in
      band.contains(item.band)
        && (normalizedQuery.isEmpty
          || item.searchableText.localizedStandardContains(normalizedQuery))
    }
  }

  static func summary(
    for items: [AlfaNetworkDisplayItem]
  ) -> AlfaNetworkSummary {
    AlfaNetworkSummary(
      networkCount: items.count,
      securedCount: items.count(where: { $0.security.isSecured }),
      bandCount: Set(items.map(\.band)).count,
      strongestSignal: items.map(\.signalDbm).max()
    )
  }

  private static func displaySsid(_ data: Data) -> String {
    guard !data.isEmpty else {
      return "Hidden network"
    }
    if let decoded = String(data: data, encoding: .utf8) {
      let sanitized = decoded.unicodeScalars.map { scalar -> String in
        CharacterSet.controlCharacters.contains(scalar)
          ? "\u{FFFD}"
          : String(scalar)
      }.joined()
      if !sanitized.isEmpty {
        return sanitized
      }
    }
    return "SSID 0x" + data.map { String(format: "%02X", $0) }.joined()
  }
}
