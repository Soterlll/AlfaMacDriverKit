import AppKit
import SwiftUI

if AlfaWlanCLI.recognizes(CommandLine.arguments) {
  AlfaWlanCLI.runAndExit(CommandLine.arguments)
}

@MainActor
final class AppDelegate: NSObject, NSApplicationDelegate, NSWindowDelegate {
  private let model = AlfaApplicationModel()
  private var window: NSWindow?
  private var statusItem: NSStatusItem?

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
    window.isReleasedWhenClosed = false
    installStatusItem()
    self.window = window
    window.makeKeyAndOrderFront(nil)
    NSApp.activate(ignoringOtherApps: true)
    model.startNetworkDiscovery()
    model.startAutoConnect()
    model.bluetooth.refreshStatus()
  }

  func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
    false
  }

  func applicationShouldHandleReopen(
    _ sender: NSApplication,
    hasVisibleWindows flag: Bool
  ) -> Bool {
    showWindow()
    return true
  }

  private func installStatusItem() {
    let item = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)
    item.button?.image = NSImage(
      systemSymbolName: "wifi",
      accessibilityDescription: "AlfaMacDriver"
    )
    let menu = NSMenu()
    let open = NSMenuItem(
      title: "Open AlfaMacDriver", action: #selector(showWindow), keyEquivalent: "")
    open.target = self
    menu.addItem(open)
    let disconnect = NSMenuItem(
      title: "Disconnect", action: #selector(disconnect), keyEquivalent: "")
    disconnect.target = self
    menu.addItem(disconnect)
    menu.addItem(.separator())
    let quit = NSMenuItem(
      title: "Quit", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
    quit.target = NSApp
    menu.addItem(quit)
    item.menu = menu
    statusItem = item
  }

  @objc private func showWindow() {
    NSApp.setActivationPolicy(.regular)
    window?.makeKeyAndOrderFront(nil)
    NSApp.activate(ignoringOtherApps: true)
  }

  @objc private func disconnect() {
    model.disconnectNetwork()
  }

  func applicationShouldTerminate(_ sender: NSApplication) -> NSApplication.TerminateReply {
    model.canTerminateApplication() ? .terminateNow : .terminateCancel
  }

  func windowShouldClose(_ sender: NSWindow) -> Bool {
    // Closing the window keeps the app running in the menu bar.
    sender.orderOut(nil)
    NSApp.setActivationPolicy(.accessory)
    return false
  }
}

let application = NSApplication.shared
let delegate = AppDelegate()
application.delegate = delegate
application.setActivationPolicy(.regular)
application.run()
