import Darwin
import Foundation
import IOKit

private enum CLIError: Error, CustomStringConvertible {
  case usage(String)
  case invalidValue(String)
  case outputExists(String)
  case unsafeFirmwareLoad(DiagnosticReadiness)
  case txStatusTimeout(packetIdentifier: UInt8, milliseconds: Int)

  var description: String {
    switch self {
    case .usage(let message), .invalidValue(let message):
      return message
    case .outputExists(let path):
      return "Output already exists; pass --force to replace it: \(path)"
    case .unsafeFirmwareLoad(let readiness):
      return "Firmware loading refused by the diagnostic safety gate "
        + "(readiness: \(DiagnosticSnapshotPresenter.readinessName(readiness)))."
    case .txStatusTimeout(let packetIdentifier, let milliseconds):
      return "No fresh TX status for PID \(packetIdentifier) within "
        + "\(milliseconds) ms; USB submission may still have completed."
    }
  }
}

private struct CLIArguments {
  let command: String
  private let values: [String: String]
  private let flags: Set<String>

  init(_ arguments: [String]) throws {
    guard arguments.count >= 2 else {
      throw CLIError.usage(Self.help)
    }
    let requestedCommand = arguments[1]
    command =
      (requestedCommand == "--help" || requestedCommand == "-h")
      ? "help"
      : requestedCommand
    var parsedValues: [String: String] = [:]
    var parsedFlags = Set<String>()
    var index = 2
    while index < arguments.count {
      let key = arguments[index]
      guard key.hasPrefix("--") else {
        throw CLIError.usage("Unexpected argument: \(key)\n\n\(Self.help)")
      }
      if index + 1 < arguments.count,
        !arguments[index + 1].hasPrefix("--")
      {
        parsedValues[key] = arguments[index + 1]
        index += 2
      } else {
        parsedFlags.insert(key)
        index += 1
      }
    }
    values = parsedValues
    flags = parsedFlags
  }

  func value(_ name: String) -> String? {
    values["--\(name)"]
  }

  func require(_ name: String) throws -> String {
    guard let value = value(name) else {
      throw CLIError.usage("Missing required option: --\(name)")
    }
    return value
  }

  func has(_ name: String) -> Bool {
    flags.contains("--\(name)")
  }

  static let help = """
    alfa-wlan — MT7921AU monitor and injection control

    Logical interface: wlan1

    Commands:
      interface
      diagnostics [--json]
      status
      channels [--json]
      station-capabilities [--json]
      station-status [--json]
      rx-phy-diagnostics [--json]
      station-bss-rlm-diagnostics [--json]
      station-channel-command-diagnostics [--json]
      block-ack-diagnostics [--json]
      tx-status --pid N [--json]
      station-disconnect
      firmware-load --patch FILE --ram FILE
      firmware-adopt
      radio-init --mac XX:XX:XX:XX:XX:XX --country DE
        --channels 2:1,2:6,5:36 --initial 2:6
        [--inject-channels 2:1,2:6,5:36]
      monitor-on
      monitor-off
      set-channel --channel 5:36
      scan [--channels 2:1,2:6,5:36] [--dwell-ms 250] [--json]
      capture (--output FILE | --stdout) [--format pcapng|pcap]
        [--count N] [--force]
      inject --file RAW_80211_FRAME --channel 2:6
        --mode cck --rate 0 [--nss 1] [--pid 3] [--ack]
        [--wait-status-ms N] --authorized

    Bands use 2, 5, or 6. Injection is limited by the channel permissions
    supplied during radio-init and is currently blocked on DFS and 6 GHz.
    """
}

enum AlfaCaptureTimestamp {
  static func epochMicroseconds(
    completionAbsoluteTime: UInt64,
    nowAbsoluteTime: UInt64,
    nowEpochMicroseconds: UInt64,
    timebaseNumerator: UInt64,
    timebaseDenominator: UInt64
  ) -> UInt64 {
    guard completionAbsoluteTime != 0,
      completionAbsoluteTime <= nowAbsoluteTime,
      timebaseNumerator != 0,
      timebaseDenominator != 0
    else {
      return nowEpochMicroseconds
    }

    let elapsedTicks = nowAbsoluteTime - completionAbsoluteTime
    let product = elapsedTicks.multipliedReportingOverflow(
      by: timebaseNumerator
    )
    guard !product.overflow else {
      return nowEpochMicroseconds
    }
    let elapsedMicroseconds =
      (product.partialValue / timebaseDenominator) / 1_000
    guard elapsedMicroseconds <= nowEpochMicroseconds else {
      return nowEpochMicroseconds
    }
    return nowEpochMicroseconds - elapsedMicroseconds
  }

  static func epochMicroseconds(
    completionAbsoluteTime: UInt64
  ) -> UInt64 {
    let nowEpochMicroseconds = UInt64(
      Date().timeIntervalSince1970 * 1_000_000.0
    )
    var timebase = mach_timebase_info_data_t()
    guard mach_timebase_info(&timebase) == KERN_SUCCESS else {
      return nowEpochMicroseconds
    }
    return epochMicroseconds(
      completionAbsoluteTime: completionAbsoluteTime,
      nowAbsoluteTime: mach_absolute_time(),
      nowEpochMicroseconds: nowEpochMicroseconds,
      timebaseNumerator: UInt64(timebase.numer),
      timebaseDenominator: UInt64(timebase.denom)
    )
  }
}

enum CLI {
  static func run(_ arguments: [String]) throws {
    try run(
      arguments,
      transport: IOKitFirmwareControlTransport()
    )
  }

