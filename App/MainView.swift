import AppKit
import SwiftUI

private enum AlfaWorkspaceSection {
  case networks
  case bluetooth
}

struct AlfaMacDriverMainView: View {
  @ObservedObject var model: AlfaApplicationModel
  @State private var selectedSection: AlfaWorkspaceSection = .networks

  var body: some View {
    HStack(spacing: 0) {
      SidebarView(model: model, selectedSection: $selectedSection)
      Divider()
      switch selectedSection {
      case .networks:
        NetworkDashboardView(model: model)
      case .bluetooth:
        BluetoothDashboardView(model: model.bluetooth)
      }
    }
    .frame(minWidth: 1_020, minHeight: 660)
    .background(Color(nsColor: .windowBackgroundColor))
    .sheet(isPresented: $model.isConnectionSheetPresented) {
      ConnectionSheet(model: model)
    }
  }
}

private struct SidebarView: View {
  @ObservedObject var model: AlfaApplicationModel
  @Binding var selectedSection: AlfaWorkspaceSection

  var body: some View {
    VStack(alignment: .leading, spacing: 0) {
      HStack(spacing: 12) {
        Image(nsImage: NSApp.applicationIconImage)
          .resizable()
          .interpolation(.high)
          .scaledToFit()
          .frame(width: 48, height: 48)
          .clipShape(RoundedRectangle(cornerRadius: 12, style: .continuous))
        VStack(alignment: .leading, spacing: 2) {
          Text("AlfaMacDriver")
            .font(.headline.weight(.semibold))
          Text("Wireless toolkit")
            .font(.caption)
            .foregroundStyle(.secondary)
        }
      }
      .padding(.top, 26)

      Text("WORKSPACE")
        .font(.caption2.weight(.semibold))
        .foregroundStyle(.secondary)
        .padding(.top, 32)
        .padding(.bottom, 8)

      WorkspaceButton(
        title: "Networks",
        symbol: "wifi",
        selected: selectedSection == .networks
      ) {
        selectedSection = .networks
      }

      WorkspaceButton(
        title: "Bluetooth Devices",
        symbol: "wave.3.right",
        selected: selectedSection == .bluetooth
      ) {
        selectedSection = .bluetooth
      }
      .padding(.top, 4)

      Spacer(minLength: 28)

      if selectedSection == .networks {
        DriverStatusCard(model: model)
      } else {
        BluetoothDriverStatusCard(model: model.bluetooth)
      }

      if model.canReadDiagnostics {
        Button("Read Diagnostics", action: model.readDiagnostics)
          .buttonStyle(.borderless)
          .font(.caption)
          .padding(.top, 12)
          .help("Read the DriverKit diagnostic snapshot.")
      }
    }
    .padding(.horizontal, 18)
    .padding(.bottom, 20)
    .frame(width: 260, alignment: .leading)
    .background(.ultraThinMaterial)
  }
}

private struct WorkspaceButton: View {
  let title: String
  let symbol: String
  let selected: Bool
  let action: () -> Void

  var body: some View {
    Button(action: action) {
      Label(title, systemImage: symbol)
        .font(.body.weight(.medium))
        .frame(maxWidth: .infinity, alignment: .leading)
        .padding(.horizontal, 12)
        .padding(.vertical, 9)
        .background(
          selected ? Color.accentColor.opacity(0.16) : Color.clear,
          in: RoundedRectangle(cornerRadius: 9, style: .continuous)
        )
    }
    .buttonStyle(.plain)
  }
}

private struct DriverStatusCard: View {
  @ObservedObject var model: AlfaApplicationModel

  var body: some View {
    VStack(alignment: .leading, spacing: 14) {
      HStack(spacing: 8) {
        Circle()
          .fill(toneColor(model.extensionStatus.tone))
          .frame(width: 8, height: 8)
        Text(model.extensionStatus.title)
          .font(.subheadline.weight(.semibold))
      }

      Text(model.extensionStatus.detail)
        .font(.caption)
        .foregroundStyle(.secondary)
        .fixedSize(horizontal: false, vertical: true)

      HStack(spacing: 8) {
        Button("Install", action: model.installDriver)
          .buttonStyle(.borderedProminent)
          .controlSize(.small)
          .disabled(model.isExtensionRequestPending)
          .accessibilityLabel("Install Driver")
        Button("Remove", action: model.removeDriver)
          .buttonStyle(.bordered)
          .controlSize(.small)
          .disabled(model.isExtensionRequestPending)
          .accessibilityLabel("Remove Driver")
      }
    }
    .padding(14)
    .frame(maxWidth: .infinity, alignment: .leading)
    .background(cardBackground, in: RoundedRectangle(cornerRadius: 14, style: .continuous))
  }
}

