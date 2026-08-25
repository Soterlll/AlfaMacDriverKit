import Foundation

struct DiagnosticPresentation: Equatable {
  let summary: String
  let details: String
  let requiresAttention: Bool
}

enum DiagnosticSnapshotPresenter {
  static func present(_ snapshot: DiagnosticSnapshot) -> DiagnosticPresentation {
    let readiness = readinessName(snapshot.readiness)
    let flags = flagNames(snapshot.flags)
    let details = [
      "Chip ID: \(hex(snapshot.chipIdentifier))",
      "Hardware revision: \(hex(snapshot.hardwareRevision))",
      "DMA global: \(hex(snapshot.dmaGlobalConfiguration))",
      "DMA host: \(hex(snapshot.dmaHostConfiguration))",
      "UDMA wireless: \(hex(snapshot.udmaWirelessConfiguration))",
      "DMA dummy: \(hex(snapshot.dmaDummyControl))",
      "Flags: \(flags.isEmpty ? "none" : flags.joined(separator: ", "))",
    ].joined(separator: "\n")

    return DiagnosticPresentation(
      summary: "Hardware state: \(readiness)",
      details: details,
      requiresAttention: snapshot.readiness == .invalid
        || snapshot.flags.contains(.txDmaBusy)
        || snapshot.flags.contains(.rxDmaBusy)
        || snapshot.flags.contains(.reinitializationRequested)
    )
  }

  static func readinessName(_ readiness: DiagnosticReadiness) -> String {
    switch readiness {
    case .invalid: "invalid"
    case .quiescent: "quiescent"
    case .active: "active"
    case .partiallyConfigured: "partially configured"
    case .configured: "configured"
    }
  }

  static func flagNames(_ flags: DiagnosticFlags) -> [String] {
    let knownFlags: [(DiagnosticFlags, String)] = [
      (.chipIdentifierValid, "chip-valid"),
      (.hardwareRevisionValid, "revision-valid"),
      (.registerValuesValid, "registers-valid"),
      (.txDmaEnabled, "tx-enabled"),
      (.rxDmaEnabled, "rx-enabled"),
      (.txDmaBusy, "tx-busy"),
      (.rxDmaBusy, "rx-busy"),
      (.eventRouteEnabled, "event-route"),
      (.udmaTxEnabled, "udma-tx"),
      (.udmaRxEnabled, "udma-rx"),
      (.reinitializationRequested, "reinit-requested"),
      (.safeForDmaConfiguration, "dma-config-safe"),
    ]
    return knownFlags.compactMap { flag, name in
      flags.contains(flag) ? name : nil
    }
  }

  static func hex(_ value: UInt32) -> String {
    String(format: "0x%08X", value)
  }
}