  static func run(
    _ arguments: [String],
    transport: any AlfaFirmwareControlTransport
  ) throws {
    let options = try CLIArguments(arguments)
    if options.command == "help" || options.has("help") {
      print(CLIArguments.help)
      return
    }
    if options.command == "interface" {
      print("wlan1")
      return
    }

    let firmware = AlfaFirmwareClient(transport: transport)
    let radio = AlfaRadioClient(transport: transport)
    let station = AlfaStationClient(transport: transport)
    let capture = AlfaCaptureClient(transport: transport)
    let injection = AlfaInjectionClient(transport: transport)

    switch options.command {
    case "diagnostics":
      try printDiagnostics(options: options, transport: transport)
    case "status":
      try printStatus(
        firmware: firmware,
        radio: radio,
        capture: capture,
        injection: injection,
        station: station
      )
    case "channels":
      try printChannels(options: options, radio: radio)
    case "station-capabilities":
      try printStationCapabilities(
        options: options,
        station: station
      )
    case "station-status":
      try printStationStatus(
        options: options,
        station: station
      )
    case "rx-phy-diagnostics":
      try printRxPhyDiagnostics(options: options, capture: capture)
    case "station-bss-rlm-diagnostics":
      try printStationBssRlmDiagnostics(options: options, capture: capture)
    case "station-channel-command-diagnostics":
      try printStationChannelCommandDiagnostics(
        options: options,
        capture: capture
      )
    case "block-ack-diagnostics":
      try printBlockAckDiagnostics(options: options, capture: capture)
    case "tx-status":
      try printTxStatus(
        options: options,
        injection: injection
      )
    case "station-disconnect":
      try station.disconnect()
      print("Station disconnected.")
    case "firmware-load":
      try requireSafeFirmwareLoad(transport: transport)
      let patch = try Data(contentsOf: URL(fileURLWithPath: options.require("patch")))
      let ram = try Data(contentsOf: URL(fileURLWithPath: options.require("ram")))
      try firmware.load(romPatch: patch, wmRam: ram)
      print("Firmware initialized.")
    case "firmware-adopt":
      try firmware.adoptRunningFirmware()
      print("Running firmware adopted.")
    case "radio-init":
      let channels = try parseChannels(options.require("channels"))
      let injectionChannels = try Set(
        parseChannels(options.value("inject-channels") ?? "")
      )
      try radio.initialize(
        macAddress: parseMac(try options.require("mac")),
        txAntennaMask: parseUInt8(options.value("tx-mask") ?? "3"),
        rxAntennaMask: parseUInt8(options.value("rx-mask") ?? "3"),
        countryCode: try options.require("country"),
        allowedChannels: channels,
        injectionChannels: injectionChannels,
        initialChannel: try parseChannel(options.require("initial"))
      )
      print("Radio initialized as wlan1.")
    case "monitor-on":
      try radio.enableMonitor()
      print("wlan1 monitor mode enabled.")
    case "monitor-off":
      try radio.disableMonitor()
      print("wlan1 monitor mode disabled.")
    case "set-channel":
      let channel = try parseChannel(options.require("channel"))
      try radio.setChannel(channel)
      print("wlan1 channel set to \(bandName(channel.band)):\(channel.number).")
    case "scan":
      try scan(options: options, radio: radio, capture: capture)
    case "capture":
      try capturePackets(options: options, capture: capture)
    case "inject":
      try injectFrame(options: options, injection: injection)
    default:
      throw CLIError.usage(
        "Unknown command: \(options.command)\n\n\(CLIArguments.help)"
      )
    }
  }

  private static func printDiagnostics(
    options: CLIArguments,
    transport: any AlfaFirmwareControlTransport
  ) throws {
    let data = try transport.call(
      selector: 0,
      input: Data(),
      outputSize: DiagnosticSnapshotDecoder.wireSize
    )
    let snapshot = try DiagnosticSnapshotDecoder.decode(data)
    let presentation = DiagnosticSnapshotPresenter.present(snapshot)
    let readiness = DiagnosticSnapshotPresenter.readinessName(
      snapshot.readiness
    )
    let flags = DiagnosticSnapshotPresenter.flagNames(snapshot.flags)

    if options.has("json") {
      let object: [String: Any] = [
        "interface": "wlan1",
        "chip_identifier": DiagnosticSnapshotPresenter.hex(
          snapshot.chipIdentifier
        ),
        "hardware_revision": DiagnosticSnapshotPresenter.hex(
          snapshot.hardwareRevision
        ),
        "dma_global_configuration": DiagnosticSnapshotPresenter.hex(
          snapshot.dmaGlobalConfiguration
        ),
        "dma_host_configuration": DiagnosticSnapshotPresenter.hex(
          snapshot.dmaHostConfiguration
        ),
        "udma_wireless_configuration": DiagnosticSnapshotPresenter.hex(
          snapshot.udmaWirelessConfiguration
        ),
        "dma_dummy_control": DiagnosticSnapshotPresenter.hex(
          snapshot.dmaDummyControl
        ),
        "readiness": readiness,
        "flags": flags,
        "flags_raw": snapshot.flags.rawValue,
        "requires_attention": presentation.requiresAttention,
        "safe_for_dma_configuration": snapshot.flags.contains(
          .safeForDmaConfiguration
        ),
      ]
      let output = try JSONSerialization.data(
        withJSONObject: object,
        options: [.prettyPrinted, .sortedKeys]
      )
      FileHandle.standardOutput.write(output)
      FileHandle.standardOutput.write(Data([0x0a]))
      return
    }

    print("interface=wlan1")
    print("readiness=\(readiness)")
    print("requires_attention=\(presentation.requiresAttention)")
    print(
      "safe_for_dma_configuration="
        + "\(snapshot.flags.contains(.safeForDmaConfiguration))"
    )
    print(
      "chip_identifier="
        + "\(DiagnosticSnapshotPresenter.hex(snapshot.chipIdentifier))"
    )
    print(
      "hardware_revision="
        + "\(DiagnosticSnapshotPresenter.hex(snapshot.hardwareRevision))"
    )
    print(
      "dma_global_configuration="
        + "\(DiagnosticSnapshotPresenter.hex(snapshot.dmaGlobalConfiguration))"
    )
    print(
      "dma_host_configuration="
        + "\(DiagnosticSnapshotPresenter.hex(snapshot.dmaHostConfiguration))"
    )
    print(
      "udma_wireless_configuration="
        + "\(DiagnosticSnapshotPresenter.hex(snapshot.udmaWirelessConfiguration))"
    )
    print(
      "dma_dummy_control="
        + "\(DiagnosticSnapshotPresenter.hex(snapshot.dmaDummyControl))"
    )
    print("flags=\(flags.isEmpty ? "none" : flags.joined(separator: ","))")
  }

  private static func requireSafeFirmwareLoad(
    transport: any AlfaFirmwareControlTransport
  ) throws {
    let data = try transport.call(
      selector: 0,
      input: Data(),
      outputSize: DiagnosticSnapshotDecoder.wireSize
    )
    let snapshot = try DiagnosticSnapshotDecoder.decode(data)
    guard snapshot.flags.contains(.safeForDmaConfiguration) else {
      throw CLIError.unsafeFirmwareLoad(snapshot.readiness)
    }
  }