private struct BluetoothDriverStatusCard: View {
  @ObservedObject var model: AlfaBluetoothModel

  @ViewBuilder
  var body: some View {
    if showsActionableStatus {
      VStack(alignment: .leading, spacing: 14) {
        HStack(spacing: 8) {
          Circle()
            .fill(toneColor(model.status.tone))
            .frame(width: 8, height: 8)
          Text(model.status.title)
            .font(.subheadline.weight(.semibold))
        }

        Text(model.status.detail)
          .font(.caption)
          .foregroundStyle(.secondary)
          .fixedSize(horizontal: false, vertical: true)

        if model.controllerInfo == nil {
          HStack(spacing: 8) {
            Button("Install", action: model.installDriver)
              .buttonStyle(.borderedProminent)
              .controlSize(.small)
              .disabled(model.isExtensionRequestPending)
            Button("Remove", action: model.removeDriver)
              .buttonStyle(.bordered)
              .controlSize(.small)
              .disabled(model.isExtensionRequestPending)
          }
        }
      }
      .padding(14)
      .frame(maxWidth: .infinity, alignment: .leading)
      .background(
        cardBackground,
        in: RoundedRectangle(cornerRadius: 14, style: .continuous)
      )
    }
  }

  private var showsActionableStatus: Bool {
    switch model.status.tone {
    case .warning, .negative:
      true
    case .neutral, .positive:
      false
    }
  }
}

private struct BluetoothDashboardView: View {
  @ObservedObject var model: AlfaBluetoothModel

