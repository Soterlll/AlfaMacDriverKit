import AppKit
import Combine
import SwiftUI
@preconcurrency import SystemExtensions

private let probeExtensionIdentifier =
  "com.MohallabKanan.AlfaMacDriver.AlfaEthernetProbe"

@MainActor
private final class ProbeHostModel: NSObject, ObservableObject,
  @preconcurrency OSSystemExtensionRequestDelegate
{
  private enum Operation {
    case activate
    case deactivate
  }

  @Published private(set) var statusTitle = "Ready for runtime validation"
  @Published private(set) var statusDetail =
    "Activation is manual. No system extension request is submitted at launch."
  @Published private(set) var requestPending = false

  private var operation: Operation?

  func activate() {
    submit(.activate)
  }

  func deactivate() {
    submit(.deactivate)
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
      "Approve AlfaEthernetProbe in System Settings, then return to this lab app."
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
        ? "Check ifconfig and IORegistry for the isolated Ethernet interface."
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
        forExtensionWithIdentifier: probeExtensionIdentifier,
        queue: .main
      )
    case .deactivate:
      request = .deactivationRequest(
        forExtensionWithIdentifier: probeExtensionIdentifier,
        queue: .main
      )
    }
    request.delegate = self
    OSSystemExtensionManager.shared.submitRequest(request)
  }
}

private struct ProbeHostView: View {
  @ObservedObject var model: ProbeHostModel

  var body: some View {
    VStack(alignment: .leading, spacing: 22) {
      HStack(spacing: 14) {
        Image(systemName: "network")
          .font(.system(size: 28, weight: .medium))
          .foregroundStyle(Color.accentColor)
          .frame(width: 48, height: 48)
          .background(Color.accentColor.opacity(0.12), in: RoundedRectangle(cornerRadius: 12))
        VStack(alignment: .leading, spacing: 3) {
          Text("Alfa Ethernet Probe")
            .font(.title2.weight(.semibold))
          Text("Isolated NetworkingDriverKit runtime lab")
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
        "The probe is separate from AlfaMacDriver. Activate it only on an isolated development Mac, then verify interface publication, loopback traffic, stop, sleep, and wake."
      )
      .font(.callout)
      .foregroundStyle(.secondary)
      .fixedSize(horizontal: false, vertical: true)

      HStack {
        Button("Activate Probe", action: model.activate)
          .buttonStyle(.borderedProminent)
          .disabled(model.requestPending)
        Button("Deactivate Probe", action: model.deactivate)
          .buttonStyle(.bordered)
          .disabled(model.requestPending)
        Spacer()
        if model.requestPending {
          ProgressView()
            .controlSize(.small)
        }
      }
    }
    .padding(26)
    .frame(width: 560)
  }
}

@MainActor
private final class ProbeHostAppDelegate: NSObject, NSApplicationDelegate {
  private let model = ProbeHostModel()
  private var window: NSWindow?

  func applicationDidFinishLaunching(_ notification: Notification) {
    let window = NSWindow(
      contentRect: NSRect(x: 0, y: 0, width: 560, height: 390),
      styleMask: [.titled, .closable, .miniaturizable],
      backing: .buffered,
      defer: false
    )
    window.title = "Alfa Ethernet Probe"
    window.contentViewController = NSHostingController(
      rootView: ProbeHostView(model: model)
    )
    window.center()
    self.window = window
    window.makeKeyAndOrderFront(nil)
    NSApp.activate(ignoringOtherApps: true)
  }

  func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
    true
  }
}

private let probeHostApplication = NSApplication.shared
private let probeHostDelegate = ProbeHostAppDelegate()
probeHostApplication.delegate = probeHostDelegate
probeHostApplication.setActivationPolicy(.regular)
probeHostApplication.run()
