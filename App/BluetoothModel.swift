import Combine
import Foundation
import OSLog
@preconcurrency import SystemExtensions

private let alfaBluetoothModelLogger = Logger(
  subsystem: "com.MohallabKanan.AlfaMacDriver",
  category: "BluetoothModel"
)

private enum AlfaBluetoothModelError: LocalizedError {
  case firmwareMissing
  case classicConnectionMetadataMissing
  case connectionFailed(UInt8)
  case connectionTimedOut
  case deviceNoLongerAdvertising
  case eventMonitorFailed(String)
  case lowEnergyInputServiceMissing
  case unexpectedLowEnergyConnection(String)

  var errorDescription: String? {
    switch self {
    case .firmwareMissing:
      "The verified MT7961 Bluetooth firmware is not bundled with this build."
    case .classicConnectionMetadataMissing:
      "The Classic Bluetooth inquiry did not provide connection metadata. Scan again while the device is in pairing mode."
    case .connectionFailed(let status):
      "The controller rejected the Bluetooth connection with HCI status 0x\(String(status, radix: 16))."
    case .connectionTimedOut:
      "The Bluetooth device did not complete the connection before the timeout."
    case .deviceNoLongerAdvertising:
      "The Bluetooth device is no longer advertising. Put it in pairing mode and try again."
    case .eventMonitorFailed(let detail):
      "The Bluetooth HCI event monitor stopped unexpectedly: \(detail)"
    case .lowEnergyInputServiceMissing:
      "The Bluetooth LE device does not expose HID Service 0x1812 and cannot provide keyboard or mouse input."
    case .unexpectedLowEnergyConnection(let address):
      "The controller completed a Low Energy connection to an unexpected address: \(address)."
    }
  }
}

private struct AlfaClassicNameTarget: Sendable {
  let address: String
  let pageScanRepetitionMode: UInt8
  let clockOffset: UInt16
}

private struct AlfaLowEnergyNameTarget: Sendable {
  let address: String
  let addressType: UInt8
}

struct AlfaBluetoothDeviceItem: Identifiable, Equatable, Sendable {
  var id: String { "\(addressType):\(address)" }

  let address: String
  let addressType: UInt8
  var name: String?
  var rssi: Int?
  var isConnectable: Bool
  var lastSeen: Date
  var pageScanRepetitionMode: UInt8?
  var clockOffset: UInt16?
  var classOfDevice: UInt32?
  var appearance: UInt16?
  var advertisesHumanInterfaceDevice: Bool
  var advertisesLocationTracker: Bool

  var isClassic: Bool {
    addressType == AlfaBluetoothAdvertisement.classicAddressType
  }

  var isClassicAudio: Bool {
    isClassic && classOfDevice.map { ($0 >> 8) & 0x1f == 0x04 } == true
  }

  var displayName: String {
    if let name {
      return name
    }
    if advertisesLocationTracker {
      return "Bluetooth Location Tracker"
    }
    if appearance == 0x03c1 || classicPeripheralKind == 1 {
      return "Bluetooth Keyboard"
    }
    if appearance == 0x03c2 || classicPeripheralKind == 2 {
      return "Bluetooth Mouse"
    }
    if appearance == 0x03c0 || advertisesHumanInterfaceDevice
      || classicPeripheralKind == 3
    {
      return "Bluetooth HID device"
    }
    return "Unnamed Bluetooth device"
  }

  var profileText: String {
    if advertisesLocationTracker {
      return "Location tracker (0xFCB2)"
    }
    if isClassicAudio {
      return "Classic audio"
    }
    if advertisesHumanInterfaceDevice
      || appearance == 0x03c0
      || appearance == 0x03c1
      || appearance == 0x03c2
      || classicPeripheralKind != nil
    {
      return "Human Interface Device"
    }
    return isClassic ? "Classic Bluetooth" : "Undetermined GATT profile"
  }

  var signalText: String {
    rssi.map { "\($0) dBm" } ?? "Unavailable"
  }

  private var classicPeripheralKind: UInt32? {
    guard let classOfDevice, ((classOfDevice >> 8) & 0x1f) == 0x05 else {
      return nil
    }
    return (classOfDevice >> 6) & 0x03
  }
}