  var body: some View {
    VStack(alignment: .leading, spacing: 20) {
      HStack(alignment: .top, spacing: 20) {
        VStack(alignment: .leading, spacing: 6) {
          Text("Bluetooth Devices")
            .font(.system(size: 28, weight: .bold, design: .rounded))
          Text("Nearby devices discovered through the MT7921AU Bluetooth controller.")
            .font(.subheadline)
            .foregroundStyle(.secondary)
        }
        Spacer()
        if model.isInitializing {
          ProgressView()
            .controlSize(.small)
        }
        Button(action: model.initializeController) {
          Label(
            model.controllerInfo == nil ? "Initialize" : "Reinitialize",
            systemImage: "power"
          )
        }
        .buttonStyle(.borderedProminent)
        .controlSize(.large)
        .disabled(!model.canInitialize)

        if model.isScanning {
          Button("Stop Scan", action: model.stopDiscovery)
            .buttonStyle(.bordered)
            .controlSize(.large)
        } else if model.controllerInfo != nil {
          Button("Scan", action: model.startDiscovery)
            .buttonStyle(.bordered)
            .controlSize(.large)
        }
      }

      HStack(spacing: 12) {
        MetricCard(
          title: "Devices",
          value: "\(model.devices.count)",
          symbol: "wave.3.right"
        )
        MetricCard(
          title: "Connectable",
          value: "\(model.devices.filter(\.isConnectable).count)",
          symbol: "link"
        )
        MetricCard(
          title: "Controller",
          value: model.activeConnection == nil
            ? (model.controllerInfo == nil ? "Offline" : "Ready")
            : "Connected",
          symbol: "cpu"
        )
      }

      HStack(spacing: 18) {
        VStack(spacing: 0) {
          HStack {
            Text("DEVICE")
              .frame(maxWidth: .infinity, alignment: .leading)
            Text("SIGNAL")
              .frame(width: 80, alignment: .leading)
          }
          .font(.caption2.weight(.semibold))
          .foregroundStyle(.secondary)
          .padding(.horizontal, 18)
          .padding(.vertical, 11)
          Divider()
          ZStack {
            List(selection: $model.selectedDeviceID) {
              ForEach(model.devices) { device in
                HStack(spacing: 12) {
                  Image(
                    systemName: device.isConnectable
                      ? "dot.radiowaves.left.and.right" : "wave.3.right"
                  )
                  .foregroundStyle(Color.accentColor)
                  .frame(width: 22)
                  VStack(alignment: .leading, spacing: 3) {
                    Text(device.displayName)
                      .font(.body.weight(.medium))
                    Text(device.address)
                      .font(.caption.monospaced())
                      .foregroundStyle(.secondary)
                  }
                  Spacer()
                  Text(device.signalText)
                    .font(.subheadline.monospacedDigit())
                    .frame(width: 80, alignment: .leading)
                }
                .tag(device.id)
              }
            }
            .listStyle(.inset(alternatesRowBackgrounds: true))
            .scrollContentBackground(.hidden)

            if model.devices.isEmpty {
              VStack(spacing: 10) {
                Image(
                  systemName: model.isScanning
                    ? "wave.3.right" : "antenna.radiowaves.left.and.right.slash"
                )
                .font(.system(size: 30, weight: .light))
                .foregroundStyle(.secondary)
                Text(model.isScanning ? "Listening for devices" : "No Bluetooth devices yet")
                  .font(.headline)
                Text(model.status.detail)
                  .font(.subheadline)
                  .foregroundStyle(.secondary)
                  .multilineTextAlignment(.center)
                  .frame(maxWidth: 360)
              }
              .padding(24)
            }
          }
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .background(
          cardBackground,
          in: RoundedRectangle(cornerRadius: 16, style: .continuous)
        )

        VStack(alignment: .leading, spacing: 16) {
          if let device = model.selectedDevice {
            Image(systemName: "wave.3.right.circle.fill")
              .font(.system(size: 36))
              .foregroundStyle(Color.accentColor)
            Text(device.displayName)
              .font(.title3.weight(.semibold))
            Text(device.address)
              .font(.caption.monospaced())
              .foregroundStyle(.secondary)
            Divider()
            LabeledContent("Signal", value: device.signalText)
            LabeledContent(
              "Connectable",
              value: device.isConnectable ? "Yes" : "No"
            )
            LabeledContent(
              "Transport",
              value: device.isClassic ? "Classic" : "Low Energy"
            )
            LabeledContent("Profile", value: device.profileText)
            if model.activeConnection?.address == device.address {
              LabeledContent(
                "Security",
                value: model.isPaired ? "Paired and encrypted" : "Link only"
              )
            }
            if model.isConnecting {
              HStack(spacing: 8) {
                ProgressView()
                  .controlSize(.small)
                Text("Working…")
              }
              .frame(maxWidth: .infinity, alignment: .center)
              .padding(.top, 8)
            } else if model.activeConnection?.address == device.address {
              Button("Disconnect", action: model.disconnectDevice)
                .buttonStyle(.bordered)
                .controlSize(.large)
                .frame(maxWidth: .infinity)
                .padding(.top, 8)
            } else {
              Button("Connect", action: model.connectSelectedDevice)
                .buttonStyle(.borderedProminent)
                .controlSize(.large)
                .frame(maxWidth: .infinity)
                .padding(.top, 8)
                .disabled(!model.canConnectSelectedDevice)
            }
          } else {
            Text("Device Details")
              .font(.headline)
            Text("Select a discovered Bluetooth device to inspect it.")
              .font(.subheadline)
              .foregroundStyle(.secondary)
          }
          Spacer()
          if let controller = model.controllerInfo {
            Divider()
            Text("Controller")
              .font(.caption.weight(.semibold))
              .foregroundStyle(.secondary)
            Text(controller.address)
              .font(.caption.monospaced())
          }
        }
        .padding(18)
        .frame(width: 260, alignment: .topLeading)
        .frame(maxHeight: .infinity, alignment: .topLeading)
        .background(
          cardBackground,
          in: RoundedRectangle(cornerRadius: 16, style: .continuous)
        )
      }
    }
    .padding(28)
    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
  }
}

private struct NetworkDashboardView: View {
  @ObservedObject var model: AlfaApplicationModel