  private static func printStatus(
    firmware: AlfaFirmwareClient,
    radio: AlfaRadioClient,
    capture: AlfaCaptureClient,
    injection: AlfaInjectionClient,
    station: AlfaStationClient
  ) throws {
    let firmwareStatus = try firmware.status()
    let radioStatus = try radio.status()
    let captureStatus = try capture.statistics()
    let injectionStatus = try injection.statistics()
    let dataPathStatus = try station.dataPathDiagnostics()
    print("interface=wlan1")
    print("firmware=\(firmwareStatus.state)")
    print(
      "firmware_patch_bytes="
        + "\(firmwareStatus.receivedPatchBytes)/\(firmwareStatus.expectedPatchBytes)"
    )
    print(
      "firmware_ram_bytes="
        + "\(firmwareStatus.receivedRamBytes)/\(firmwareStatus.expectedRamBytes)"
    )
    print("firmware_phase=\(firmwareStatus.initializationPhase)")
    print("firmware_error=\(firmwareStatus.initializationError)")
    print("radio=\(radioStatus.state)")
    print(
      "channel=\(bandName(radioStatus.channel.band)):\(radioStatus.channel.number)"
    )
    print("captured_frames=\(captureStatus.frames)")
    print("rx_transfers=\(captureStatus.transfers)")
    print("rx_mcu_events=\(captureStatus.mcuEvents)")
    print("rx_tx_statuses=\(captureStatus.receivedTxStatuses)")
    print(
      "rx_last_tx_status_word="
        + String(format: "0x%016llx", captureStatus.lastTxStatusWord)
    )
    print("rx_malformed_transfers=\(captureStatus.malformedTransfers)")
    print("rx_incomplete_transfers=\(captureStatus.incompleteTransfers)")
    print("rx_last_io_error=\(captureStatus.lastIoError)")
    print("dropped_capture_frames=\(captureStatus.droppedCapturePackets)")
    print("injection_submissions=\(injectionStatus.submissions)")
    print("injection_failures=\(injectionStatus.failures)")
    print("tx_usb_submitted=\(dataPathStatus.submittedTransfers)")
    print("tx_usb_completed=\(dataPathStatus.completedTransfers)")
    print("tx_usb_failed=\(dataPathStatus.failedTransfers)")
    print(
      "tx_usb_last_error="
        + String(format: "0x%08x", dataPathStatus.lastCompletionError)
    )
    print("tx_usb_last_expected=\(dataPathStatus.lastExpectedBytes)")
    print("tx_usb_last_actual=\(dataPathStatus.lastActualBytes)")
    print("tx_usb_last_slot=\(dataPathStatus.lastFailedSlot)")
    print("tx_usb_active_slot=\(dataPathStatus.activeSlot)")
    print("tx_usb_active=\(dataPathStatus.activeTransferCount)")
    print("tx_usb_pending=\(dataPathStatus.pendingCount)")
    print("tx_usb_peak_active=\(dataPathStatus.peakActiveTransferCount)")
    print("tx_usb_peak_pending=\(dataPathStatus.peakPendingCount)")
    print("tx_usb_no_buffer=\(dataPathStatus.noBufferRejections)")
    print("tx_usb_max_concurrent=\(dataPathStatus.maximumConcurrentTransfers)")
    print("tx_usb_flags=\(dataPathStatus.flags)")
  }

  private static func printChannels(
    options: CLIArguments,
    radio: AlfaRadioClient
  ) throws {
    let permissions = try radio.channelPermissions()
    if options.has("json") {
      let objects: [[String: Any]] = permissions.map { permission in
        [
          "interface": "wlan1",
          "band": bandToken(permission.channel.band),
          "channel": permission.channel.number,
          "injection": permission.injectionAllowed,
        ]
      }
      let data = try JSONSerialization.data(
        withJSONObject: objects,
        options: [.prettyPrinted, .sortedKeys]
      )
      FileHandle.standardOutput.write(data)
      FileHandle.standardOutput.write(Data([0x0a]))
      return
    }
    for permission in permissions {
      let mode = permission.injectionAllowed ? "capture+inject" : "capture"
      print(
        "\(bandToken(permission.channel.band)):" + "\(permission.channel.number)\t\(mode)"
      )
    }
  }

  private static func printStationCapabilities(
    options: CLIArguments,
    station: AlfaStationClient
  ) throws {
    let snapshot = try station.capabilities()
    let implemented = stationCapabilityNames(snapshot.implemented)
    let planned = stationCapabilityNames(snapshot.planned)

    if options.has("json") {
      let object: [String: Any] = [
        "interface": "wlan1",
        "connection_state": stationStateName(snapshot.connectionState),
        "implemented": implemented,
        "planned": planned,
        "minimum_station_protocol_version":
          snapshot.minimumStationProtocolVersion,
        "maximum_station_protocol_version":
          snapshot.maximumStationProtocolVersion,
        "managed_connection_ready": snapshot.supportsManagedConnection,
      ]
      let data = try JSONSerialization.data(
        withJSONObject: object,
        options: [.prettyPrinted, .sortedKeys]
      )
      FileHandle.standardOutput.write(data)
      FileHandle.standardOutput.write(Data([0x0a]))
      return
    }

    print("interface=wlan1")
    print("connection_state=\(stationStateName(snapshot.connectionState))")
    print(
      "implemented="
        + "\(implemented.isEmpty ? "none" : implemented.joined(separator: ","))"
    )
    print(
      "planned="
        + "\(planned.isEmpty ? "none" : planned.joined(separator: ","))"
    )
    print(
      "station_protocol="
        + "\(snapshot.minimumStationProtocolVersion)-"
        + "\(snapshot.maximumStationProtocolVersion)"
    )
    print("managed_connection_ready=\(snapshot.supportsManagedConnection)")
  }

  private static func printStationStatus(
    options: CLIArguments,
    station: AlfaStationClient
  ) throws {
    let status = try station.connectionStatus()
    let bssid = status.bssid.map { String(format: "%02x", $0) }
      .joined(separator: ":")
    let stationAddress = status.stationAddress.map {
      String(format: "%02x", $0)
    }.joined(separator: ":")

    if options.has("json") {
      let object: [String: Any] = [
        "interface": "wlan1",
        "connection_state": stationStateName(status.connectionState),
        "management_phase": stationPhaseName(status.phase),
        "management_outcome": stationOutcomeName(status.lastOutcome),
        "management_failure": stationFailureName(status.lastFailure),
        "last_frame_kind": stationFrameKindName(status.lastFrameKind),
        "current_attempt": status.currentAttempt,
        "active": status.isActive,
        "shutting_down": status.isShuttingDown,
        "status_code": status.statusCode,
        "association_identifier": status.associationIdentifier,
        "reason_code": status.reasonCode,
        "band": status.band,
        "channel": status.channel,
        "bssid": bssid,
        "station_address": stationAddress,
        "operation_sequence": status.operationSequence,
        "transmitted_frames": status.transmittedFrames,
        "timeout_events": status.timeoutEvents,
      ]
      let data = try JSONSerialization.data(
        withJSONObject: object,
        options: [.prettyPrinted, .sortedKeys]
      )
      FileHandle.standardOutput.write(data)
      FileHandle.standardOutput.write(Data([0x0a]))
      return
    }

    print("interface=wlan1")
    print("connection_state=\(stationStateName(status.connectionState))")
    print("management_phase=\(stationPhaseName(status.phase))")
    print("management_outcome=\(stationOutcomeName(status.lastOutcome))")
    print("management_failure=\(stationFailureName(status.lastFailure))")
    print("last_frame_kind=\(stationFrameKindName(status.lastFrameKind))")
    print("current_attempt=\(status.currentAttempt)")
    print("active=\(status.isActive)")
    print("shutting_down=\(status.isShuttingDown)")
    print("status_code=\(status.statusCode)")
    print("association_identifier=\(status.associationIdentifier)")
    print("reason_code=\(status.reasonCode)")
    print("channel=\(status.band):\(status.channel)")
    print("bssid=\(bssid)")
    print("station_address=\(stationAddress)")
    print("operation_sequence=\(status.operationSequence)")
    print("transmitted_frames=\(status.transmittedFrames)")
    print("timeout_events=\(status.timeoutEvents)")
  }

