import Foundation

@main
private enum DiagnosticSnapshotPresenterTests {
  static func main() {
    let safeSnapshot = DiagnosticSnapshot(
      chipIdentifier: 0x7921,
      hardwareRevision: 0x10,
      dmaGlobalConfiguration: 0,
      dmaHostConfiguration: 0,
      udmaWirelessConfiguration: 0,
      dmaDummyControl: 0,
      readiness: .quiescent,
      flags: [.chipIdentifierValid, .safeForDmaConfiguration]
    )
    let safePresentation = DiagnosticSnapshotPresenter.present(safeSnapshot)
    precondition(safePresentation.summary == "Hardware state: quiescent")
    precondition(safePresentation.details.contains("Chip ID: 0x00007921"))
    precondition(safePresentation.details.contains("chip-valid"))
    precondition(safePresentation.details.contains("dma-config-safe"))
    precondition(!safePresentation.requiresAttention)

    let busySnapshot = DiagnosticSnapshot(
      chipIdentifier: 0x7961,
      hardwareRevision: 0,
      dmaGlobalConfiguration: 0,
      dmaHostConfiguration: 0,
      udmaWirelessConfiguration: 0,
      dmaDummyControl: 2,
      readiness: .active,
      flags: [.txDmaBusy, .reinitializationRequested]
    )
    let busyPresentation = DiagnosticSnapshotPresenter.present(busySnapshot)
    precondition(busyPresentation.summary == "Hardware state: active")
    precondition(busyPresentation.details.contains("tx-busy"))
    precondition(busyPresentation.details.contains("reinit-requested"))
    precondition(busyPresentation.requiresAttention)

    let invalidSnapshot = DiagnosticSnapshot(
      chipIdentifier: 0,
      hardwareRevision: 0,
      dmaGlobalConfiguration: 0,
      dmaHostConfiguration: 0,
      udmaWirelessConfiguration: 0,
      dmaDummyControl: 0,
      readiness: .invalid,
      flags: []
    )
    let invalidPresentation = DiagnosticSnapshotPresenter.present(invalidSnapshot)
    precondition(invalidPresentation.details.contains("Flags: none"))
    precondition(invalidPresentation.requiresAttention)
  }
}
