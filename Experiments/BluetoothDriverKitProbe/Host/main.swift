import AppKit
import Combine
import SwiftUI
@preconcurrency import SystemExtensions

private let bluetoothExtensionIdentifier =
  "com.MohallabKanan.AlfaMacDriver.AlfaBluetoothDriver"

@MainActor
private final class BluetoothProbeHostModel: NSObject, ObservableObject,
  @preconcurrency OSSystemExtensionRequestDelegate
{
  private enum Operation {
    case activate
    case deactivate
  }

  @Published private(set) var statusTitle = "Ready for Bluetooth validation"
  @Published private(set) var statusDetail =
    "Activation is manual. No system extension request is submitted at launch."
  @Published private(set) var requestPending = false
  @Published private(set) var initializationPending = false

  private var operation: Operation?

  func activate() {
    submit(.activate)
  }

  func deactivate() {
    submit(.deactivate)
  }

  func initializeController() {
    guard !initializationPending else {
      return
    }
    guard
      let firmwareURL = Bundle.main.url(
        forResource: "BT_RAM_CODE_MT7961_1_2_hdr",
        withExtension: "bin"
      )
    else {
      statusTitle = "Bluetooth firmware missing"
      statusDetail = "The verified MT7961 Bluetooth firmware is not bundled."
      return
    }

    initializationPending = true
    statusTitle = "Initializing Bluetooth"
    statusDetail = "Loading verified firmware, then validating HCI Reset and controller identity."
    Task {
      do {
        let result = try await Task.detached {
          let firmware = try Data(contentsOf: firmwareURL, options: .mappedIfSafe)
          let client = AlfaBluetoothClient(
            transport: IOKitBluetoothControlTransport()
          )
          let firmwareStatus = try client.load(firmware: firmware)
          let controller = try client.initializeHci()
          return (firmwareStatus, controller)
        }.value
        initializationPending = false
        statusTitle = "Bluetooth controller ready"
        statusDetail =
          "Device 0x\(String(result.0.deviceIdentifier, radix: 16)); HCI address \(result.1.address)."
        print("Bluetooth initialized: device=0x\(String(result.0.deviceIdentifier, radix: 16)) address=\(result.1.address)")
      } catch {
        initializationPending = false
        statusTitle = "Bluetooth initialization failed"
        statusDetail = String(describing: error)
        print("Bluetooth initialization failed: \(String(describing: error))")
      }
    }
  }

  func inspectControllerStatus() {
    guard !initializationPending else {
      return
    }
    initializationPending = true
    statusTitle = "Reading Bluetooth status"
    statusDetail = "Reading the existing driver state without loading firmware."
    Task {
      do {
        let firmwareStatus = try await Task.detached {
          try AlfaBluetoothClient(
            transport: IOKitBluetoothControlTransport()
          ).status()
        }.value
        initializationPending = false
        statusTitle = "Bluetooth status read"
        statusDetail = Self.describe(firmwareStatus)
        print("Bluetooth status: \(Self.describe(firmwareStatus))")
      } catch {
        initializationPending = false
        statusTitle = "Bluetooth status failed"
        statusDetail = String(describing: error)
        print("Bluetooth status failed: \(String(describing: error))")
      }
    }
  }

  func inspectHciController() {
    guard !initializationPending else {
      return
    }
    initializationPending = true
    statusTitle = "Validating Bluetooth HCI"
    statusDetail = "Sending HCI Reset and reading the existing controller identity."
    Task {
      do {
        let controller = try await Task.detached {
          try AlfaBluetoothClient(
            transport: IOKitBluetoothControlTransport()
          ).initializeHci()
        }.value
        initializationPending = false
        statusTitle = "Bluetooth HCI ready"
        statusDetail = "Controller address \(controller.address)."
        print("Bluetooth HCI ready: address=\(controller.address)")
      } catch {
        initializationPending = false
        statusTitle = "Bluetooth HCI failed"
        statusDetail = String(describing: error)
        print("Bluetooth HCI failed: \(String(describing: error))")
      }
    }
  }

  func inspectDiscovery() {
    guard !initializationPending else {
      return
    }
    initializationPending = true
    statusTitle = "Scanning Bluetooth devices"
    statusDetail = "Waiting for nearby Bluetooth Low Energy advertisements."
    Task {
      do {
        let reports = try await Task.detached {
          let client = AlfaBluetoothClient(
            transport: IOKitBluetoothControlTransport()
          )
          try client.startDiscovery()
          defer { try? client.stopDiscovery() }
          for _ in 0..<20 {
            let reports = AlfaBluetoothAdvertisementParser.parse(
              event: try client.nextEvent()
            )
            if !reports.isEmpty {
              return reports
            }
          }
          return []
        }.value
        initializationPending = false
        statusTitle = "Bluetooth discovery completed"
        statusDetail = "Received \(reports.count) advertisement report(s)."
        for report in reports {
          print(
            "Bluetooth device: address=\(report.address) "
              + "name=\(report.name ?? "<unknown>") "
              + "rssi=\(report.rssi) connectable=\(report.isConnectable)"
          )
        }
        print("Bluetooth discovery completed: reports=\(reports.count)")
      } catch {
        initializationPending = false
        statusTitle = "Bluetooth discovery failed"
        statusDetail = String(describing: error)
        print("Bluetooth discovery failed: \(String(describing: error))")
      }
    }
  }

  func request(
    _ request: OSSystemExtensionRequest,
    actionForReplacingExtension existing: OSSystemExtensionProperties,
    withExtension ext: OSSystemExtensionProperties
  ) -> OSSystemExtensionRequest.ReplacementAction {
    .replace
  }

  func requestNeedsUserApproval(_ request: OSSystemExtensionRequest) {
    requestPending = true
    statusTitle = "Approval required"
    statusDetail =
      "Approve AlfaBluetoothDriver in System Settings, then return to this app."
  }

  func request(
    _ request: OSSystemExtensionRequest,
    didFinishWithResult result: OSSystemExtensionRequest.Result
  ) {
    let completedOperation = operation
    operation = nil
    requestPending = false

    switch result {
    case .completed:
      statusTitle =
        completedOperation == .activate ? "Probe activated" : "Probe removed"
      statusDetail =
        completedOperation == .activate
        ? "Unplug and reconnect the adapter when instructed, then inspect the DriverKit log."
        : "macOS completed the deactivation request."
    case .willCompleteAfterReboot:
      statusTitle = "Restart required"
      statusDetail = "macOS will finish the request after the next restart."
    @unknown default:
      statusTitle = "Request completed"
      statusDetail = "macOS returned an unrecognized completion result."
    }
  }

  func request(_ request: OSSystemExtensionRequest, didFailWithError error: Error) {
    operation = nil
    requestPending = false
    statusTitle = "Request failed"
    statusDetail = error.localizedDescription
  }

  private func submit(_ requestedOperation: Operation) {
    guard operation == nil else {
      return
    }

    operation = requestedOperation
    requestPending = true
    statusTitle =
      requestedOperation == .activate ? "Activating probe" : "Removing probe"
    statusDetail = "Waiting for macOS to process the system extension request."

    let request: OSSystemExtensionRequest
    switch requestedOperation {
    case .activate:
      request = .activationRequest(
        forExtensionWithIdentifier: bluetoothExtensionIdentifier,
        queue: .main
      )
    case .deactivate:
      request = .deactivationRequest(
        forExtensionWithIdentifier: bluetoothExtensionIdentifier,
        queue: .main
      )
    }
    request.delegate = self
    OSSystemExtensionManager.shared.submitRequest(request)
  }

  private static func describe(
    _ status: AlfaBluetoothFirmwareStatus
  ) -> String {
    "state=\(status.state) expected=\(status.expectedBytes) "
      + "received=\(status.receivedBytes) "
      + "device=0x\(String(status.deviceIdentifier, radix: 16)) "
      + "firmware=0x\(String(status.firmwareVersion, radix: 16)) "
      + "flavor=0x\(String(status.firmwareFlavor, radix: 16)) "
      + "initialization_error=\(status.initializationError)"
  }
}