  private static func printRxPhyDiagnostics(
    options: CLIArguments,
    capture: AlfaCaptureClient
  ) throws {
    let diagnostics = try capture.rxPhyDiagnostics()
    let groupNames = [
      "1", "2", "3-4", "5-8", "9-16", "17-32", "33-64", "65+",
    ]
    let phyNames = [
      "cck", "ofdm", "ht", "vht", "he-su", "he-mu",
      "he-trigger-based", "unknown",
    ]
    let bandwidthNames = ["20", "40", "80", "160"]

    if options.has("json") {
      let groupCounts = Dictionary(
        uniqueKeysWithValues: zip(groupNames, diagnostics.ampduGroupCounts)
      )
      let phyCounts = Dictionary(
        uniqueKeysWithValues: zip(phyNames, diagnostics.phyModeCounts)
      )
      let bandwidthCounts = Dictionary(
        uniqueKeysWithValues: zip(
          bandwidthNames, diagnostics.bandwidthCounts
        )
      )
      let signalPaths = (0..<diagnostics.signalPathSampleCounts.count).map {
        index -> [String: Any] in
        let count = diagnostics.signalPathSampleCounts[index]
        let average: Any =
          count == 0
          ? NSNull()
          : Double(diagnostics.signalPathDbmSums[index]) / Double(count)
        let minimum: Any =
          count == 0
          ? NSNull() : diagnostics.signalPathMinimumDbm[index]
        let maximum: Any =
          count == 0
          ? NSNull() : diagnostics.signalPathMaximumDbm[index]
        let pathMask = UInt8(1 << index)
        let last: Any =
          (diagnostics.lastEnabledSignalPaths & pathMask) == 0
          ? NSNull() : diagnostics.lastSignalPathDbm[index]
        return [
          "path": index,
          "samples": count,
          "average_dbm": average,
          "minimum_dbm": minimum,
          "maximum_dbm": maximum,
          "last_dbm": last,
        ]
      }
      let object: [String: Any] = [
        "snapshot_sequence": diagnostics.snapshotSequence,
        "target_data_frames": diagnostics.targetDataFrames,
        "ampdu_frames": diagnostics.ampduFrames,
        "non_ampdu_frames": diagnostics.nonAmpduFrames,
        "missing_ampdu_status_frames": diagnostics.missingAmpduStatusFrames,
        "rate_vector_frames": diagnostics.rateVectorFrames,
        "missing_rate_vector_frames": diagnostics.missingRateVectorFrames,
        "missing_sequence_frames": diagnostics.missingSequenceFrames,
        "ampdu_groups": diagnostics.ampduGroups,
        "ampdu_mpdus": diagnostics.ampduMpdus,
        "ampdu_descriptor_frames": diagnostics.ampduDescriptorFrames,
        "maximum_mpdus_per_ampdu": diagnostics.maximumMpdusPerAmpdu,
        "ampdu_frames_missing_timestamp":
          diagnostics.ampduFramesMissingTimestamp,
        "uncounted_mcs_frames": diagnostics.uncountedMcsFrames,
        "target_data_retry_frames": diagnostics.targetDataRetryFrames,
        "target_ampdu_retry_frames": diagnostics.targetAmpduRetryFrames,
        "block_ack_request_frames": diagnostics.blockAckRequestFrames,
        "block_ack_request_retry_frames": diagnostics.blockAckRequestRetryFrames,
        "block_ack_frames": diagnostics.blockAckFrames,
        "observed_frame_descriptors": diagnostics.observedFrameDescriptors,
        "fcs_error_frames": diagnostics.fcsErrorFrames,
        "fcs_error_rate_vector_frames": diagnostics.fcsErrorRateVectorFrames,
        "peer_fcs_error_frames": diagnostics.peerFcsErrorFrames,
        "fcs_error_bandwidth_mhz_counts": [
          "20": diagnostics.fcsErrorBandwidthCounts[0],
          "40": diagnostics.fcsErrorBandwidthCounts[1],
          "80": diagnostics.fcsErrorBandwidthCounts[2],
          "160": diagnostics.fcsErrorBandwidthCounts[3],
        ],
        "fcs_error_mcs_counts": diagnostics.fcsErrorMcsCounts,
        "qos_ack_policy_counts": [
          "normal": diagnostics.qosAckPolicyCounts[0],
          "no_ack": diagnostics.qosAckPolicyCounts[1],
          "no_explicit_ack": diagnostics.qosAckPolicyCounts[2],
          "block_ack": diagnostics.qosAckPolicyCounts[3],
        ],
        "ampdu_group_counts": groupCounts,
        "phy_mode_counts": phyCounts,
        "bandwidth_mhz_counts": bandwidthCounts,
        "nss_counts": diagnostics.spatialStreamCounts,
        "mcs_counts": diagnostics.mcsCounts,
        "signal_paths": signalPaths,
        "last_enabled_signal_paths": diagnostics.lastEnabledSignalPaths,
        "last_hardware_timestamp": diagnostics.lastHardwareTimestamp,
        "last_sequence_number": diagnostics.lastSequenceNumber.map {
          $0 as Any
        } ?? NSNull(),
        "last_ampdu_status": diagnostics.lastAmpduStatus,
        "last_nss": diagnostics.lastSpatialStreams,
        "last_mcs": diagnostics.lastMcs,
        "last_bandwidth": diagnostics.lastBandwidth,
        "last_phy_mode": diagnostics.lastPhyMode,
        "last_rate_vector_present": diagnostics.lastRateVectorPresent,
        "current_ampdu_timestamp": diagnostics.currentAmpduTimestamp.map {
          $0 as Any
        } ?? NSNull(),
        "current_ampdu_descriptor_frames":
          diagnostics.currentAmpduDescriptorFrames,
        "current_ampdu_mpdus": diagnostics.currentAmpduMpdus,
      ]
      let data = try JSONSerialization.data(
        withJSONObject: object,
        options: [.prettyPrinted, .sortedKeys]
      )
      FileHandle.standardOutput.write(data)
      FileHandle.standardOutput.write(Data([0x0a]))
      return
    }

    print("snapshot_sequence=\(diagnostics.snapshotSequence)")
    print("target_data_frames=\(diagnostics.targetDataFrames)")
    print("ampdu_frames=\(diagnostics.ampduFrames)")
    print("non_ampdu_frames=\(diagnostics.nonAmpduFrames)")
    print(
      "missing_ampdu_status_frames="
        + "\(diagnostics.missingAmpduStatusFrames)"
    )
    print("rate_vector_frames=\(diagnostics.rateVectorFrames)")
    print("ampdu_groups=\(diagnostics.ampduGroups)")
    print("ampdu_mpdus=\(diagnostics.ampduMpdus)")
    print("maximum_mpdus_per_ampdu=\(diagnostics.maximumMpdusPerAmpdu)")
    for (index, count) in diagnostics.ampduGroupCounts.enumerated() {
      print("ampdu_groups_\(groupNames[index])=\(count)")
    }
    for (index, count) in diagnostics.phyModeCounts.enumerated() {
      print("phy_\(phyNames[index])=\(count)")
    }
    for (index, count) in diagnostics.bandwidthCounts.enumerated() {
      print("bandwidth_\(bandwidthNames[index])mhz=\(count)")
    }
    for (index, count) in diagnostics.spatialStreamCounts.enumerated()
    where count != 0 {
      print("nss_\(index + 1)=\(count)")
    }
    for (index, count) in diagnostics.mcsCounts.enumerated() where count != 0 {
      print("mcs_\(index)=\(count)")
    }
  }

