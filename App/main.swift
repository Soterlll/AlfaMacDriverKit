import AppKit
import SwiftUI

if AlfaWlanCLI.recognizes(CommandLine.arguments) {
  AlfaWlanCLI.runAndExit(CommandLine.arguments)
}

@MainActor
final class AppDelegate: NSObject, NSApplicationDelegate, NSWindowDelegate {
  private let model = AlfaApplicationModel()
  private var window: NSWindow?

  func applicationDidFinishLaunching(_ notification: Notification) {
    let window = NSWindow(
      contentRect: NSRect(x: 0, y: 0, width: 1_180, height: 760),
      styleMask: [.titled, .closable, .miniaturizable, .resizable, .fullSizeContentView],
      backing: .buffered,
      defer: false
    )
    window.title = "AlfaMacDriver"
    window.titleVisibility = .hidden
    window.titlebarAppearsTransparent = true
    window.toolbarStyle = .unifiedCompact
    let hostingController = NSHostingController(
      rootView: AlfaMacDriverMainView(model: model)
    )
    hostingController.sizingOptions = []
    window.contentViewController = hostingController
    window.minSize = NSSize(width: 1_020, height: 660)
    window.setContentSize(NSSize(width: 1_180, height: 760))
    window.center()
    window.delegate = self
    self.window = window
    window.makeKeyAndOrderFront(nil)
    NSApp.activate(ignoringOtherApps: true)
    model.startNetworkDiscovery()
    model.bluetooth.refreshStatus()
  }

  func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
    true
  }

  func applicationShouldTerminate(_ sender: NSApplication) -> NSApplication.TerminateReply {
    model.canTerminateApplication() ? .terminateNow : .terminateCancel
  }

  func windowShouldClose(_ sender: NSWindow) -> Bool {
    model.canTerminateApplication()
  }
}

let application = NSApplication.shared
let delegate = AppDelegate()
application.delegate = delegate
application.setActivationPolicy(.regular)
application.run()