private struct BluetoothProbeHostView: View {
  @ObservedObject var model: BluetoothProbeHostModel

  var body: some View {
    VStack(alignment: .leading, spacing: 22) {
      HStack(spacing: 14) {
        Image(systemName: "wave.3.right.circle")
          .font(.system(size: 28, weight: .medium))
          .foregroundStyle(Color.accentColor)
          .frame(width: 48, height: 48)
          .background(
            Color.accentColor.opacity(0.12),
            in: RoundedRectangle(cornerRadius: 12)
          )
        VStack(alignment: .leading, spacing: 3) {
          Text("Alfa Bluetooth Probe")
            .font(.title2.weight(.semibold))
          Text("Isolated DriverKit identity lab")
            .foregroundStyle(.secondary)
        }
      }

      VStack(alignment: .leading, spacing: 8) {
        Text(model.statusTitle)
          .font(.headline)
        Text(model.statusDetail)
          .foregroundStyle(.secondary)
          .fixedSize(horizontal: false, vertical: true)
      }
      .padding(16)
      .frame(maxWidth: .infinity, alignment: .leading)
      .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 14))

      Text(
        "This driver claims only USB interface 0. Firmware initialization is explicit and validates the MT7961 identity before any write. Activating a replacement can still require unplugging the composite adapter."
      )
      .font(.callout)
      .foregroundStyle(.secondary)
      .fixedSize(horizontal: false, vertical: true)