  private static func printStationBssRlmDiagnostics(
    options: CLIArguments,
    capture: AlfaCaptureClient
  ) throws {
    let diagnostics = try capture.stationBssRlmDiagnostics()
    let sourceWidthMHz = channelWidthMHz(diagnostics.sourceWidth)
    let encodedWidthMHz = channelWidthMHz(diagnostics.encodedBandwidth)

    if options.has("json") {
      let object: [String: Any] = [
        "valid": diagnostics.valid,
        "sequence": diagnostics.sequence,
        "station_channel_definition": [
          "primary_channel": diagnostics.primaryChannel,
          "center_channel": diagnostics.centerChannel,
          "band_raw": diagnostics.sourceBand,
          "width_raw": diagnostics.sourceWidth,
          "width_mhz": sourceWidthMHz.map { $0 as Any } ?? NSNull(),
        ],
        "bss_info_rlm": [
          "primary_channel": diagnostics.encodedPrimaryChannel,
          "center_channel": diagnostics.encodedCenterChannel,
          "band_raw": diagnostics.encodedBand,
          "bandwidth_raw": diagnostics.encodedBandwidth,
          "bandwidth_mhz": encodedWidthMHz.map { $0 as Any } ?? NSNull(),
          "ht_operation": diagnostics.encodedHtOperation,
          "secondary_offset": diagnostics.encodedSecondaryOffset,
        ],
        "firmware_accepted": diagnostics.firmwareAccepted,
        "firmware_error": diagnostics.firmwareError,
      ]
      let data = try JSONSerialization.data(
        withJSONObject: object,
        options: [.prettyPrinted, .sortedKeys]
      )
      FileHandle.standardOutput.write(data)
      FileHandle.standardOutput.write(Data([0x0a]))
      return
    }

    print("valid=\(diagnostics.valid)")
    print("sequence=\(diagnostics.sequence)")
    print("source_primary_channel=\(diagnostics.primaryChannel)")
    print("source_center_channel=\(diagnostics.centerChannel)")
    print("source_band_raw=\(diagnostics.sourceBand)")
    print("source_width_raw=\(diagnostics.sourceWidth)")
    print("source_width_mhz=\(sourceWidthMHz.map(String.init) ?? "unknown")")
    print("encoded_primary_channel=\(diagnostics.encodedPrimaryChannel)")
    print("encoded_center_channel=\(diagnostics.encodedCenterChannel)")
    print("encoded_band_raw=\(diagnostics.encodedBand)")
    print("encoded_bandwidth_raw=\(diagnostics.encodedBandwidth)")
    print("encoded_bandwidth_mhz=\(encodedWidthMHz.map(String.init) ?? "unknown")")
    print("encoded_ht_operation=\(diagnostics.encodedHtOperation)")
    print("encoded_secondary_offset=\(diagnostics.encodedSecondaryOffset)")
    print("firmware_accepted=\(diagnostics.firmwareAccepted)")
    print("firmware_error=\(diagnostics.firmwareError)")
  }

  private static func printBlockAckDiagnostics(
    options: CLIArguments,
    capture: AlfaCaptureClient
  ) throws {
    let diagnostics = try capture.blockAckDiagnostics()
    let recordObject: (AlfaBlockAckActionTxRecord) -> [String: Any] = { record in
      [
        "valid": record.valid,
        "record_sequence": record.recordSequence,
        "action": record.action == 0 ? "request" : "response",
        "dialog_token": record.dialogToken,
        "tid": record.trafficIdentifier,
        "ssn": record.startingSequenceNumber,
        "window_size": record.windowSize,
        "status_code": record.statusCode,
        "amsdu": record.amsduSupported,
        "extension_data": record.extensionData.map { $0 as Any } ?? NSNull(),
        "frame_sequence_number": record.frameSequenceNumber,
        "pid": record.packetIdentifier,
        "baseline_tx_status_sequence": record.baselineSequence,
        "tx_status_received": record.txStatusReceived,
        "tx_status_sequence": record.txStatusSequence,
        "acknowledged": record.acknowledged,
        "tx_status_state": record.txStatusState,
        "transmission_count": record.transmissionCount,
      ]
    }
    if options.has("json") {
      let data = try JSONSerialization.data(
        withJSONObject: [
          "snapshot_sequence": diagnostics.snapshotSequence,
          "request": recordObject(diagnostics.request),
          "response": recordObject(diagnostics.response),
        ], options: [.prettyPrinted, .sortedKeys])
      FileHandle.standardOutput.write(data)
      FileHandle.standardOutput.write(Data([0x0a]))
      return
    }

    print("snapshot_sequence=\(diagnostics.snapshotSequence)")
    for (name, record) in [
      ("request", diagnostics.request),
      ("response", diagnostics.response),
    ] {
      print("\(name)_valid=\(record.valid)")
      print("\(name)_tid=\(record.trafficIdentifier)")
      print("\(name)_ssn=\(record.startingSequenceNumber)")
      print("\(name)_window_size=\(record.windowSize)")
      print("\(name)_pid=\(record.packetIdentifier)")
      print("\(name)_tx_status_received=\(record.txStatusReceived)")
      print("\(name)_acknowledged=\(record.acknowledged)")
      print("\(name)_transmission_count=\(record.transmissionCount)")
    }
  }

  private static func printStationChannelCommandDiagnostics(
    options: CLIArguments,
    capture: AlfaCaptureClient
  ) throws {
    let diagnostics = try capture.radioChannelCommandDiagnostics()
    let sourceWidthMHz = channelWidthMHz(diagnostics.sourceWidth)
    let encodedWidthMHz = channelWidthMHz(diagnostics.encodedBandwidth)

    if options.has("json") {
      let object: [String: Any] = [
        "valid": diagnostics.valid,
        "sequence": diagnostics.sequence,
        "station_channel_definition": [
          "primary_channel": diagnostics.primaryChannel,
          "center_channel": diagnostics.centerChannel,
          "band_raw": diagnostics.sourceBand,
          "width_raw": diagnostics.sourceWidth,
          "width_mhz": sourceWidthMHz.map { $0 as Any } ?? NSNull(),
        ],
        "channel_command": [
          "identifier": diagnostics.commandIdentifier,
          "control_channel": diagnostics.encodedControlChannel,
          "center_channel": diagnostics.encodedCenterChannel,
          "bandwidth_raw": diagnostics.encodedBandwidth,
          "bandwidth_mhz": encodedWidthMHz.map { $0 as Any } ?? NSNull(),
          "tx_streams": diagnostics.encodedTxStreams,
          "rx_streams": diagnostics.encodedRxStreams,
          "switch_reason": diagnostics.encodedSwitchReason,
          "band_index": diagnostics.encodedBandIndex,
          "center_channel_2": diagnostics.encodedCenterChannel2,
          "channel_band": diagnostics.encodedChannelBand,
        ],
        "response_completed": diagnostics.responseCompleted,
        "command_error": diagnostics.commandError,
      ]
      let data = try JSONSerialization.data(
        withJSONObject: object,
        options: [.prettyPrinted, .sortedKeys]
      )
      FileHandle.standardOutput.write(data)
      FileHandle.standardOutput.write(Data([0x0a]))
      return
    }

    print("valid=\(diagnostics.valid)")
    print("sequence=\(diagnostics.sequence)")
    print("source_primary_channel=\(diagnostics.primaryChannel)")
    print("source_center_channel=\(diagnostics.centerChannel)")
    print("source_band_raw=\(diagnostics.sourceBand)")
    print("source_width_raw=\(diagnostics.sourceWidth)")
    print("source_width_mhz=\(sourceWidthMHz.map(String.init) ?? "unknown")")
    print("command_identifier=\(diagnostics.commandIdentifier)")
    print("encoded_control_channel=\(diagnostics.encodedControlChannel)")
    print("encoded_center_channel=\(diagnostics.encodedCenterChannel)")
    print("encoded_bandwidth_raw=\(diagnostics.encodedBandwidth)")
    print("encoded_bandwidth_mhz=\(encodedWidthMHz.map(String.init) ?? "unknown")")
    print("encoded_tx_streams=\(diagnostics.encodedTxStreams)")
    print("encoded_rx_streams=\(diagnostics.encodedRxStreams)")
    print("encoded_switch_reason=\(diagnostics.encodedSwitchReason)")
    print("encoded_band_index=\(diagnostics.encodedBandIndex)")
    print("encoded_center_channel_2=\(diagnostics.encodedCenterChannel2)")
    print("encoded_channel_band=\(diagnostics.encodedChannelBand)")
    print("response_completed=\(diagnostics.responseCompleted)")
    print("command_error=\(diagnostics.commandError)")
  }