  var body: some View {
    VStack(alignment: .leading, spacing: 20) {
      DashboardHeader(model: model)
      NetworkSummaryRow(summary: model.summary)
      NetworkControls(model: model)
      HStack(spacing: 18) {
        NetworkListPanel(model: model)
        NetworkInspector(
          item: model.selectedNetwork,
          connectionState: model.connectionState,
          copyBssid: model.copySelectedBssid,
          connect: model.presentConnectionSheet,
          disconnect: model.disconnectNetwork
        )
        .frame(width: 250)
      }
      DashboardFooter(model: model)
    }
    .padding(28)
    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
  }
}

private struct DashboardHeader: View {
  @ObservedObject var model: AlfaApplicationModel

  var body: some View {
    HStack(alignment: .top, spacing: 20) {
      VStack(alignment: .leading, spacing: 6) {
        Text("Nearby Networks")
          .font(.system(size: 28, weight: .bold, design: .rounded))
        Text("Passive discovery through the configured AlfaMacDriver radio.")
          .font(.subheadline)
          .foregroundStyle(.secondary)
      }

      Spacer()

      HStack(spacing: 10) {
        StatusPill(
          title: statusTitle,
          tone: model.isScanning ? .neutral : .positive
        )
        if model.isScanning {
          Button(action: model.cancelScan) {
            Label("Cancel", systemImage: "xmark")
          }
          .buttonStyle(.borderedProminent)
          .controlSize(.large)
          .help("Cancel the active scan.")
        } else {
          Button(action: model.refreshNetworks) {
            Label("Refresh", systemImage: "arrow.clockwise")
          }
          .buttonStyle(.borderedProminent)
          .controlSize(.large)
          .disabled(model.isConnecting || model.connectionState == .connected)
          .help("Scan the channels configured in the driver.")
          .accessibilityLabel("Refresh Networks")
        }
      }
    }
  }

  private var statusTitle: String {
    if model.isScanning {
      return "Scanning"
    }
    if model.connectionState == .connected {
      return "Connected"
    }
    return "Ready"
  }
}

private struct NetworkSummaryRow: View {
  let summary: AlfaNetworkSummary

  var body: some View {
    HStack(spacing: 12) {
      MetricCard(
        title: "Networks",
        value: "\(summary.networkCount)",
        symbol: "wifi"
      )
      MetricCard(
        title: "Secured",
        value: "\(summary.securedCount)",
        symbol: "lock.fill"
      )
      MetricCard(
        title: "Bands",
        value: "\(summary.bandCount)",
        symbol: "dot.radiowaves.left.and.right"
      )
      MetricCard(
        title: "Strongest",
        value: summary.strongestSignal.map { "\($0) dBm" } ?? "—",
        symbol: "chart.bar.fill"
      )
    }
  }
}

private struct MetricCard: View {
  let title: String
  let value: String
  let symbol: String

  var body: some View {
    HStack(spacing: 12) {
      Image(systemName: symbol)
        .foregroundStyle(Color.accentColor)
        .frame(width: 20)
      VStack(alignment: .leading, spacing: 2) {
        Text(value)
          .font(.headline.weight(.semibold))
        Text(title)
          .font(.caption)
          .foregroundStyle(.secondary)
      }
      Spacer(minLength: 0)
    }
    .padding(14)
    .frame(maxWidth: .infinity, alignment: .leading)
    .background(cardBackground, in: RoundedRectangle(cornerRadius: 14, style: .continuous))
  }
}

private struct NetworkControls: View {
  @ObservedObject var model: AlfaApplicationModel

  var body: some View {
    HStack(spacing: 12) {
      Label("Networks", systemImage: "list.bullet")
        .font(.headline)

      Spacer()

      Picker("Band", selection: $model.bandFilter) {
        ForEach(AlfaNetworkBandFilter.allCases) { filter in
          Text(filter.displayName).tag(filter)
        }
      }
      .labelsHidden()
      .frame(width: 130)

      TextField("Search SSID, BSSID, channel, or security", text: $model.searchText)
        .textFieldStyle(.roundedBorder)
        .frame(width: 290)
    }
  }
}

private struct NetworkListPanel: View {
  @ObservedObject var model: AlfaApplicationModel