      HStack {
        Button("Activate Bluetooth Driver", action: model.activate)
          .buttonStyle(.borderedProminent)
          .disabled(model.requestPending)
        Button("Initialize Controller", action: model.initializeController)
          .buttonStyle(.bordered)
          .disabled(model.requestPending || model.initializationPending)
        Button("Deactivate Probe", action: model.deactivate)
          .buttonStyle(.bordered)
          .disabled(model.requestPending)
        Spacer()
        if model.requestPending || model.initializationPending {
          ProgressView()
            .controlSize(.small)
        }
      }
    }
    .padding(26)
    .frame(width: 620)
  }
}

@MainActor
private final class BluetoothProbeHostAppDelegate: NSObject,
  NSApplicationDelegate
{
  private let model = BluetoothProbeHostModel()
  private var window: NSWindow?

  func applicationDidFinishLaunching(_ notification: Notification) {
    let window = NSWindow(
      contentRect: NSRect(x: 0, y: 0, width: 620, height: 420),
      styleMask: [.titled, .closable, .miniaturizable],
      backing: .buffered,
      defer: false
    )
    window.title = "Alfa Bluetooth Probe"
    window.contentViewController = NSHostingController(
      rootView: BluetoothProbeHostView(model: model)
    )
    window.center()
    self.window = window
    window.makeKeyAndOrderFront(nil)
    NSApp.activate(ignoringOtherApps: true)
    activateFromCommandLineIfRequested()
  }

  private func activateFromCommandLineIfRequested() {
    if CommandLine.arguments.contains("--activate") {
      model.activate()
    }
    if CommandLine.arguments.contains("--initialize") {
      model.initializeController()
    }
    if CommandLine.arguments.contains("--status") {
      model.inspectControllerStatus()
    }
    if CommandLine.arguments.contains("--hci") {
      model.inspectHciController()
    }
    if CommandLine.arguments.contains("--scan") {
      model.inspectDiscovery()
    }
  }

  func applicationShouldTerminateAfterLastWindowClosed(
    _ sender: NSApplication
  ) -> Bool {
    true
  }
}

private let bluetoothProbeApplication = NSApplication.shared
private let bluetoothProbeDelegate = BluetoothProbeHostAppDelegate()
bluetoothProbeApplication.delegate = bluetoothProbeDelegate
bluetoothProbeApplication.setActivationPolicy(.regular)
bluetoothProbeApplication.run()
