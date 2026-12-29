import AppKit
import Combine
import Foundation
@preconcurrency import SystemExtensions

enum AlfaStatusTone: Equatable, Sendable {
  case neutral
  case positive
  case warning
  case negative
}

struct AlfaStatusMessage: Equatable, Sendable {
  let title: String
  let detail: String
  let tone: AlfaStatusTone
}

@MainActor
final class AlfaApplicationModel: NSObject, ObservableObject,
  @preconcurrency OSSystemExtensionRequestDelegate
{
  let bluetooth = AlfaBluetoothModel()
  private enum PendingExtensionOperation: Equatable {
    case install
    case uninstall
  }

  private static let driverIdentifier =
    "com.MohallabKanan.AlfaMacDriver.AlfaUsbDriver"

  @Published private(set) var networks: [AlfaNetworkDisplayItem] = []
  @Published var searchText = ""
  @Published var bandFilter: AlfaNetworkBandFilter = .all
  @Published var selectedNetworkID: AlfaNetworkDisplayItem.ID?
  @Published private(set) var isScanning = false
  @Published private(set) var scanStatus =
    "Ready to scan the channels configured in the driver."
  @Published private(set) var scanError: String?
  @Published private(set) var lastScanDate: Date?
  @Published private(set) var connectionState: AlfaConnectionState = .idle
  @Published var isConnectionSheetPresented = false
  @Published var connectionPassword = ""
  @Published var rememberConnectionCredential = true
  @Published private(set) var connectionMessage =
    "Select a supported WPA2 Personal network to continue."
  @Published private(set) var connectionDiagnostics: [AlfaConnectionDiagnosticEvent] = []
  @Published private(set) var isManagedConnectionAvailable = false
  @Published private(set) var extensionStatus = AlfaStatusMessage(
    title: "Driver not checked",
    detail: "Install and initialize the DriverKit extension before scanning.",
    tone: .neutral
  )
  @Published private(set) var diagnosticMessage =
    "Read-only diagnostics are available only in enabled development builds."
  @Published private(set) var isExtensionRequestPending = false

  private let scanService = AlfaNetworkScanService()
  private let credentialStore = NetworkCredentialStore()
  private let managedConnectionService = AlfaManagedConnectionService()
  private var scanTask: Task<Void, Never>?
  private var connectionTask: Task<Void, Never>?
  private var connectionMonitorTask: Task<Void, Never>?
  private var autoConnectTask: Task<Void, Never>?
  private static let recentNetworksKey = "AlfaRecentNetworks"
  private var pendingExtensionOperation: PendingExtensionOperation?
  private static let connectionDiagnosticCapacity = 256

  var filteredNetworks: [AlfaNetworkDisplayItem] {
    AlfaNetworkPresentation.filter(
      networks,
      query: searchText,
      band: bandFilter
    )
  }

  var summary: AlfaNetworkSummary {
    AlfaNetworkPresentation.summary(for: networks)
  }

  var selectedNetwork: AlfaNetworkDisplayItem? {
    guard let selectedNetworkID else {
      return nil
    }
    return networks.first(where: { $0.id == selectedNetworkID })
  }

  var canReadDiagnostics: Bool {
    DiagnosticFeatureGate.enabled
  }

  var canPresentConnectionSheet: Bool {
    guard let network = selectedNetwork else {
      return false
    }
    return !isScanning && !network.isHidden
  }

  var canSubmitConnection: Bool {
    guard let network = selectedNetwork else {
      return false
    }
    return isManagedConnectionAvailable
      && network.supportsWPA2Personal
      && network.isManagedStationChannel
      && (8...63).contains(connectionPassword.utf8.count)
      && connectionTask == nil
      && connectionState != .connected
  }

  var isConnecting: Bool {
    connectionTask != nil
  }

  func startNetworkDiscovery() {
    guard !isScanning, connectionTask == nil else {
      return
    }

    do {
      let status = try managedConnectionService.connectionStatus()
      switch status.connectionState {
      case .connected:
        connectionState = .connected
        connectionMessage =
          "The managed station interface is already connected."
        extensionStatus = AlfaStatusMessage(
          title: "Connected",
          detail: "The existing managed station connection remains active.",
          tone: .positive
        )
        startConnectionMonitor(networkName: "The current network")
        return
      case .selectingNetwork, .authenticating, .associating,
        .performingWPA2Handshake:
        connectionState = status.connectionState
        connectionMessage = Self.connectionMessage(
          for: status.connectionState
        )
        extensionStatus = AlfaStatusMessage(
          title: "Connection in progress",
          detail: "The existing station operation must finish before scanning.",
          tone: .neutral
        )
        return
      default:
        break
      }
    } catch {
      // The scan path reports the actionable driver or activation error.
    }

    refreshNetworks()
  }

  func refreshNetworks() {
    guard !isScanning, connectionTask == nil, connectionState != .connected else {
      return
    }

    isScanning = true
    networks = []
    selectedNetworkID = nil
    connectionState = .scanning
    scanError = nil
    scanStatus = "Preparing a passive scan…"
    extensionStatus = AlfaStatusMessage(
      title: "Scanning",
      detail: "The driver is visiting configured channels and preserving its prior state.",
      tone: .neutral
    )

    scanTask = Task { [weak self, scanService] in
      guard let self else {
        return
      }

      do {
        let result = try await scanService.scan { [weak self] progress in
          await MainActor.run {
            self?.updateScanProgress(progress)
          }
        }
        guard !Task.isCancelled else {
          return
        }

        let displayItems = AlfaNetworkPresentation.makeItems(
          from: result.networks,
          observedAt: result.finishedAt
        )
        networks = displayItems
        lastScanDate = result.finishedAt
        isScanning = false
        connectionState = .idle
        scanTask = nil
        if selectedNetworkID == nil
          || !displayItems.contains(where: {
            $0.id == selectedNetworkID
          })
        {
          selectedNetworkID = displayItems.first?.id
        }

        let channelCount = result.scannedChannels.count
        scanStatus =
          "Found \(displayItems.count) network\(displayItems.count == 1 ? "" : "s") across \(channelCount) configured channel\(channelCount == 1 ? "" : "s")."
        extensionStatus = AlfaStatusMessage(
          title: "Driver ready",
          detail: "Passive scanning completed on wlan1 without changing the saved radio state.",
          tone: .positive
        )
      } catch is CancellationError {
        isScanning = false
        connectionState = .idle
        scanTask = nil
        scanStatus = "The scan was cancelled."
        extensionStatus = AlfaStatusMessage(
          title: "Scan cancelled",
          detail: "The driver restoration path was requested before returning to idle.",
          tone: .warning
        )
      } catch {
        isScanning = false
        connectionState = .failed
        scanTask = nil
        let message = Self.message(for: error)
        scanError = message
        scanStatus = message
        extensionStatus = AlfaStatusMessage(
          title: "Scanner unavailable",
          detail: message,
          tone: .negative
        )
      }
    }
  }

  func cancelScan() {
    scanTask?.cancel()
  }

  func copySelectedBssid() {
    guard let selectedNetwork else {
      return
    }
    let pasteboard = NSPasteboard.general
    pasteboard.clearContents()
    pasteboard.setString(selectedNetwork.bssid, forType: .string)
    scanStatus = "Copied \(selectedNetwork.bssid) to the clipboard."
  }

  func presentConnectionSheet() {
    guard let network = selectedNetwork, canPresentConnectionSheet else {
      return
    }
    if connectionState == .failed || connectionState == .recoveryRequired {
      connectionState = .idle
    }
    connectionPassword = ""
    rememberConnectionCredential = true
    isManagedConnectionAvailable = false

    if !network.supportsWPA2Personal {
      connectionMessage =
        "This build supports WPA2 Personal and the WPA2 path of WPA2/WPA3 transition networks."
    } else if !network.isManagedStationChannel {
      connectionMessage =
        "Managed connection supports the configured 2.4 GHz and 5 GHz channel plan."
    } else {
      do {
        let snapshot = try AlfaStationClient(
          transport: IOKitFirmwareControlTransport()
        ).capabilities()
        isManagedConnectionAvailable = snapshot.supportsManagedConnection
        connectionMessage =
          snapshot.supportsManagedConnection
          ? "Enter the network password. Credentials are handled in memory and may be saved in Keychain."
          : "The installed driver reports managed connection as unavailable. Scanning remains fully usable."
        if snapshot.supportsManagedConnection,
          var stored = try credentialStore.load(
            networkIdentifier: network.id
          )
        {
          if let password = String(data: stored, encoding: .utf8) {
            connectionPassword = password
          }
          stored.resetBytes(in: stored.startIndex..<stored.endIndex)
        }
      } catch {
        connectionMessage =
          "The driver capability check failed: \(Self.message(for: error))"
      }
    }
    isConnectionSheetPresented = true
  }

  func dismissConnectionSheet() {
    guard connectionTask == nil else {
      return
    }
    clearConnectionPassword()
    isConnectionSheetPresented = false
  }

  func submitConnection() {
    guard let network = selectedNetwork, canSubmitConnection else {
      return
    }

    connectionState = .selectingNetwork
    connectionMessage = "Preparing a protected station connection…"
    connectionDiagnostics.removeAll(keepingCapacity: true)

    var credential = Data(connectionPassword.utf8)
    let shouldRememberCredential = rememberConnectionCredential
    clearConnectionPassword()

    connectionTask = Task { [weak self, managedConnectionService] in
      guard let self else {
        credential.resetBytes(in: credential.startIndex..<credential.endIndex)
        return
      }
      defer {
        credential.resetBytes(in: credential.startIndex..<credential.endIndex)
        connectionTask = nil
      }
      do {
        try await managedConnectionService.connect(
          network: network,
          credential: credential,
          diagnosticEvent: { [weak self] event in
            self?.appendConnectionDiagnostic(event)
          },
          stateChanged: { [weak self] state in
            guard let self else {
              return
            }
            connectionState = state
            connectionMessage = Self.connectionMessage(for: state)
            if state == .failed || state == .recoveryRequired {
              extensionStatus = AlfaStatusMessage(
                title: "Connection ended",
                detail: "The managed station link ended and the driver completed cleanup.",
                tone: .negative
              )
            }
          }
        )
        if shouldRememberCredential {
          do {
            try credentialStore.save(
              credential,
              networkIdentifier: network.id
            )
            connectionMessage =
              "Connected securely. macOS now uses the AlfaMacDriver Ethernet interface for network traffic."
          } catch {
            connectionMessage =
              "Connected securely, but the credential could not be saved in Keychain: \(Self.message(for: error))"
          }
        } else {
          connectionMessage =
            "Connected securely. macOS now uses the AlfaMacDriver Ethernet interface for network traffic."
        }
        if shouldRememberCredential {
          rememberNetwork(network)
        }
        extensionStatus = AlfaStatusMessage(
          title: "Connected",
          detail: "\(network.ssid) is active through the managed station interface.",
          tone: .positive
        )
        isConnectionSheetPresented = false
        startConnectionMonitor(networkName: network.ssid)
      } catch is CancellationError {
        connectionState = .idle
        connectionMessage = "The connection request was cancelled."
      } catch {
        connectionState = .failed
        connectionMessage =
          "Connection failed: \(Self.message(for: error))"
        extensionStatus = AlfaStatusMessage(
          title: "Connection failed",
          detail: Self.message(for: error),
          tone: .negative
        )
      }
    }
  }

  func disconnectNetwork() {
    autoConnectTask?.cancel()
    connectionMonitorTask?.cancel()
    connectionMonitorTask = nil
    connectionTask?.cancel()
    connectionTask = nil
    do {
      try managedConnectionService.disconnect()
      connectionState = .idle
      connectionMessage = "Disconnected from the network."
      isConnectionSheetPresented = false
      extensionStatus = AlfaStatusMessage(
        title: "Driver ready",
        detail: "The station connection is idle.",
        tone: .positive
      )
    } catch {
      connectionState = .recoveryRequired
      connectionMessage =
        "Disconnect failed: \(Self.message(for: error))"
    }
  }

  func forgetSelectedCredential() {
    guard let network = selectedNetwork else {
      return
    }
    do {
      try credentialStore.delete(networkIdentifier: network.id)
      clearConnectionPassword()
      connectionMessage = "The saved credential was removed from Keychain."
    } catch {
      connectionMessage =
        "The saved credential could not be removed: \(Self.message(for: error))"
    }
  }

  func copyConnectionDiagnostics() {
    guard !connectionDiagnostics.isEmpty else {
      return
    }
    let header = [
      "AlfaMacDriver connection diagnostics",
      "generatedAt=\(Date().ISO8601Format())",
      "eventCount=\(connectionDiagnostics.count)",
      "sensitiveValuesLogged=false",
    ]
    let report = (header + connectionDiagnostics.map(\.formattedLine))
      .joined(separator: "\n")
    let pasteboard = NSPasteboard.general
    pasteboard.clearContents()
    pasteboard.setString(report, forType: .string)
    connectionMessage = "Copied the sanitized connection diagnostics."
  }

  func installDriver() {
    submitExtensionRequest(.install)
  }

  func removeDriver() {
    submitExtensionRequest(.uninstall)
  }

  func readDiagnostics() {
    guard DiagnosticFeatureGate.enabled else {
      diagnosticMessage = "Diagnostics are disabled in this build."
      return
    }

    diagnosticMessage = "Reading diagnostic snapshot…"
    do {
      let snapshot = try DiagnosticClient(transport: IOKitDiagnosticTransport())
        .collectSnapshot()
      let presentation = DiagnosticSnapshotPresenter.present(snapshot)
      diagnosticMessage = "\(presentation.summary)\n\(presentation.details)"
    } catch {
      diagnosticMessage = "Diagnostic request failed: \(Self.message(for: error))"
    }
  }

  func canTerminateApplication() -> Bool {
    guard !isScanning else {
      scanStatus = "Cancel the active scan and wait for radio restoration before quitting."
      extensionStatus = AlfaStatusMessage(
        title: "Scan in progress",
        detail:
          "Cancel the scan before quitting so AlfaMacDriver can restore the saved radio state.",
        tone: .warning
      )
      return false
    }

    guard !isExtensionRequestPending else {
      extensionStatus = AlfaStatusMessage(
        title: "Request in progress",
        detail: "Keep AlfaMacDriver open until macOS completes the system extension request.",
        tone: .warning
      )
      return false
    }
    guard connectionTask == nil else {
      connectionMessage =
        "Cancel or complete the active connection request before quitting."
      isConnectionSheetPresented = true
      return false
    }
    return bluetooth.canTerminateApplication()
  }

  func request(
    _ request: OSSystemExtensionRequest,
    actionForReplacingExtension existing: OSSystemExtensionProperties,
    withExtension ext: OSSystemExtensionProperties
  ) -> OSSystemExtensionRequest.ReplacementAction {
    .replace
  }

  func requestNeedsUserApproval(_ request: OSSystemExtensionRequest) {
    isExtensionRequestPending = true
    extensionStatus = AlfaStatusMessage(
      title: "Approval required",
      detail: "Approve the system extension in System Settings, then return to AlfaMacDriver.",
      tone: .warning
    )
  }

  func request(
    _ request: OSSystemExtensionRequest,
    didFinishWithResult result: OSSystemExtensionRequest.Result
  ) {
    let operation = pendingExtensionOperation
    pendingExtensionOperation = nil
    isExtensionRequestPending = false

    switch result {
    case .completed:
      extensionStatus = AlfaStatusMessage(
        title: operation == .install ? "Driver installed" : "Driver removed",
        detail: "macOS completed the system extension request.",
        tone: .positive
      )
      if operation == .install {
        startNetworkDiscovery()
      }
    case .willCompleteAfterReboot:
      extensionStatus = AlfaStatusMessage(
        title: "Restart required",
        detail: "macOS accepted the system extension request and will finish it after restart.",
        tone: .warning
      )
    @unknown default:
      extensionStatus = AlfaStatusMessage(
        title: "Request completed",
        detail: "macOS returned an unrecognized completion result.",
        tone: .neutral
      )
    }
  }

  func request(_ request: OSSystemExtensionRequest, didFailWithError error: Error) {
    pendingExtensionOperation = nil
    isExtensionRequestPending = false
    extensionStatus = AlfaStatusMessage(
      title: "Request failed",
      detail: error.localizedDescription,
      tone: .negative
    )
  }

  private func submitExtensionRequest(_ operation: PendingExtensionOperation) {
    guard pendingExtensionOperation == nil else {
      return
    }

    pendingExtensionOperation = operation
    isExtensionRequestPending = true
    extensionStatus = AlfaStatusMessage(
      title: operation == .install ? "Installing driver" : "Removing driver",
      detail: "Submitting the system extension request to macOS…",
      tone: .neutral
    )

    let request: OSSystemExtensionRequest
    switch operation {
    case .install:
      request = OSSystemExtensionRequest.activationRequest(
        forExtensionWithIdentifier: Self.driverIdentifier,
        queue: .main
      )
    case .uninstall:
      request = OSSystemExtensionRequest.deactivationRequest(
        forExtensionWithIdentifier: Self.driverIdentifier,
        queue: .main
      )
    }
    request.delegate = self
    OSSystemExtensionManager.shared.submitRequest(request)
  }

  private func updateScanProgress(_ progress: AlfaNetworkScanProgress) {
    let band: String
    switch progress.currentChannel.band {
    case .band2GHz:
      band = "2.4 GHz"
    case .band5GHz:
      band = "5 GHz"
    case .band6GHz:
      band = "6 GHz"
    }
    scanStatus =
      "Scanning \(progress.completedChannels + 1) of \(progress.totalChannels): \(band) channel \(progress.currentChannel.number)."
  }

  private func clearConnectionPassword() {
    connectionPassword.removeAll(keepingCapacity: false)
  }

  private func appendConnectionDiagnostic(
    _ event: AlfaConnectionDiagnosticEvent
  ) {
    connectionDiagnostics.append(event)
    if connectionDiagnostics.count > Self.connectionDiagnosticCapacity {
      connectionDiagnostics.removeFirst(
        connectionDiagnostics.count - Self.connectionDiagnosticCapacity
      )
    }
  }

  private func startConnectionMonitor(networkName: String) {
    connectionMonitorTask?.cancel()
    connectionMonitorTask = Task { [weak self, managedConnectionService] in
      guard let self else {
        return
      }
      while !Task.isCancelled {
        do {
          try await Task.sleep(for: .seconds(1))
          let status = try managedConnectionService.connectionStatus()
          guard status.connectionState != .connected else {
            continue
          }
          connectionState = status.connectionState
          connectionMessage =
            status.connectionState == .idle
            ? "The station link disconnected."
            : "The station link ended and the driver completed cleanup."
          extensionStatus = AlfaStatusMessage(
            title: "Connection ended",
            detail: "\(networkName) is no longer active through the managed station interface.",
            tone: status.connectionState == .idle ? .warning : .negative
          )
          connectionMonitorTask = nil
          startAutoConnect()
          return
        } catch is CancellationError {
          return
        } catch {
          connectionState = .recoveryRequired
          connectionMessage =
            "Connection monitoring failed: \(Self.message(for: error))"
          extensionStatus = AlfaStatusMessage(
            title: "Connection status unavailable",
            detail: Self.message(for: error),
            tone: .negative
          )
          connectionMonitorTask = nil
          return
        }
      }
    }
  }

  private static func connectionMessage(
    for state: AlfaConnectionState
  ) -> String {
    switch state {
    case .selectingNetwork:
      "Selecting the access point and channel…"
    case .authenticating:
      "Authenticating with the access point…"
    case .associating:
      "Associating with the network…"
    case .performingWPA2Handshake:
      "Completing the protected WPA2 four-way handshake…"
    case .connected:
      "The protected station link is connected."
    default:
      "Preparing the managed station connection…"
    }
  }

  private static func message(for error: Error) -> String {
    if let scanError = error as? AlfaNetworkScanServiceError {
      return scanError.localizedDescription
    }
    if let transportError = error as? IOKitFirmwareControlTransportError {
      switch transportError {
      case .serviceNotFound:
        return "The DriverKit service was not found. Install and activate the driver first."
      case .openFailed(let result):
        return String(
          format: "The driver could not be opened (0x%08X).",
          UInt32(bitPattern: result)
        )
      case .requestFailed(let result):
        return String(
          format: "The driver rejected the request (0x%08X).",
          UInt32(bitPattern: result)
        )
      case .invalidOutputSize:
        return "The driver returned an invalid response size."
      }
    }
    return error.localizedDescription.isEmpty
      ? String(describing: error)
      : error.localizedDescription
  }
}