  private static func channelWidthMHz(_ value: UInt8) -> Int? {
    switch value {
    case 0:
      return 20
    case 1:
      return 40
    case 2:
      return 80
    default:
      return nil
    }
  }

  private static func printTxStatus(
    options: CLIArguments,
    injection: AlfaInjectionClient
  ) throws {
    let packetIdentifier = try parseUInt8(options.require("pid"))
    guard
      let status = try injection.txStatus(
        packetIdentifier: packetIdentifier
      )
    else {
      if options.has("json") {
        FileHandle.standardOutput.write(
          Data("{\n  \"found\" : false\n}\n".utf8)
        )
      } else {
        print("found=false")
      }
      return
    }

    let mode = UInt8((status.finalRate >> 6) & 0x0f)
    let rateIndex = UInt8(status.finalRate & 0x3f)
    let spatialStreams = UInt8((status.finalRate >> 10) & 0x07) + 1
    if options.has("json") {
      let object: [String: Any] = [
        "found": true,
        "packet_identifier": status.packetIdentifier,
        "acknowledged": status.acknowledged,
        "state": status.state,
        "attempts": status.transmissionCount,
        "raw_rate": status.finalRate,
        "phy_mode": txPhyModeName(mode),
        "rate_index": rateIndex,
        "spatial_streams": spatialStreams,
        "bandwidth": status.finalBandwidth,
        "guard_interval": status.finalGuardInterval,
        "ampdu": status.ampdu,
        "block_ack_error": status.blockAckError,
        "airtime_us": status.airtimeMicroseconds,
        "sequence": status.sequence,
      ]
      let data = try JSONSerialization.data(
        withJSONObject: object,
        options: [.prettyPrinted, .sortedKeys]
      )
      FileHandle.standardOutput.write(data)
      FileHandle.standardOutput.write(Data([0x0a]))
      return
    }

    print("found=true")
    print("packet_identifier=\(status.packetIdentifier)")
    print("acknowledged=\(status.acknowledged)")
    print("state=\(status.state)")
    print("attempts=\(status.transmissionCount)")
    print("raw_rate=\(status.finalRate)")
    print("phy_mode=\(txPhyModeName(mode))")
    print("rate_index=\(rateIndex)")
    print("spatial_streams=\(spatialStreams)")
    print("bandwidth=\(status.finalBandwidth)")
    print("guard_interval=\(status.finalGuardInterval)")
    print("ampdu=\(status.ampdu)")
    print("block_ack_error=\(status.blockAckError)")
    print("airtime_us=\(status.airtimeMicroseconds)")
    print("sequence=\(status.sequence)")
  }

  private static func txPhyModeName(_ mode: UInt8) -> String {
    switch mode {
    case 0: "cck"
    case 1: "ofdm"
    case 2: "ht"
    case 3: "ht-greenfield"
    case 4: "vht"
    case 8: "he-su"
    case 9: "he-extended-su"
    case 10: "he-trigger-based"
    case 11: "he-mu"
    default: "unknown-\(mode)"
    }
  }

  private static func stationPhaseName(
    _ phase: AlfaStationManagementPhase
  ) -> String {
    switch phase {
    case .idle: "idle"
    case .probing: "probing"
    case .authenticating: "authenticating"
    case .associating: "associating"
    case .associated: "associated"
    case .disconnecting: "disconnecting"
    case .failed: "failed"
    case .recoveryRequired: "recovery-required"
    }
  }

  private static func stationOutcomeName(
    _ outcome: AlfaStationManagementOutcome
  ) -> String {
    switch outcome {
    case .noAction: "no-action"
    case .transmitFrame: "transmit-frame"
    case .associationSucceeded: "association-succeeded"
    case .disconnected: "disconnected"
    case .canceled: "canceled"
    case .ignoredFrame: "ignored-frame"
    case .rejectedFrame: "rejected-frame"
    case .failed: "failed"
    case .invalidTransition: "invalid-transition"
    }
  }

  private static func stationFailureName(
    _ failure: AlfaStationManagementFailure
  ) -> String {
    switch failure {
    case .none: "none"
    case .invalidConfiguration: "invalid-configuration"
    case .frameConstructionFailed: "frame-construction-failed"
    case .authenticationRejected: "authentication-rejected"
    case .associationRejected: "association-rejected"
    case .responseMalformed: "response-malformed"
    case .attemptLimitReached: "attempt-limit-reached"
    case .remoteDisconnect: "remote-disconnect"
    case .beaconLost: "beacon-lost"
    case .transportFailure: "transport-failure"
    }
  }

  private static func stationFrameKindName(
    _ frameKind: AlfaStationManagementFrameKind
  ) -> String {
    switch frameKind {
    case .none: "none"
    case .probeRequest: "probe-request"
    case .authenticationRequest: "authentication-request"
    case .associationRequest: "association-request"
    case .disassociation: "disassociation"
    case .blockAckAction: "block-ack-action"
    }
  }

  private static func stationCapabilityNames(
    _ capabilities: AlfaStationCapabilities
  ) -> [String] {
    let known: [(AlfaStationCapabilities, String)] = [
      (.passiveScan, "passive-scan"),
      (.activeScan, "active-scan"),
      (.monitorMode, "monitor-mode"),
      (.rawInjection, "raw-injection"),
      (.stationManagement, "station-management"),
      (.wpa2Personal, "wpa2-personal"),
      (.ccmp, "ccmp"),
      (.ethernetDataPlane, "ethernet-data-plane"),
      (.nativeNetworkInterface, "native-network-interface"),
    ]
    return known.compactMap { capability, name in
      capabilities.contains(capability) ? name : nil
    }
  }