  var body: some View {
    VStack(spacing: 0) {
      NetworkListHeader()
      Divider()
      ZStack {
        List(selection: $model.selectedNetworkID) {
          ForEach(model.filteredNetworks) { item in
            NetworkListRow(item: item)
              .tag(item.id)
          }
        }
        .listStyle(.inset(alternatesRowBackgrounds: true))
        .scrollContentBackground(.hidden)

        if model.filteredNetworks.isEmpty {
          NetworkEmptyState(model: model)
        }
      }
    }
    .frame(maxWidth: .infinity, maxHeight: .infinity)
    .background(cardBackground, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
  }
}

private struct NetworkListHeader: View {
  var body: some View {
    HStack(spacing: 12) {
      Text("NETWORK")
        .frame(maxWidth: .infinity, alignment: .leading)
      Text("SECURITY")
        .frame(width: NetworkColumnWidths.security, alignment: .leading)
      Text("CHANNEL")
        .frame(width: NetworkColumnWidths.channel, alignment: .leading)
      Text("SIGNAL")
        .frame(width: NetworkColumnWidths.signal, alignment: .leading)
    }
    .font(.caption2.weight(.semibold))
    .foregroundStyle(.secondary)
    .padding(.horizontal, 18)
    .padding(.vertical, 11)
  }
}

private struct NetworkListRow: View {
  let item: AlfaNetworkDisplayItem

  var body: some View {
    HStack(spacing: 12) {
      HStack(spacing: 10) {
        SignalIndicator(level: item.signalLevel)
          .frame(width: 22)
        VStack(alignment: .leading, spacing: 2) {
          Text(item.ssid)
            .font(.body.weight(.medium))
            .lineLimit(1)
          Text(item.bssid)
            .font(.caption.monospaced())
            .foregroundStyle(.secondary)
        }
      }
      .frame(maxWidth: .infinity, alignment: .leading)

      SecurityLabel(security: item.security)
        .frame(width: NetworkColumnWidths.security, alignment: .leading)

      Text(item.channelName)
        .font(.subheadline)
        .foregroundStyle(.secondary)
        .frame(width: NetworkColumnWidths.channel, alignment: .leading)

      VStack(alignment: .leading, spacing: 3) {
        Text(item.signalName)
          .font(.subheadline.weight(.medium))
        Text(item.signalQualityName)
          .font(.caption2)
          .foregroundStyle(.secondary)
      }
      .frame(width: NetworkColumnWidths.signal, alignment: .leading)
    }
    .padding(.horizontal, 12)
    .padding(.vertical, 6)
  }
}

private struct NetworkEmptyState: View {
  @ObservedObject var model: AlfaApplicationModel

  var body: some View {
    VStack(spacing: 10) {
      Image(systemName: model.isScanning ? "dot.radiowaves.left.and.right" : "wifi.slash")
        .font(.system(size: 30, weight: .light))
        .foregroundStyle(.secondary)
      Text(emptyTitle)
        .font(.headline)
      Text(emptyDetail)
        .font(.subheadline)
        .foregroundStyle(.secondary)
        .multilineTextAlignment(.center)
        .frame(maxWidth: 320)
    }
    .padding(24)
    .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
  }

  private var emptyTitle: String {
    if model.isScanning {
      return "Scanning configured channels"
    }
    if model.scanError != nil {
      return "Scanner unavailable"
    }
    if !model.searchText.isEmpty || model.bandFilter != .all {
      return "No matching networks"
    }
    return "Ready to scan"
  }

  private var emptyDetail: String {
    if let scanError = model.scanError {
      return scanError
    }
    if model.isScanning {
      return model.scanStatus
    }
    if !model.searchText.isEmpty || model.bandFilter != .all {
      return "Change the search or band filter to show more results."
    }
    return "Select Refresh to scan the channels configured in the driver."
  }
}

private struct NetworkInspector: View {
  let item: AlfaNetworkDisplayItem?
  let connectionState: AlfaConnectionState
  let copyBssid: () -> Void
  let connect: () -> Void
  let disconnect: () -> Void