extension AlfaApplicationModel {
  // Tries the most recently used networks that have a saved password.
  func startAutoConnect(attempts: Int = 12) {
    autoConnectTask?.cancel()
    autoConnectTask = Task { [weak self] in
      for _ in 0..<attempts {
        try? await Task.sleep(for: .seconds(5))
        guard let self, !Task.isCancelled, connectionState != .connected else {
          return
        }
        await autoConnectOnce()
      }
    }
  }

  private func rememberNetwork(_ network: AlfaNetworkDisplayItem) {
    var recent = UserDefaults.standard.stringArray(forKey: Self.recentNetworksKey) ?? []
    recent.removeAll { $0.hasSuffix("\n" + network.ssid) }
    recent.insert(network.id + "\n" + network.ssid, at: 0)
    UserDefaults.standard.set(Array(recent.prefix(10)), forKey: Self.recentNetworksKey)
  }

  private func autoConnectOnce() async {
    let recent = UserDefaults.standard.stringArray(forKey: Self.recentNetworksKey) ?? []
    guard !recent.isEmpty, !isScanning, connectionTask == nil,
      !isConnectionSheetPresented
    else {
      return
    }
    if connectionState == .recoveryRequired {
      try? managedConnectionService.disconnect()
      connectionState = .idle
    }
    refreshNetworks()
    while isScanning {
      try? await Task.sleep(for: .milliseconds(500))
      if Task.isCancelled { return }
    }
    guard !Task.isCancelled, connectionTask == nil, !isConnectionSheetPresented,
      connectionState == .idle
    else {
      return
    }

    for entry in recent {
      let parts = entry.split(
        separator: "\n", maxSplits: 1, omittingEmptySubsequences: false
      ).map(String.init)
      guard parts.count == 2,
        let network = networks.first(where: { $0.id == parts[0] })
          ?? networks.first(where: { $0.ssid == parts[1] }),
        network.supportsWPA2Personal, network.isManagedStationChannel,
        let stored = try? credentialStore.load(networkIdentifier: parts[0]),
        let password = String(data: stored, encoding: .utf8)
      else {
        continue
      }
      let capabilities = try? AlfaStationClient(
        transport: IOKitFirmwareControlTransport()
      ).capabilities()
      guard capabilities?.supportsManagedConnection == true else {
        return
      }
      selectedNetworkID = network.id
      connectionPassword = password
      rememberConnectionCredential = true
      isManagedConnectionAvailable = true
      submitConnection()
      while connectionTask != nil {
        try? await Task.sleep(for: .milliseconds(500))
        if Task.isCancelled { return }
      }
      return
    }
  }
}