@MainActor
final class AlfaBluetoothModel: NSObject, ObservableObject,
  @preconcurrency OSSystemExtensionRequestDelegate
{
  private enum ExtensionOperation {
    case install
    case uninstall
  }

  private static let extensionIdentifier =
    "com.MohallabKanan.AlfaMacDriver.AlfaBluetoothDriver"
  private static let firmwareName = "BT_RAM_CODE_MT7961_1_2_hdr"

  @Published private(set) var devices: [AlfaBluetoothDeviceItem] = []
  @Published var selectedDeviceID: AlfaBluetoothDeviceItem.ID?
  @Published private(set) var controllerInfo: AlfaBluetoothControllerInfo?
  @Published private(set) var isInitializing = false
  @Published private(set) var isScanning = false
  @Published private(set) var isConnecting = false
  @Published private(set) var activeConnection: AlfaBluetoothConnectionComplete?
  @Published private(set) var isPaired = false
  @Published private(set) var isExtensionRequestPending = false
  @Published private(set) var status = AlfaStatusMessage(
    title: "Bluetooth driver not checked",
    detail: "Install the Bluetooth extension, then initialize the controller.",
    tone: .neutral
  )

  private var pendingOperation: ExtensionOperation?
  private var scanTask: Task<Void, Never>?
  private var connectionTask: Task<Void, Never>?
  private var profileTask: Task<Void, Never>?
  private var scanGeneration: UInt64 = 0

  var selectedDevice: AlfaBluetoothDeviceItem? {
    guard let selectedDeviceID else {
      return nil
    }
    return devices.first(where: { $0.id == selectedDeviceID })
  }

  var canInitialize: Bool {
    !isInitializing && !isScanning && scanTask == nil && !isConnecting
      && activeConnection == nil
      && !isExtensionRequestPending
  }

  var canConnectSelectedDevice: Bool {
    selectedDevice?.isConnectable == true && !isConnecting
      && activeConnection == nil && controllerInfo != nil
  }

  func refreshStatus() {
    do {
      let current = try AlfaBluetoothClient(
        transport: IOKitBluetoothControlTransport()
      ).status()
      if current.state == .initialized {
        status = AlfaStatusMessage(
          title: "Bluetooth firmware ready",
          detail: "The controller firmware is initialized. Validate HCI to start discovery.",
          tone: .positive
        )
      } else {
        status = AlfaStatusMessage(
          title: "Bluetooth driver ready",
          detail: "The USB interface is available and waiting for verified firmware.",
          tone: .neutral
        )
      }
    } catch {
      status = AlfaStatusMessage(
        title: "Bluetooth driver unavailable",
        detail: Self.message(for: error),
        tone: .warning
      )
    }
  }

  func installDriver() {
    submitExtensionRequest(.install)
  }

  func removeDriver() {
    stopDiscovery()
    submitExtensionRequest(.uninstall)
  }

  func initializeController() {
    guard canInitialize else {
      return
    }
    let firmwareURL = Bundle.main.url(
      forResource: Self.firmwareName,
      withExtension: "bin"
    )

    isInitializing = true
    status = AlfaStatusMessage(
      title: "Initializing Bluetooth",
      detail: "Loading verified firmware and validating the HCI controller identity.",
      tone: .neutral
    )
    Task { [weak self] in
      do {
        let result = try await Task.detached {
          let client = AlfaBluetoothClient(
            transport: IOKitBluetoothControlTransport()
          )
          let currentStatus = try client.status()
          let firmwareStatus: AlfaBluetoothFirmwareStatus
          if currentStatus.state == .initialized {
            firmwareStatus = currentStatus
          } else {
            guard let firmwareURL else {
              throw AlfaBluetoothModelError.firmwareMissing
            }
            let firmware = try Data(
              contentsOf: firmwareURL,
              options: .mappedIfSafe
            )
            firmwareStatus = try client.load(firmware: firmware)
          }
          let controller = try client.initializeHci()
          return (firmwareStatus, controller)
        }.value
        guard let self else {
          return
        }
        isInitializing = false
        controllerInfo = result.1
        status = AlfaStatusMessage(
          title: "Bluetooth controller ready",
          detail:
            "HCI address \(result.1.address); MediaTek device 0x\(String(result.0.deviceIdentifier, radix: 16)).",
          tone: .positive
        )
        startDiscovery()
      } catch {
        guard let self else {
          return
        }
        isInitializing = false
        status = AlfaStatusMessage(
          title: "Bluetooth initialization failed",
          detail: Self.message(for: error),
          tone: .negative
        )
      }
    }
  }

  func startDiscovery() {
    guard controllerInfo != nil, scanTask == nil, activeConnection == nil,
      !isConnecting
    else {
      return
    }
    devices = []
    selectedDeviceID = nil
    scanGeneration &+= 1
    let generation = scanGeneration
    isScanning = true
    status = AlfaStatusMessage(
      title: "Scanning Bluetooth devices",
      detail: "Searching for nearby Bluetooth Classic and Low Energy devices.",
      tone: .neutral
    )

    scanTask = Task.detached { [weak self] in
      let client = AlfaBluetoothClient(
        transport: IOKitBluetoothControlTransport()
      )
      var extendedScanningPhys: UInt8? = nil
      var advertisementAccumulator = AlfaBluetoothAdvertisementAccumulator()
      do {
        try client.configureClassicDiscovery()
        extendedScanningPhys = try client.startPreferredDiscovery()
        try client.startClassicInquiry()
        var classicInquiryActive = true
        var remoteNameInFlight = false
        var pendingClassicNames: [AlfaClassicNameTarget] = []
        var queuedClassicAddresses = Set<String>()
        var pendingLowEnergyNames: [AlfaLowEnergyNameTarget] = []
        var attemptedLowEnergyAddresses = Set<String>()
        while !Task.isCancelled {
          do {
            let event = try client.nextEvent()
            let eventCode = event.first
            if eventCode == 0x01 {
              classicInquiryActive = false
            } else if eventCode == 0x07 {
              remoteNameInFlight = false
            }
            let reports = advertisementAccumulator.consume(
              AlfaBluetoothAdvertisementParser.parse(event: event)
            )
            if !reports.isEmpty {
              await self?.merge(
                reports: reports,
                observedAt: Date(),
                generation: generation
              )
              for report in reports
              where report.addressType
                == AlfaBluetoothAdvertisement.classicAddressType
                && report.name == nil
                && !queuedClassicAddresses.contains(report.address)
              {
                guard
                  let pageScanRepetitionMode =
                    report.pageScanRepetitionMode,
                  let clockOffset = report.clockOffset
                else {
                  continue
                }
                queuedClassicAddresses.insert(report.address)
                pendingClassicNames.append(
                  AlfaClassicNameTarget(
                    address: report.address,
                    pageScanRepetitionMode: pageScanRepetitionMode,
                    clockOffset: clockOffset
                  )
                )
              }
              for report in reports
              where report.addressType
                != AlfaBluetoothAdvertisement.classicAddressType
                && report.name == nil
                && report.dataStatus != 1
                && report.isConnectable
                && !attemptedLowEnergyAddresses.contains(report.address)
              {
                attemptedLowEnergyAddresses.insert(report.address)
                pendingLowEnergyNames.append(
                  AlfaLowEnergyNameTarget(
                    address: report.address,
                    addressType: report.addressType
                  )
                )
              }
            }

            while !classicInquiryActive && !remoteNameInFlight {
              if !pendingClassicNames.isEmpty {
                let target = pendingClassicNames.removeFirst()
                do {
                  try client.requestRemoteName(
                    address: target.address,
                    pageScanRepetitionMode: target.pageScanRepetitionMode,
                    clockOffset: target.clockOffset
                  )
                  remoteNameInFlight = true
                } catch AlfaBluetoothClientError.hciCommandFailed {
                  continue
                }
              } else if !pendingLowEnergyNames.isEmpty {
                let target = pendingLowEnergyNames.removeFirst()
                try? client.stopDiscovery(
                  extendedScanningPhys: extendedScanningPhys
                )
                var connection: AlfaBluetoothConnectionComplete?
                var lowEnergyInitiationPending = false
                do {
                  try client.createLowEnergyConnection(
                    address: target.address,
                    addressType: target.addressType,
                    initiatingPhys: extendedScanningPhys
                  )
                  lowEnergyInitiationPending = true
                  let deadline = ContinuousClock.now + .seconds(8)
                  while ContinuousClock.now < deadline, !Task.isCancelled {
                    let connectionEvent = try client.nextEvent()
                    guard
                      let completed =
                        AlfaBluetoothClient.parseConnectionComplete(
                          connectionEvent
                        ),
                      completed.address == target.address
                    else {
                      continue
                    }
                    lowEnergyInitiationPending = false
                    if completed.status == 0 {
                      connection = completed
                    }
                    break
                  }
                } catch {
                  if lowEnergyInitiationPending {
                    try? client.cancelLowEnergyConnectionAndWait()
                    lowEnergyInitiationPending = false
                  }
                }
                if let connection {
                  if let name = try? client.readLowEnergyDeviceName(
                    connection: connection
                  ) {
                    await self?.merge(
                      reports: [
                        AlfaBluetoothAdvertisement(
                          address: target.address,
                          name: name,
                          rssi: nil,
                          isConnectable: true,
                          addressType: target.addressType,
                          advertisementData: Data()
                        )
                      ],
                      observedAt: Date(),
                      generation: generation
                    )
                  }
                  try? client.disconnect(handle: connection.handle)
                } else if lowEnergyInitiationPending {
                  try? client.cancelLowEnergyConnectionAndWait()
                }
                if !Task.isCancelled {
                  try client.startDiscovery(
                    extendedScanningPhys: extendedScanningPhys
                  )
                }
              } else {
                try client.startClassicInquiry()
                classicInquiryActive = true
              }
            }
          } catch IOKitBluetoothControlTransportError.requestFailed(
            _,
            let result
          )
            where result == kIOReturnTimeout
          {
            continue
          }
        }
        try? client.cancelClassicInquiry()
        try? client.stopDiscovery(
          extendedScanningPhys: extendedScanningPhys
        )
        await self?.discoveryStopped(generation: generation)
      } catch {
        try? client.cancelClassicInquiry()
        try? client.stopDiscovery(
          extendedScanningPhys: extendedScanningPhys
        )
        if Task.isCancelled {
          await self?.discoveryStopped(generation: generation)
        } else {
          await self?.discoveryFailed(error, generation: generation)
        }
      }
    }
  }

  func stopDiscovery() {
    guard let scanTask else {
      isScanning = false
      return
    }
    let stoppedGeneration = scanGeneration
    scanGeneration &+= 1
    scanTask.cancel()
    Task.detached { [weak self] in
      let client = AlfaBluetoothClient(
        transport: IOKitBluetoothControlTransport()
      )
      while await self?.discoveryIsStopping(generation: stoppedGeneration)
        == true
      {
        try? client.cancelPendingEventRead()
        try? await Task.sleep(for: .milliseconds(25))
      }
    }
    isScanning = false
    if controllerInfo != nil {
      status = AlfaStatusMessage(
        title: "Bluetooth controller ready",
        detail: "Discovery stopped. The controller remains initialized.",
        tone: .positive
      )
    }
  }

  func connectSelectedDevice() {
    guard canConnectSelectedDevice, let target = selectedDevice else {
      return
    }
    if target.advertisesLocationTracker {
      status = AlfaStatusMessage(
        title: "Not a Bluetooth input device",
        detail:
          "\(target.displayName) advertises Apple member service 0xFCB2 for location tracking, not HID Service 0x1812. It cannot act as a keyboard or mouse.",
        tone: .warning
      )
      return
    }
    stopDiscovery()
    isConnecting = true
    status = AlfaStatusMessage(
      title: "Connecting Bluetooth device",
      detail: "Creating a link to \(target.displayName) through the Alfa adapter.",
      tone: .neutral
    )
    connectionTask = Task { [weak self] in
      guard let self else {
        return
      }
      while scanTask != nil, !Task.isCancelled {
        try? await Task.sleep(for: .milliseconds(25))
      }
      guard !Task.isCancelled else {
        connectionFinished(
          nil,
          paired: false,
          error: CancellationError()
        )
        return
      }
      let hidKind = AlfaBluetoothHIDDeviceKind(
        classOfDevice: target.classOfDevice
      )
      if !target.isClassic {
        guard let localAddress = controllerInfo?.address else {
          connectionFinished(
            nil,
            paired: false,
            error: AlfaBluetoothModelError.connectionTimedOut
          )
          return
        }
        connectionTask = nil
        startLowEnergyHIDConnection(
          target: target,
          localAddress: localAddress
        )
        return
      }
      if target.isClassic, hidKind != .unknown {
        guard AlfaBluetoothHIDBridge.hasAccessibilityPermission(prompt: true)
        else {
          connectionFinished(
            nil,
            paired: false,
            error: AlfaBluetoothHIDBridgeError.accessibilityPermissionRequired
          )
          return
        }
        connectionTask = nil
        startClassicHIDConnection(target: target, kind: hidKind)
        return
      }
      if target.isClassicAudio {
        connectionTask = nil
        startClassicAudioConnection(target: target)
        return
      }
      do {
        let result = try await Task.detached {
          let client = AlfaBluetoothClient(
            transport: IOKitBluetoothControlTransport()
          )
          if target.isClassic {
            guard
              let pageScanRepetitionMode =
                target.pageScanRepetitionMode,
              let clockOffset = target.clockOffset
            else {
              throw AlfaBluetoothModelError.classicConnectionMetadataMissing
            }
            try client.prepareClassicPairing()
            try client.createClassicConnection(
              address: target.address,
              pageScanRepetitionMode: pageScanRepetitionMode,
              clockOffset: clockOffset
            )
          } else {
            try client.createLowEnergyConnection(
              address: target.address,
              addressType: target.addressType
            )
          }

          let deadline = ContinuousClock.now + .seconds(20)
          var connection: AlfaBluetoothConnectionComplete?
          while ContinuousClock.now < deadline {
            do {
              let event = try client.nextEvent()
              guard
                let completed =
                  AlfaBluetoothClient.parseConnectionComplete(event),
                completed.address == target.address
              else {
                continue
              }
              guard completed.status == 0 else {
                throw AlfaBluetoothModelError.connectionFailed(
                  completed.status
                )
              }
              connection = completed
              break
            } catch IOKitBluetoothControlTransportError.requestFailed(
              _,
              let result
            ) where result == kIOReturnTimeout {
              continue
            }
          }
          guard let connection else {
            throw AlfaBluetoothModelError.connectionTimedOut
          }
          if target.isClassic {
            let pairing = try client.pairClassic(
              connection: connection,
              keyStore: AlfaBluetoothLinkKeyStore()
            )
            return (connection, pairing.encrypted)
          }
          return (connection, false)
        }.value
        connectionFinished(result.0, paired: result.1, error: nil)
      } catch {
        connectionFinished(nil, paired: false, error: error)
      }
    }
  }

  func disconnectDevice() {
    guard let activeConnection, !isConnecting else {
      return
    }
    isConnecting = true
    let runningProfileTask = profileTask
    runningProfileTask?.cancel()
    profileTask = nil
    status = AlfaStatusMessage(
      title: "Disconnecting Bluetooth device",
      detail: "Closing the link through the Alfa adapter.",
      tone: .neutral
    )
    connectionTask = Task { [weak self] in
      if let runningProfileTask {
        try? AlfaBluetoothClient(
          transport: IOKitBluetoothControlTransport()
        ).cancelPendingAclRead()
        await runningProfileTask.value
      }
      do {
        try await Task.detached {
          try AlfaBluetoothClient(
            transport: IOKitBluetoothControlTransport()
          ).disconnect(handle: activeConnection.handle)
        }.value
        guard let self else {
          return
        }
        isConnecting = false
        self.activeConnection = nil
        isPaired = false
        connectionTask = nil
        status = AlfaStatusMessage(
          title: "Bluetooth controller ready",
          detail: "The device was disconnected from the Alfa adapter.",
          tone: .positive
        )
      } catch {
        guard let self else {
          return
        }
        isConnecting = false
        self.activeConnection = nil
        isPaired = false
        connectionTask = nil
        status = AlfaStatusMessage(
          title: "Bluetooth link released locally",
          detail:
            "The profile stopped and discovery is available, but the controller did not confirm disconnect: \(Self.message(for: error))",
          tone: .warning
        )
      }
    }
  }

  func canTerminateApplication() -> Bool {
    guard !isExtensionRequestPending else {
      status = AlfaStatusMessage(
        title: "Bluetooth request in progress",
        detail: "Wait for macOS to finish the extension request before quitting.",
        tone: .warning
      )
      return false
    }
    connectionTask?.cancel()
    connectionTask = nil
    profileTask?.cancel()
    profileTask = nil
    stopDiscovery()
    return true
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
    status = AlfaStatusMessage(
      title: "Bluetooth approval required",
      detail: "Approve the Bluetooth system extension in System Settings.",
      tone: .warning
    )
  }

  func request(
    _ request: OSSystemExtensionRequest,
    didFinishWithResult result: OSSystemExtensionRequest.Result
  ) {
    let operation = pendingOperation
    pendingOperation = nil
    isExtensionRequestPending = false
    switch result {
    case .completed:
      status = AlfaStatusMessage(
        title: operation == .install ? "Bluetooth driver installed" : "Bluetooth driver removed",
        detail: operation == .install
          ? "Reconnect the adapter if macOS has not matched interface 0 yet."
          : "macOS completed the Bluetooth extension removal.",
        tone: .positive
      )
    case .willCompleteAfterReboot:
      status = AlfaStatusMessage(
        title: "Restart required",
        detail: "macOS will finish the Bluetooth extension request after restart.",
        tone: .warning
      )
    @unknown default:
      status = AlfaStatusMessage(
        title: "Bluetooth request completed",
        detail: "macOS returned an unrecognized completion result.",
        tone: .neutral
      )
    }
  }

  func request(_ request: OSSystemExtensionRequest, didFailWithError error: Error) {
    pendingOperation = nil
    isExtensionRequestPending = false
    status = AlfaStatusMessage(
      title: "Bluetooth extension request failed",
      detail: error.localizedDescription,
      tone: .negative
    )
  }

  private func submitExtensionRequest(_ operation: ExtensionOperation) {
    guard pendingOperation == nil else {
      return
    }
    pendingOperation = operation
    isExtensionRequestPending = true
    status = AlfaStatusMessage(
      title: operation == .install ? "Installing Bluetooth driver" : "Removing Bluetooth driver",
      detail: "Waiting for macOS to process the system extension request.",
      tone: .neutral
    )

    let request: OSSystemExtensionRequest
    switch operation {
    case .install:
      request = .activationRequest(
        forExtensionWithIdentifier: Self.extensionIdentifier,
        queue: .main
      )
    case .uninstall:
      request = .deactivationRequest(
        forExtensionWithIdentifier: Self.extensionIdentifier,
        queue: .main
      )
    }
    request.delegate = self
    OSSystemExtensionManager.shared.submitRequest(request)
  }

  private func merge(
    reports: [AlfaBluetoothAdvertisement],
    observedAt: Date,
    generation: UInt64
  ) {
    guard isScanning, generation == scanGeneration else {
      return
    }
    var byIdentity = Dictionary(uniqueKeysWithValues: devices.map { ($0.id, $0) })
    for report in reports {
      let identity = "\(report.addressType):\(report.address)"
      var item =
        byIdentity[identity]
        ?? AlfaBluetoothDeviceItem(
          address: report.address,
          addressType: report.addressType,
          name: nil,
          rssi: report.rssi,
          isConnectable: report.isConnectable,
          lastSeen: observedAt,
          pageScanRepetitionMode: report.pageScanRepetitionMode,
          clockOffset: report.clockOffset,
          classOfDevice: report.classOfDevice,
          appearance: AlfaBluetoothAdvertisementParser.appearance(
            in: report.advertisementData
          ),
          advertisesHumanInterfaceDevice:
            AlfaBluetoothAdvertisementParser.advertisesHumanInterfaceDevice(
              in: report.advertisementData
            ),
          advertisesLocationTracker:
            AlfaBluetoothAdvertisementParser.advertisesLocationTracker(
              in: report.advertisementData
            )
        )
      if let name = report.name {
        item.name = name
      }
      if let rssi = report.rssi {
        item.rssi = rssi
      }
      item.isConnectable = item.isConnectable || report.isConnectable
      if let pageScanRepetitionMode = report.pageScanRepetitionMode {
        item.pageScanRepetitionMode = pageScanRepetitionMode
      }
      if let clockOffset = report.clockOffset {
        item.clockOffset = clockOffset
      }
      if let classOfDevice = report.classOfDevice {
        item.classOfDevice = classOfDevice
      }
      if let appearance = AlfaBluetoothAdvertisementParser.appearance(
        in: report.advertisementData
      ) {
        item.appearance = appearance
      }
      item.advertisesHumanInterfaceDevice =
        item.advertisesHumanInterfaceDevice
        || AlfaBluetoothAdvertisementParser.advertisesHumanInterfaceDevice(
          in: report.advertisementData
        )
      item.advertisesLocationTracker =
        item.advertisesLocationTracker
        || AlfaBluetoothAdvertisementParser.advertisesLocationTracker(
          in: report.advertisementData
        )
      item.lastSeen = observedAt
      byIdentity[identity] = item
    }
    devices = byIdentity.values.sorted {
      if $0.rssi != $1.rssi {
        return ($0.rssi ?? Int.min) > ($1.rssi ?? Int.min)
      }
      return $0.id < $1.id
    }
    if selectedDeviceID == nil {
      selectedDeviceID = devices.first?.id
    }
    status = AlfaStatusMessage(
      title: "Bluetooth discovery active",
      detail: "Found \(devices.count) nearby device\(devices.count == 1 ? "" : "s").",
      tone: .positive
    )
  }

  private func discoveryFailed(_ error: Error, generation: UInt64) {
    guard !Task.isCancelled, generation == scanGeneration else {
      return
    }
    scanTask = nil
    isScanning = false
    status = AlfaStatusMessage(
      title: "Bluetooth discovery failed",
      detail: Self.message(for: error),
      tone: .negative
    )
  }

  private func discoveryStopped(generation: UInt64) {
    guard scanTask != nil, generation != scanGeneration else {
      return
    }
    scanTask = nil
  }

  private func discoveryIsStopping(generation: UInt64) -> Bool {
    scanTask != nil && generation != scanGeneration
  }

  private func connectionFinished(
    _ connection: AlfaBluetoothConnectionComplete?,
    paired: Bool,
    error: Error?
  ) {
    connectionTask = nil
    isConnecting = false
    if let error {
      status = AlfaStatusMessage(
        title: "Bluetooth connection failed",
        detail: Self.message(for: error),
        tone: .negative
      )
      return
    }
    activeConnection = connection
    isPaired = paired
    status = AlfaStatusMessage(
      title: paired ? "Bluetooth device paired" : "Bluetooth link connected",
      detail: paired
        ? "The encrypted connection is active through the Alfa adapter. Preparing the device profile."
        : "The device is connected through the Alfa adapter. Preparing pairing and its device profile.",
      tone: .positive
    )
  }

  private func startClassicHIDConnection(
    target: AlfaBluetoothDeviceItem,
    kind: AlfaBluetoothHIDDeviceKind
  ) {
    profileTask = Task.detached { [weak self] in
      let client = AlfaBluetoothClient(
        transport: IOKitBluetoothControlTransport()
      )
      var establishedConnection: AlfaBluetoothConnectionComplete?
      do {
        guard
          let pageScanRepetitionMode = target.pageScanRepetitionMode,
          let clockOffset = target.clockOffset
        else {
          throw AlfaBluetoothModelError.classicConnectionMetadataMissing
        }
        try client.prepareClassicPairing()
        try client.createClassicConnection(
          address: target.address,
          pageScanRepetitionMode: pageScanRepetitionMode,
          clockOffset: clockOffset
        )

        let deadline = ContinuousClock.now + .seconds(20)
        while ContinuousClock.now < deadline, !Task.isCancelled {
          do {
            let event = try client.nextEvent()
            guard
              let completed = AlfaBluetoothClient.parseConnectionComplete(
                event
              ),
              completed.address == target.address
            else {
              continue
            }
            guard completed.status == 0 else {
              throw AlfaBluetoothModelError.connectionFailed(completed.status)
            }
            establishedConnection = completed
            break
          } catch IOKitBluetoothControlTransportError.requestFailed(
            _,
            let result
          ) where result == kIOReturnTimeout {
            continue
          }
        }
        try Task.checkCancellation()
        guard let connection = establishedConnection else {
          throw AlfaBluetoothModelError.connectionTimedOut
        }
        let pairing = try client.pairClassic(
          connection: connection,
          keyStore: AlfaBluetoothLinkKeyStore()
        )
        try Task.checkCancellation()

        let profile = AlfaBluetoothClassicHIDProfile(
          session: AlfaBluetoothClassicL2CAPSession(
            client: client,
            handle: connection.handle
          )
        )
        try profile.run(kind: kind) { protocolName in
          Task { @MainActor [weak self] in
            self?.classicHIDProfileReady(
              connection: connection,
              paired: pairing.encrypted,
              deviceName: target.displayName,
              protocolName: protocolName
            )
          }
        }
      } catch {
        guard !Task.isCancelled else {
          return
        }
        if let establishedConnection {
          try? client.disconnect(handle: establishedConnection.handle)
        }
        await self?.classicHIDProfileFailed(error)
      }
    }
  }

  private func classicHIDProfileReady(
    connection: AlfaBluetoothConnectionComplete,
    paired: Bool,
    deviceName: String,
    protocolName: String
  ) {
    guard profileTask != nil else {
      return
    }
    isConnecting = false
    activeConnection = connection
    isPaired = paired
    status = AlfaStatusMessage(
      title: "Bluetooth input device ready",
      detail:
        "\(deviceName) is encrypted and delivering input through \(protocolName).",
      tone: .positive
    )
  }

  private func classicHIDProfileFailed(_ error: Error) {
    profileTask = nil
    activeConnection = nil
    isPaired = false
    connectionFinished(nil, paired: false, error: error)
  }

  private func startClassicAudioConnection(
    target: AlfaBluetoothDeviceItem
  ) {
    profileTask = Task.detached { [weak self] in
      let client = AlfaBluetoothClient(
        transport: IOKitBluetoothControlTransport()
      )
      var establishedConnection: AlfaBluetoothConnectionComplete?
      do {
        guard
          let pageScanRepetitionMode = target.pageScanRepetitionMode,
          let clockOffset = target.clockOffset
        else {
          throw AlfaBluetoothModelError.classicConnectionMetadataMissing
        }
        try client.prepareClassicPairing()
        try client.createClassicConnection(
          address: target.address,
          pageScanRepetitionMode: pageScanRepetitionMode,
          clockOffset: clockOffset
        )

        let deadline = ContinuousClock.now + .seconds(20)
        while ContinuousClock.now < deadline, !Task.isCancelled {
          do {
            let event = try client.nextEvent()
            guard
              let completed = AlfaBluetoothClient.parseConnectionComplete(
                event
              ),
              completed.address == target.address
            else {
              continue
            }
            guard completed.status == 0 else {
              throw AlfaBluetoothModelError.connectionFailed(completed.status)
            }
            establishedConnection = completed
            break
          } catch IOKitBluetoothControlTransportError.requestFailed(
            _,
            let result
          ) where result == kIOReturnTimeout {
            continue
          }
        }
        try Task.checkCancellation()
        guard let connection = establishedConnection else {
          throw AlfaBluetoothModelError.connectionTimedOut
        }
        let pairing = try client.pairClassic(
          connection: connection,
          keyStore: AlfaBluetoothLinkKeyStore()
        )
        try Task.checkCancellation()
        try client.prepareClassicAudioLink(handle: connection.handle)

        let flowController = AlfaBluetoothACLFlowController(
          bufferInfo: try client.readBufferSize()
        )
        let eventClient = AlfaBluetoothClient(
          transport: IOKitBluetoothControlTransport()
        )
        let eventTask = Task.detached {
          while !Task.isCancelled {
            do {
              flowController.consume(try eventClient.nextEvent())
            } catch IOKitBluetoothControlTransportError.requestFailed(
              _,
              let result
            ) where result == kIOReturnTimeout {
              flowController.recordEventReadTimeout()
              continue
            } catch {
              flowController.stop()
              return
            }
          }
        }
        var profileError: Error?
        do {
          let l2capSession = AlfaBluetoothClassicL2CAPSession(
            client: client,
            readerClient: AlfaBluetoothClient(
              transport: IOKitBluetoothControlTransport()
            ),
            handle: connection.handle,
            flowController: flowController
          )
          let signaling = try AlfaBluetoothA2DPSignalingSession(
            session: l2capSession
          )
          guard let sink = try signaling.discoverSinks().first else {
            throw AlfaBluetoothA2DPError.audioSinkNotFound
          }
          let opened = try signaling.configureAndOpenSBC(sink: sink)
          let sender = try AlfaBluetoothSBCMediaSender(
            session: l2capSession,
            channel: opened.0,
            configuration: opened.1
          )
          let audioTap = AlfaSystemAudioTap(
            sampleRate: opened.1.sampleRate
          ) { pcm in
            try sender.append(pcm: pcm)
          }
          try audioTap.start()
          defer {
            audioTap.stop()
          }

          await self?.classicAudioProfileReady(
            connection: connection,
            paired: pairing.encrypted,
            deviceName: target.displayName,
            sampleRate: opened.1.sampleRate
          )
          var nextProgress = ContinuousClock.now
          while !Task.isCancelled {
            try audioTap.throwIfFailed()
            try flowController.throwIfStopped()
            do {
              try signaling.servicePeerCommand(
                timeout: .milliseconds(250)
              )
            } catch AlfaBluetoothL2CAPError.negotiationTimedOut {
              // No peer control request arrived during this interval.
            }
            if ContinuousClock.now >= nextProgress {
              await self?.classicAudioProfileProgress(
                deviceName: target.displayName,
                sampleRate: opened.1.sampleRate,
                capture: audioTap.snapshot(),
                media: sender.snapshot(),
                flow: flowController.snapshot()
              )
              nextProgress = ContinuousClock.now + .seconds(1)
            }
          }
        } catch {
          profileError = error
        }

        eventTask.cancel()
        try? AlfaBluetoothClient(
          transport: IOKitBluetoothControlTransport()
        ).cancelPendingEventRead()
        await eventTask.value
        flowController.stop()
        if let profileError {
          throw profileError
        }
      } catch {
        guard !Task.isCancelled else {
          return
        }
        if let establishedConnection {
          try? client.disconnect(handle: establishedConnection.handle)
        }
        await self?.classicAudioProfileFailed(error)
      }
    }
  }

  private func classicAudioProfileReady(
    connection: AlfaBluetoothConnectionComplete,
    paired: Bool,
    deviceName: String,
    sampleRate: Double
  ) {
    guard profileTask != nil else {
      return
    }
    isConnecting = false
    activeConnection = connection
    isPaired = paired
    status = AlfaStatusMessage(
      title: "Bluetooth audio ready",
      detail:
        "System audio is streaming to \(deviceName) through A2DP/SBC at \(Int(sampleRate)) Hz.",
      tone: .positive
    )
  }

  private func classicAudioProfileProgress(
    deviceName: String,
    sampleRate: Double,
    capture: AlfaBluetoothAudioCaptureSnapshot,
    media: AlfaBluetoothSBCMediaSender.Snapshot,
    flow: AlfaBluetoothACLFlowController.Snapshot
  ) {
    guard profileTask != nil, activeConnection != nil else {
      return
    }
    if media.packetCount == 0 {
      status = AlfaStatusMessage(
        title: "Bluetooth audio connected",
        detail:
          "A2DP/SBC is ready for \(deviceName) at \(Int(sampleRate)) Hz. Waiting for system audio.",
        tone: .positive
      )
      return
    }
    let systemVolume = Int((capture.outputVolume * 100).rounded())
    let muteStatus = capture.outputMuted ? "on" : "off"
    let pcmGain = String(format: "%.4f", capture.outputGain)
    status = AlfaStatusMessage(
      title: "Bluetooth audio streaming",
      detail:
        "Sent \(media.packetCount) media packets (\(media.frameCount) SBC frames, \(media.payloadBytes) bytes) from \(capture.capturedFrames) captured frames; dropped \(capture.droppedFrames) frames, raw nonzero bytes \(capture.rawNonzeroBytes), converted \(capture.convertedPCMBytes) PCM bytes, peak \(capture.peakMagnitude), nonzero samples \(capture.nonzeroSamples), system volume \(systemVolume)%, mute \(muteStatus), PCM gain \(pcmGain). ACL submitted \(flow.submittedPackets), credits \(flow.availableCredits)/\(flow.totalCredits), HCI events \(flow.successfulEvents), event timeouts \(flow.eventReadTimeouts), completion events \(flow.completionEvents), completed packets \(flow.completedPackets), credit waits \(flow.creditWaits), wait total/max \(flow.totalCreditWaitMilliseconds)/\(flow.maximumCreditWaitMilliseconds) ms.",
      tone: .positive
    )
  }

  private func classicAudioProfileFailed(_ error: Error) {
    profileTask = nil
    activeConnection = nil
    isPaired = false
    connectionFinished(nil, paired: false, error: error)
  }

  private func startLowEnergyHIDConnection(
    target: AlfaBluetoothDeviceItem,
    localAddress: String
  ) {
    profileTask = Task.detached { [weak self] in
      let client = AlfaBluetoothClient(
        transport: IOKitBluetoothControlTransport()
      )
      var establishedConnection: AlfaBluetoothConnectionComplete?
      var lowEnergyInitiationPending = false
      var discoveryActive = false
      var discoveryPhys: UInt8?
      do {
        await self?.lowEnergyHIDProgress(
          "Waiting for a live advertisement. Keep the device in pairing mode.",
          deviceName: target.displayName
        )
        discoveryPhys = try client.startPreferredDiscovery()
        discoveryActive = true
        var advertisementAccumulator = AlfaBluetoothAdvertisementAccumulator()
        var targetIsAdvertising = false
        let discoveryDeadline = ContinuousClock.now + .seconds(10)
        while ContinuousClock.now < discoveryDeadline, !Task.isCancelled {
          do {
            let event = try client.nextEvent()
            let reports = advertisementAccumulator.consume(
              AlfaBluetoothAdvertisementParser.parse(event: event)
            )
            if reports.contains(where: {
              $0.address == target.address
                && $0.addressType == target.addressType
                && $0.isConnectable
            }) {
              targetIsAdvertising = true
              break
            }
          } catch IOKitBluetoothControlTransportError.requestFailed(
            _,
            let result
          ) where result == kIOReturnTimeout {
            continue
          }
        }
        try Task.checkCancellation()
        try client.stopDiscovery(extendedScanningPhys: discoveryPhys)
        discoveryActive = false
        guard targetIsAdvertising else {
          throw AlfaBluetoothModelError.deviceNoLongerAdvertising
        }
        await self?.lowEnergyHIDProgress(
          "A live advertisement was found. Creating the Low Energy link.",
          deviceName: target.displayName
        )
        try client.createLowEnergyConnection(
          address: target.address,
          addressType: target.addressType,
          initiatingPhys: discoveryPhys
        )
        lowEnergyInitiationPending = true
        let deadline = ContinuousClock.now + .seconds(20)
        while ContinuousClock.now < deadline, !Task.isCancelled {
          do {
            let event = try client.nextEvent()
            guard
              let completed = AlfaBluetoothClient.parseConnectionComplete(
                event
              ),
              completed.transport == .lowEnergy
            else {
              continue
            }
            lowEnergyInitiationPending = false
            guard completed.status == 0 else {
              throw AlfaBluetoothModelError.connectionFailed(completed.status)
            }
            guard completed.address == target.address else {
              try? client.disconnect(handle: completed.handle)
              throw AlfaBluetoothModelError.unexpectedLowEnergyConnection(
                completed.address
              )
            }
            establishedConnection = completed
            break
          } catch IOKitBluetoothControlTransportError.requestFailed(
            _,
            let result
          ) where result == kIOReturnTimeout {
            continue
          }
        }
        try Task.checkCancellation()
        guard let connection = establishedConnection else {
          throw AlfaBluetoothModelError.connectionTimedOut
        }
        await self?.lowEnergyHIDProgress(
          "The Low Energy link is connected. Inspecting its GATT profile.",
          deviceName: target.displayName
        )

        let fixedChannels = AlfaBluetoothLEFixedChannelSession(
          client: client,
          handle: connection.handle
        )
        await self?.lowEnergyHIDProgress(
          "Discovering GATT services before requesting pairing.",
          deviceName: target.displayName
        )
        let gatt = AlfaBluetoothGATTClient(session: fixedChannels)
        guard try !gatt.primaryServices(uuid: 0x1812).isEmpty else {
          throw AlfaBluetoothModelError.lowEnergyInputServiceMissing
        }
        guard await self?.requestAccessibilityPermission() == true else {
          throw AlfaBluetoothHIDBridgeError.accessibilityPermissionRequired
        }
        await self?.lowEnergyHIDProgress(
          "HID Service 0x1812 is present. Starting security negotiation.",
          deviceName: target.displayName
        )
        let pairer = AlfaBluetoothLEPairer(
          client: client,
          session: fixedChannels,
          connection: connection,
          localAddress: localAddress
        ) { [weak model = self] passkey in
          Task { @MainActor [weak model] in
            model?.showLowEnergyPasskey(
              passkey,
              deviceName: target.displayName
            )
          }
        }
        let bondStore = AlfaBluetoothLEBondStore()
        let bond: AlfaBluetoothLEBond
        if let existing = try bondStore.load(address: target.address) {
          await self?.lowEnergyHIDProgress(
            "Restoring encryption from the saved bond.",
            deviceName: target.displayName
          )
          do {
            try pairer.restoreEncryption(using: existing)
            bond = existing
          } catch {
            try? bondStore.remove(address: target.address)
            bond = try pairer.pair()
            try bondStore.save(bond, address: target.address)
          }
        } else {
          await self?.lowEnergyHIDProgress(
            "Pairing and encrypting the Low Energy link.",
            deviceName: target.displayName
          )
          bond = try pairer.pair()
          try bondStore.save(bond, address: target.address)
        }
        try Task.checkCancellation()

        let eventMonitor = AlfaBluetoothHCIConnectionEventMonitor(
          handle: connection.handle
        )
        eventMonitor.start()
        defer { eventMonitor.stop() }

        let profile = AlfaBluetoothHOGPProfile(session: fixedChannels)
        do {
          try profile.run(
            progress: { phase in
              Task { @MainActor [weak self] in
                self?.lowEnergyHIDProgress(
                  phase,
                  deviceName: target.displayName
                )
              }
            },
            ready: { protocolName in
              Task { @MainActor [weak self] in
                self?.lowEnergyHIDProfileReady(
                  connection: connection,
                  deviceName: target.displayName,
                  protocolName: protocolName,
                  secureConnections: bond.secureConnections
                )
              }
            }
          )
        } catch {
          eventMonitor.stop()
          if let disconnection = eventMonitor.snapshot.disconnection {
            throw disconnection
          }
          if let failure = eventMonitor.failureDescription {
            throw AlfaBluetoothModelError.eventMonitorFailed(failure)
          }
          throw error
        }
      } catch {
        alfaBluetoothModelLogger.error(
          "LE HID failed device=\(target.displayName, privacy: .private(mask: .hash)) address=\(target.address, privacy: .private(mask: .hash)) error=\(String(reflecting: error), privacy: .private(mask: .hash))"
        )
        if discoveryActive {
          try? client.stopDiscovery(extendedScanningPhys: discoveryPhys)
        }
        if lowEnergyInitiationPending {
          try? client.cancelLowEnergyConnectionAndWait()
        }
        if let establishedConnection {
          try? client.disconnect(handle: establishedConnection.handle)
        }
        guard !Task.isCancelled else {
          return
        }
        await self?.lowEnergyHIDProfileFailed(error)
      }
    }
  }

  private func showLowEnergyPasskey(
    _ passkey: UInt32,
    deviceName: String
  ) {
    let formattedPasskey = String(format: "%06u", passkey)
    status = AlfaStatusMessage(
      title: "Type the Bluetooth passkey",
      detail:
        "Type \(formattedPasskey) on \(deviceName), then press Return.",
      tone: .warning
    )
  }

  private func requestAccessibilityPermission() -> Bool {
    AlfaBluetoothHIDBridge.hasAccessibilityPermission(prompt: true)
  }

  private func lowEnergyHIDProgress(
    _ detail: String,
    deviceName: String
  ) {
    guard profileTask != nil else {
      return
    }
    status = AlfaStatusMessage(
      title: "Preparing Bluetooth input device",
      detail: "\(deviceName): \(detail)",
      tone: .neutral
    )
  }

  private func lowEnergyHIDProfileReady(
    connection: AlfaBluetoothConnectionComplete,
    deviceName: String,
    protocolName: String,
    secureConnections: Bool
  ) {
    guard profileTask != nil else {
      return
    }
    isConnecting = false
    activeConnection = connection
    isPaired = true
    let securityName =
      secureConnections
      ? "LE Secure Connections"
      : "LE Legacy Pairing"
    status = AlfaStatusMessage(
      title: "Bluetooth input device ready",
      detail:
        "\(deviceName) is encrypted with \(securityName) and delivering input through \(protocolName).",
      tone: .positive
    )
  }

  private func lowEnergyHIDProfileFailed(_ error: Error) {
    profileTask = nil
    activeConnection = nil
    isPaired = false
    connectionFinished(nil, paired: false, error: error)
  }

  private static func message(for error: Error) -> String {
    if let localized = error as? LocalizedError,
      let description = localized.errorDescription
    {
      return description
    }
    return String(describing: error)
  }
}