  var body: some View {
    Group {
      if let item {
        VStack(alignment: .leading, spacing: 14) {
          ScrollView {
            VStack(alignment: .leading, spacing: 18) {
              HStack(alignment: .top) {
                VStack(alignment: .leading, spacing: 6) {
                  Text(item.ssid)
                    .font(.title3.weight(.semibold))
                    .lineLimit(2)
                  SecurityLabel(security: item.security)
                }
                Spacer()
                SignalIndicator(level: item.signalLevel)
                  .frame(width: 30, height: 30)
              }

              Divider()

              InspectorField(label: "BSSID", value: item.bssid, monospaced: true)
              InspectorField(
                label: "Signal", value: "\(item.signalName) · \(item.signalQualityName)")
              InspectorField(label: "Channel", value: item.channelName)
              InspectorField(label: "Security", value: item.securityName)
              if connectionState == .connected {
                InspectorField(label: "Connection", value: "Connected")
              }
              InspectorField(label: "Observations", value: "\(item.observationCount)")
              InspectorField(
                label: "Frame source", value: item.probeResponse ? "Probe Response" : "Beacon")
              InspectorField(label: "Beacon interval", value: "\(item.beaconInterval) TU")
            }
            .frame(maxWidth: .infinity, alignment: .leading)
          }

          Button(action: copyBssid) {
            Label("Copy BSSID", systemImage: "doc.on.doc")
              .frame(maxWidth: .infinity)
          }
          .buttonStyle(.bordered)

          Button(action: connectionState == .connected ? disconnect : connect) {
            Label(
              connectionState == .connected ? "Disconnect" : "Connect",
              systemImage: connectionState == .connected ? "wifi.slash" : "link"
            )
            .frame(maxWidth: .infinity)
          }
          .buttonStyle(.borderedProminent)
          .disabled(connectionState != .connected && !canConnect)
        }
      } else {
        VStack(spacing: 12) {
          Image(systemName: "wifi")
            .font(.system(size: 28, weight: .light))
            .foregroundStyle(.secondary)
          Text("Select a network")
            .font(.headline)
          Text("Choose a discovered network to inspect its radio and security details.")
            .font(.subheadline)
            .foregroundStyle(.secondary)
            .multilineTextAlignment(.center)
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .padding(24)
      }
    }
    .padding(18)
    .frame(maxHeight: .infinity, alignment: .topLeading)
    .background(cardBackground, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
  }

  private var canConnect: Bool {
    item != nil
  }

}

private struct ConnectionSheet: View {
  @ObservedObject var model: AlfaApplicationModel

  var body: some View {
    VStack(alignment: .leading, spacing: 20) {
      HStack(alignment: .top, spacing: 14) {
        Image(systemName: "wifi")
          .font(.system(size: 28, weight: .medium))
          .foregroundStyle(Color.accentColor)
          .frame(width: 42, height: 42)
          .background(
            Color.accentColor.opacity(0.12),
            in: RoundedRectangle(cornerRadius: 11, style: .continuous)
          )
        VStack(alignment: .leading, spacing: 4) {
          Text("Connect to Network")
            .font(.title2.weight(.semibold))
          Text(model.selectedNetwork?.ssid ?? "Selected network")
            .font(.subheadline)
            .foregroundStyle(.secondary)
        }
        Spacer()
      }

      if let network = model.selectedNetwork {
        HStack(spacing: 16) {
          ConnectionDetail(label: "Security", value: network.securityName)
          ConnectionDetail(label: "Channel", value: network.channelName)
          ConnectionDetail(label: "Signal", value: network.signalName)
        }
      }

      VStack(alignment: .leading, spacing: 8) {
        Text("Password")
          .font(.subheadline.weight(.medium))
        SecureField(
          "8–63 characters",
          text: $model.connectionPassword
        )
        .textFieldStyle(.roundedBorder)
        .disabled(!model.isManagedConnectionAvailable || model.isConnecting)

        Toggle(
          "Remember this network in Keychain",
          isOn: $model.rememberConnectionCredential
        )
        .disabled(!model.isManagedConnectionAvailable || model.isConnecting)
      }

      HStack(alignment: .top, spacing: 9) {
        if model.isConnecting {
          ProgressView()
            .controlSize(.small)
        } else {
          Image(
            systemName: model.isManagedConnectionAvailable
              ? "lock.shield.fill"
              : "exclamationmark.triangle.fill"
          )
        }
        Text(model.connectionMessage)
          .fixedSize(horizontal: false, vertical: true)
      }
      .font(.caption)
      .foregroundStyle(
        model.isManagedConnectionAvailable ? Color.secondary : Color.orange
      )

      HStack {
        if !model.connectionDiagnostics.isEmpty {
          Button(
            "Copy Diagnostics",
            action: model.copyConnectionDiagnostics
          )
          .buttonStyle(.borderless)
        }
        Button("Forget Saved Password", action: model.forgetSelectedCredential)
          .buttonStyle(.borderless)
          .disabled(model.isConnecting)
        Spacer()
        if model.isConnecting || model.connectionState == .connected {
          Button(
            model.isConnecting ? "Cancel Connection" : "Disconnect",
            action: model.disconnectNetwork
          )
          .buttonStyle(.borderedProminent)
        } else {
          Button("Cancel", action: model.dismissConnectionSheet)
            .keyboardShortcut(.cancelAction)
          Button("Connect", action: model.submitConnection)
            .buttonStyle(.borderedProminent)
            .keyboardShortcut(.defaultAction)
            .disabled(!model.canSubmitConnection)
        }
      }
    }
    .padding(24)
    .frame(width: 520)
  }
}

private struct ConnectionDetail: View {
  let label: String
  let value: String

  var body: some View {
    VStack(alignment: .leading, spacing: 3) {
      Text(label.uppercased())
        .font(.caption2.weight(.semibold))
        .foregroundStyle(.secondary)
      Text(value)
        .font(.subheadline)
        .lineLimit(1)
    }
    .frame(maxWidth: .infinity, alignment: .leading)
  }
}

private struct InspectorField: View {
  let label: String
  let value: String
  var monospaced = false

  var body: some View {
    VStack(alignment: .leading, spacing: 3) {
      Text(label.uppercased())
        .font(.caption2.weight(.semibold))
        .foregroundStyle(.secondary)
      Text(value)
        .font(monospaced ? .subheadline.monospaced() : .subheadline)
        .textSelection(.enabled)
    }
  }
}

private struct DashboardFooter: View {
  @ObservedObject var model: AlfaApplicationModel

  var body: some View {
    HStack(spacing: 8) {
      if model.isScanning {
        ProgressView()
          .controlSize(.small)
      }
      Text(model.scanStatus)
        .font(.caption)
        .foregroundStyle(.secondary)
        .lineLimit(1)
      Spacer()
      if let lastScanDate = model.lastScanDate {
        Text("Updated \(lastScanDate.formatted(date: .omitted, time: .shortened))")
          .font(.caption)
          .foregroundStyle(.secondary)
      }
    }
  }
}

private struct SecurityLabel: View {
  let security: AlfaNetworkSecurity

  var body: some View {
    Text(security.displayName)
      .font(.caption.weight(.medium))
      .foregroundStyle(security.isSecured ? Color.primary : Color.green)
      .lineLimit(1)
  }
}

private struct SignalIndicator: View {
  let level: Int

  var body: some View {
    HStack(alignment: .bottom, spacing: 2) {
      ForEach(1...4, id: \.self) { index in
        Capsule(style: .continuous)
          .fill(index <= level ? Color.accentColor : Color.secondary.opacity(0.25))
          .frame(width: 4, height: CGFloat(5 + index * 4))
      }
    }
  }
}

private struct StatusPill: View {
  let title: String
  let tone: AlfaStatusTone

  var body: some View {
    HStack(spacing: 6) {
      Circle()
        .fill(toneColor(tone))
        .frame(width: 7, height: 7)
      Text(title)
        .font(.caption.weight(.medium))
    }
    .padding(.horizontal, 10)
    .padding(.vertical, 6)
    .background(toneColor(tone).opacity(0.12), in: Capsule())
  }
}

private let cardBackground = Color(nsColor: .controlBackgroundColor).opacity(0.78)

private enum NetworkColumnWidths {
  static let security: CGFloat = 96
  static let channel: CGFloat = 82
  static let signal: CGFloat = 76
}

private func toneColor(_ tone: AlfaStatusTone) -> Color {
  switch tone {
  case .neutral:
    .secondary
  case .positive:
    .green
  case .warning:
    .orange
  case .negative:
    .red
  }
}