  private static func stationStateName(
    _ state: AlfaConnectionState
  ) -> String {
    switch state {
    case .idle:
      return "idle"
    case .scanning:
      return "scanning"
    case .selectingNetwork:
      return "selecting-network"
    case .authenticating:
      return "authenticating"
    case .associating:
      return "associating"
    case .performingWPA2Handshake:
      return "performing-wpa2-handshake"
    case .connected:
      return "connected"
    case .disconnecting:
      return "disconnecting"
    case .failed:
      return "failed"
    case .recoveryRequired:
      return "recovery-required"
    }
  }

  private static func scan(
    options: CLIArguments,
    radio: AlfaRadioClient,
    capture: AlfaCaptureClient
  ) throws {
    let networks: [AlfaScanNetwork]
    if let channelList = options.value("channels") {
      let channels = try parseChannels(channelList)
      let requestedChannels = Set(channels)
      let baseline = try capture.scanSnapshot()
      let dwell = try parsePositiveInt(options.value("dwell-ms") ?? "250")
      for channel in channels {
        try radio.setChannel(channel)
        Thread.sleep(forTimeInterval: Double(dwell) / 1000.0)
      }
      networks = AlfaScanCycleFilter.freshResults(
        baseline: baseline,
        current: try capture.scanSnapshot(),
        requestedChannels: requestedChannels
      )
    } else {
      networks = try capture.scanSnapshot()
    }
    if options.has("json") {
      let objects: [[String: Any]] = networks.map { network in
        [
          "interface": "wlan1",
          "ssid": String(data: network.ssid, encoding: .utf8)
            ?? network.ssid.map { String(format: "%02x", $0) }.joined(),
          "bssid": network.bssid.map { String(format: "%02x", $0) }
            .joined(separator: ":"),
          "band": bandName(network.channel.band),
          "channel": network.channel.number,
          "signal_dbm": network.signalDbm,
          "security": network.security,
          "observations": network.observationCount,
        ]
      }
      let data = try JSONSerialization.data(
        withJSONObject: objects,
        options: [.prettyPrinted, .sortedKeys]
      )
      FileHandle.standardOutput.write(data)
      FileHandle.standardOutput.write(Data([0x0a]))
      return
    }
    for network in networks {
      let ssid = String(data: network.ssid, encoding: .utf8) ?? "<binary>"
      let bssid = network.bssid.map { String(format: "%02x", $0) }
        .joined(separator: ":")
      print(
        "\(network.signalDbm) dBm  \(bandName(network.channel.band)):"
          + "\(network.channel.number)  \(bssid)  \(ssid)"
      )
    }
  }

  private static func capturePackets(
    options: CLIArguments,
    capture: AlfaCaptureClient
  ) throws {
    let toStandardOutput = options.has("stdout")
    let outputPath = options.value("output")
    guard toStandardOutput != (outputPath != nil) else {
      throw CLIError.usage(
        "Choose exactly one of --output FILE or --stdout."
      )
    }
    let count = try options.value("count").map(parsePositiveInt)
    let format = try parseCaptureFormat(
      options.value("format"),
      outputPath: outputPath
    )
    let handle: FileHandle
    var shouldClose = false
    if toStandardOutput {
      handle = .standardOutput
    } else {
      let path = outputPath!
      if FileManager.default.fileExists(atPath: path) && !options.has("force") {
        throw CLIError.outputExists(path)
      }
      guard FileManager.default.createFile(atPath: path, contents: nil) else {
        throw CLIError.invalidValue("Unable to create output: \(path)")
      }
      handle = try FileHandle(forWritingTo: URL(fileURLWithPath: path))
      shouldClose = true
    }
    defer {
      if shouldClose {
        try? handle.close()
      }
    }

    switch format {
    case .pcapng:
      try handle.write(
        contentsOf: AlfaPcapngWriter.header(interfaceName: "wlan1")
      )
    case .pcap:
      try handle.write(contentsOf: AlfaPcapWriter.header())
    }
    var captured = 0
    while count == nil || captured < count! {
      do {
        let packet = try capture.nextRadiotapPacket()
        let timestamp = AlfaCaptureTimestamp.epochMicroseconds(
          completionAbsoluteTime: packet.completionAbsoluteTime
        )
        switch format {
        case .pcapng:
          try handle.write(
            contentsOf: AlfaPcapngWriter.enhancedPacket(
              packet.bytes,
              timestampMicroseconds: timestamp
            )
          )
        case .pcap:
          try handle.write(
            contentsOf: AlfaPcapWriter.packet(
              packet.bytes,
              timestampMicroseconds: timestamp
            )
          )
        }
        captured += 1
      } catch let error as IOKitFirmwareControlTransportError
        where isCaptureQueueEmpty(error)
      {
        Thread.sleep(forTimeInterval: 0.005)
      }
    }
    try handle.synchronize()
  }

  private static func injectFrame(
    options: CLIArguments,
    injection: AlfaInjectionClient
  ) throws {
    guard options.has("authorized") else {
      throw CLIError.usage(
        "Injection requires --authorized and permission for the channel " + "during radio-init."
      )
    }
    let frame = try Data(
      contentsOf: URL(fileURLWithPath: options.require("file"))
    )
    let channel = try parseChannel(options.require("channel"))
    let mode = try parseMode(options.require("mode"))
    var txOptions = AlfaInjectionOptions(
      channel: channel,
      rate: AlfaTxRate(
        mode: mode,
        index: try parseUInt8(options.require("rate")),
        spatialStreams: try parseUInt8(options.value("nss") ?? "1")
      )
    )
    txOptions.packetIdentifier =
      try parseUInt8(options.value("pid") ?? "3")
    txOptions.retryLimit = try parseUInt8(options.value("retry") ?? "0")
    txOptions.requestAcknowledgement = options.has("ack")
    txOptions.protectExchange = options.has("protect")
    let waitStatusMilliseconds =
      try options.value("wait-status-ms").map(parsePositiveInt)
    var baselineStatusSequence: UInt64 = 0
    if waitStatusMilliseconds != nil {
      baselineStatusSequence =
        try injection.txStatus(
          packetIdentifier: txOptions.packetIdentifier
        )?.sequence ?? 0
    }
    let receipt = try injection.inject(frame: frame, options: txOptions)
    print(
      "submitted pid=\(receipt.packetIdentifier) "
        + "queue=\(receipt.queue) bytes=\(receipt.usbPacketLength) "
        + "sequence=\(receipt.submissionSequence)"
    )
    if let timeout = waitStatusMilliseconds {
      let status = try waitForTxStatus(
        packetIdentifier: receipt.packetIdentifier,
        newerThan: baselineStatusSequence,
        timeoutMilliseconds: timeout,
        injection: injection
      )
      print(
        "tx_status pid=\(status.packetIdentifier) "
          + "acknowledged=\(status.acknowledged) state=\(status.state) "
          + "attempts=\(status.transmissionCount) rate=\(status.finalRate) "
          + "airtime_us=\(status.airtimeMicroseconds) " + "sequence=\(status.sequence)"
      )
    }
  }

  private static func waitForTxStatus(
    packetIdentifier: UInt8,
    newerThan baselineSequence: UInt64,
    timeoutMilliseconds: Int,
    injection: AlfaInjectionClient
  ) throws -> AlfaTxStatus {
    let deadline = Date().addingTimeInterval(
      Double(timeoutMilliseconds) / 1_000.0
    )
    repeat {
      if let status = try injection.txStatus(
        packetIdentifier: packetIdentifier
      ), status.sequence > baselineSequence {
        return status
      }
      Thread.sleep(forTimeInterval: 0.005)
    } while Date() < deadline
    throw CLIError.txStatusTimeout(
      packetIdentifier: packetIdentifier,
      milliseconds: timeoutMilliseconds
    )
  }

  private static func isCaptureQueueEmpty(
    _ error: IOKitFirmwareControlTransportError
  ) -> Bool {
    if case .requestFailed(let result) = error {
      return result == kIOReturnNotReady
    }
    return false
  }

  private static func parseChannels(_ value: String) throws
    -> [AlfaRadioChannel]
  {
    if value.isEmpty {
      return []
    }
    return try value.split(separator: ",").map {
      try parseChannel(String($0))
    }
  }

  private enum CaptureFormat {
    case pcapng
    case pcap
  }

  private static func parseCaptureFormat(
    _ value: String?,
    outputPath: String?
  ) throws -> CaptureFormat {
    if let value {
      switch value.lowercased() {
      case "pcapng":
        return .pcapng
      case "pcap":
        return .pcap
      default:
        throw CLIError.invalidValue(
          "Unsupported capture format: \(value)"
        )
      }
    }
    if outputPath?.lowercased().hasSuffix(".pcap") == true {
      return .pcap
    }
    return .pcapng
  }

  private static func parseChannel(_ value: String) throws
    -> AlfaRadioChannel
  {
    let parts = value.split(separator: ":")
    guard parts.count == 2,
      let band = parseBand(String(parts[0])),
      let number = UInt16(parts[1]),
      number != 0
    else {
      throw CLIError.invalidValue(
        "Invalid channel '\(value)'; expected BAND:CHANNEL."
      )
    }
    return AlfaRadioChannel(number: number, band: band)
  }

  private static func parseBand(_ value: String) -> AlfaRadioBand? {
    switch value {
    case "2", "2g", "2.4":
      return .band2GHz
    case "5", "5g":
      return .band5GHz
    case "6", "6g":
      return .band6GHz
    default:
      return nil
    }
  }

  private static func bandName(_ band: AlfaRadioBand) -> String {
    switch band {
    case .band2GHz:
      return "2g"
    case .band5GHz:
      return "5g"
    case .band6GHz:
      return "6g"
    }
  }

  private static func bandToken(_ band: AlfaRadioBand) -> String {
    switch band {
    case .band2GHz:
      return "2"
    case .band5GHz:
      return "5"
    case .band6GHz:
      return "6"
    }
  }

  private static func parseMode(_ value: String) throws -> AlfaTxPhyMode {
    switch value.lowercased() {
    case "cck":
      return .cck
    case "ofdm":
      return .ofdm
    case "ht":
      return .ht
    case "vht":
      return .vht
    case "he", "he-su":
      return .heSu
    default:
      throw CLIError.invalidValue("Unsupported TX mode: \(value)")
    }
  }

  private static func parseMac(_ value: String) throws -> [UInt8] {
    let parts = value.split(separator: ":")
    guard parts.count == 6 else {
      throw CLIError.invalidValue("Invalid MAC address: \(value)")
    }
    return try parts.map { component in
      guard component.count == 2,
        let byte = UInt8(component, radix: 16)
      else {
        throw CLIError.invalidValue("Invalid MAC address: \(value)")
      }
      return byte
    }
  }

  private static func parseUInt8(_ value: String) throws -> UInt8 {
    let radix = value.lowercased().hasPrefix("0x") ? 16 : 10
    let digits = radix == 16 ? String(value.dropFirst(2)) : value
    guard let parsed = UInt8(digits, radix: radix) else {
      throw CLIError.invalidValue("Invalid 8-bit value: \(value)")
    }
    return parsed
  }

  private static func parsePositiveInt(_ value: String) throws -> Int {
    guard let parsed = Int(value), parsed > 0 else {
      throw CLIError.invalidValue("Expected a positive integer: \(value)")
    }
    return parsed
  }
}

enum AlfaWlanCLI {
  private static let commands: Set<String> = [
    "capture",
    "channels",
    "block-ack-diagnostics",
    "bluetooth-cancel",
    "bluetooth-buffer-size",
    "bluetooth-hid-probe",
    "bluetooth-profile-dump",
    "bluetooth-scan-dump",
    "bluetooth-status",
    "bluetooth-initialize",
    "diagnostics",
    "firmware-adopt",
    "firmware-load",
    "help",
    "inject",
    "interface",
    "monitor-off",
    "monitor-on",
    "radio-init",
    "rx-phy-diagnostics",
    "scan",
    "set-channel",
    "station-capabilities",
    "station-bss-rlm-diagnostics",
    "station-channel-command-diagnostics",
    "station-status",
    "station-disconnect",
    "status",
    "tx-status",
  ]

  static func recognizes(_ arguments: [String]) -> Bool {
    guard arguments.count >= 2 else {
      return false
    }
    return arguments[1] == "--help"
      || arguments[1] == "-h"
      || commands.contains(arguments[1])
  }

  static func runAndExit(_ arguments: [String]) -> Never {
    do {
      if arguments[1] == "bluetooth-cancel" {
        AlfaBluetoothScanDumpCLI.cancelPendingOperation()
      } else if arguments[1] == "bluetooth-buffer-size" {
        try AlfaBluetoothScanDumpCLI.printBufferSize()
      } else if arguments[1] == "bluetooth-status" {
        try AlfaBluetoothScanDumpCLI.printStatus()
      } else if arguments[1] == "bluetooth-initialize" {
        try AlfaBluetoothScanDumpCLI.initializeController()
      } else if arguments[1] == "bluetooth-hid-probe" {
        try AlfaBluetoothScanDumpCLI.probeVirtualHID()
      } else if arguments[1] == "bluetooth-profile-dump" {
        guard let addressIndex = arguments.firstIndex(of: "--address"),
          addressIndex + 1 < arguments.count
        else {
          throw CLIError.usage(
            "Usage: bluetooth-profile-dump --address XX:XX:XX:XX:XX:XX"
          )
        }
        try AlfaBluetoothScanDumpCLI.dumpClassicProfiles(
          address: arguments[addressIndex + 1]
        )
      } else if arguments[1] == "bluetooth-scan-dump" {
        try AlfaBluetoothScanDumpCLI.run()
      } else {
        try CLI.run(arguments)
      }
      exit(EXIT_SUCCESS)
    } catch {
      FileHandle.standardError.write(
        Data("alfa-wlan: \(error)\n".utf8)
      )
      exit(EXIT_FAILURE)
    }
  }
}
