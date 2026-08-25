import Foundation
import IOKit
import Security

enum AlfaManagedConnectionError: Error, Equatable, LocalizedError {
  case unsupportedNetwork
  case randomGenerationFailed(Int32)
  case associationFailed(AlfaConnectionState, UInt16)
  case associationTimedOut
  case handshakeTimedOut
  case unexpectedEAPOLAddress
  case handshakeDidNotComplete

  var errorDescription: String? {
    switch self {
    case .unsupportedNetwork:
      "Only visible WPA2 Personal or WPA2/WPA3 transition networks on configured 2.4 GHz or 5 GHz channels can connect."
    case .randomGenerationFailed(let status):
      "Secure nonce generation failed (\(status))."
    case .associationFailed(let state, let status):
      "Association failed in state \(state) with status code \(status)."
    case .associationTimedOut:
      "The access point did not complete authentication and association in time."
    case .handshakeTimedOut:
      "The WPA2 four-way handshake did not complete in time."
    case .unexpectedEAPOLAddress:
      "The driver returned an EAPOL frame for an unexpected station or access point."
    case .handshakeDidNotComplete:
      "The WPA2 handshake ended without installable encryption keys."
    }
  }
}

enum AlfaConnectionDiagnosticStage: String, Equatable, Sendable {
  case attempt
  case credentialValidation = "credential-validation"
  case keyDerivation = "key-derivation"
  case driverRequest = "driver-request"
  case driverStatus = "driver-status"
  case securityProfile = "security-profile"
  case eapolReceive = "eapol-rx"
  case eapolTransmit = "eapol-tx"
  case keyInstallation = "key-installation"
  case portSecurity = "port-security"
  case dataPath = "data-path"
  case groupKeyUpdate = "group-key-update"
  case cleanup
}

enum AlfaConnectionDiagnosticOutcome: String, Equatable, Sendable {
  case started
  case observed
  case succeeded
  case failed
  case canceled
}

struct AlfaConnectionDiagnosticEvent: Identifiable, Equatable, Sendable {
  let attemptIdentifier: String
  let sequence: UInt64
  let elapsedMilliseconds: UInt64
  let stage: AlfaConnectionDiagnosticStage
  let outcome: AlfaConnectionDiagnosticOutcome
  let detail: String

  var id: String { "\(attemptIdentifier)-\(sequence)" }

  var formattedLine: String {
    "[\(attemptIdentifier) #\(sequence) +\(elapsedMilliseconds)ms] "
      + "\(stage.rawValue) \(outcome.rawValue) \(detail)"
  }
}

@MainActor
private final class AlfaConnectionDiagnosticRecorder {
  typealias Sink = @MainActor (AlfaConnectionDiagnosticEvent) -> Void

  private let attemptIdentifier = UUID().uuidString.lowercased()
  private let startedAt = ProcessInfo.processInfo.systemUptime
  private let sink: Sink
  private var sequence: UInt64 = 0
  private var lastStatusDetail: String?

  init(sink: @escaping Sink) {
    self.sink = sink
  }

  func emit(
    _ stage: AlfaConnectionDiagnosticStage,
    _ outcome: AlfaConnectionDiagnosticOutcome,
    _ detail: String
  ) {
    sequence += 1
    let elapsed = max(
      0,
      (ProcessInfo.processInfo.systemUptime - startedAt) * 1_000
    )
    sink(
      AlfaConnectionDiagnosticEvent(
        attemptIdentifier: attemptIdentifier,
        sequence: sequence,
        elapsedMilliseconds: UInt64(elapsed),
        stage: stage,
        outcome: outcome,
        detail: detail
      )
    )
  }

  func record(_ status: AlfaStationConnectionStatus) {
    let detail =
      "state=\(status.connectionState) phase=\(status.phase) "
      + "outcome=\(status.lastOutcome) failure=\(status.lastFailure) "
      + "frame=\(status.lastFrameKind) attempt=\(status.currentAttempt) "
      + "active=\(status.isActive) shuttingDown=\(status.isShuttingDown) "
      + "statusCode=\(status.statusCode) aid=\(status.associationIdentifier) "
      + "reason=\(status.reasonCode) operation=\(status.operationSequence) "
      + "txFrames=\(status.transmittedFrames) timeouts=\(status.timeoutEvents)"
    guard detail != lastStatusDetail else {
      return
    }
    lastStatusDetail = detail
    emit(.driverStatus, .observed, detail)
  }

  func recordEAPOL(
    _ payload: Data,
    sequence driverSequence: UInt64? = nil,
    stage: AlfaConnectionDiagnosticStage
  ) {
    var detail = Self.eapolSummary(payload)
    if let driverSequence {
      detail += " driverSequence=\(driverSequence)"
    }
    emit(stage, .observed, detail)
  }

  func recordDataPath(_ diagnostics: AlfaDataPathDiagnostics) {
    emit(
      .dataPath,
      .observed,
      "submitted=\(diagnostics.submittedTransfers) "
        + "completed=\(diagnostics.completedTransfers) "
        + "failed=\(diagnostics.failedTransfers) "
        + "lastError=\(diagnostics.lastCompletionError) "
        + "expectedBytes=\(diagnostics.lastExpectedBytes) "
        + "actualBytes=\(diagnostics.lastActualBytes) "
        + "active=\(diagnostics.activeTransferCount) "
        + "pending=\(diagnostics.pendingCount) "
        + "peakActive=\(diagnostics.peakActiveTransferCount) "
        + "peakPending=\(diagnostics.peakPendingCount) "
        + "noBuffer=\(diagnostics.noBufferRejections) "
        + "maxConcurrent=\(diagnostics.maximumConcurrentTransfers) "
        + String(format: "flags=0x%08X", diagnostics.flags)
    )
  }

  func recordFailure(
    _ error: Error,
    stage: AlfaConnectionDiagnosticStage = .attempt
  ) {
    let errorDetail: String
    if let securityError = error as? WPA2SecurityError {
      errorDetail = "reason=\(securityError)"
    } else if let connectionError = error as? AlfaManagedConnectionError {
      errorDetail = "reason=\(connectionError)"
    } else if let transportError = error as? IOKitFirmwareControlTransportError {
      errorDetail = "reason=\(transportError)"
    } else if error is CancellationError {
      errorDetail = "reason=task-canceled"
    } else {
      let cocoaError = error as NSError
      errorDetail = "domain=\(cocoaError.domain) code=\(cocoaError.code)"
    }
    emit(
      stage,
      error is CancellationError ? .canceled : .failed,
      errorDetail
    )
  }

  private static func eapolSummary(_ payload: Data) -> String {
    guard let frame = try? WPA2EAPOLKeyFrame(data: payload) else {
      return "kind=invalid frameLength=\(payload.count)"
    }
    return "kind=\(messageKind(frame)) protocol=\(frame.protocolVersion) "
      + "descriptor=\(frame.descriptorType) "
      + String(format: "keyInfo=0x%04X ", frame.keyInformation.rawValue)
      + "descriptorVersion=\(frame.keyInformation.descriptorVersion) "
      + "replay=\(frame.replayCounter) keyLength=\(frame.keyLength) "
      + "keyDataLength=\(frame.keyData.count) frameLength=\(payload.count)"
  }

  private static func messageKind(_ frame: WPA2EAPOLKeyFrame) -> String {
    let information = frame.keyInformation
    if information.contains(.pairwise) {
      if information.contains(.acknowledgement),
        !information.contains(.messageIntegrityCode)
      {
        return "pairwise-message-1"
      }
      if !information.contains(.acknowledgement),
        information.contains(.messageIntegrityCode),
        !information.contains(.secure)
      {
        return "pairwise-message-2"
      }
      if information.contains([.acknowledgement, .messageIntegrityCode]),
        information.contains(.install)
      {
        return "pairwise-message-3"
      }
      if !information.contains(.acknowledgement),
        information.contains([.messageIntegrityCode, .secure])
      {
        return "pairwise-message-4"
      }
      return "pairwise-unclassified"
    }
    if information.contains([.acknowledgement, .messageIntegrityCode]) {
      return "group-message-1"
    }
    if information.contains(.messageIntegrityCode) {
      return "group-message-2"
    }
    return "unclassified"
  }
}

@MainActor
final class AlfaManagedConnectionService {
  private static let stationAddress = Data([0x02, 0x41, 0x4c, 0x46, 0x41, 0x35])

  private let client: AlfaStationClient
  private var groupKeyHandshake: WPA2GroupKeyHandshake?
  private var groupKeyMonitorTask: Task<Void, Never>?
  private var activeDiagnosticRecorder: AlfaConnectionDiagnosticRecorder?

  init(
    transport: any AlfaFirmwareControlTransport =
      IOKitFirmwareControlTransport()
  ) {
    client = AlfaStationClient(transport: transport)
  }

  func connect(
    network: AlfaNetworkDisplayItem,
    credential: Data,
    diagnosticEvent:
      @escaping @MainActor (
        AlfaConnectionDiagnosticEvent
      ) -> Void = { _ in },
    stateChanged: @escaping @MainActor (AlfaConnectionState) -> Void
  ) async throws {
    stopGroupKeyMonitor()
    let recorder = AlfaConnectionDiagnosticRecorder(sink: diagnosticEvent)
    activeDiagnosticRecorder = recorder
    let version =
      Bundle.main.object(
        forInfoDictionaryKey: "CFBundleShortVersionString"
      ) as? String ?? "unknown"
    let build =
      Bundle.main.object(
        forInfoDictionaryKey: "CFBundleVersion"
      ) as? String ?? "unknown"
    recorder.emit(
      .attempt,
      .started,
      "appVersion=\(version) appBuild=\(build) stationProtocol=1 "
        + "bssid=\(network.bssid) band=\(network.band.rawValue) "
        + "channel=\(network.channel)"
    )
    guard network.supportsWPA2Personal,
      network.isManagedStationChannel,
      !network.ssidBytes.isEmpty,
      network.bssidBytes.count == 6
    else {
      let error = AlfaManagedConnectionError.unsupportedNetwork
      recorder.recordFailure(error)
      activeDiagnosticRecorder = nil
      throw error
    }
    var password = credential
    var pmk = Data()
    var stationNonce = Data(count: 32)
    var handshake: WPA2FourWayHandshake?
    var driverConnectionStarted = false
    defer {
      password.resetBytes(in: password.startIndex..<password.endIndex)
      pmk.resetBytes(in: pmk.startIndex..<pmk.endIndex)
      stationNonce.resetBytes(in: stationNonce.startIndex..<stationNonce.endIndex)
      handshake?.clear()
    }

    do {
      let randomStatus = stationNonce.withUnsafeMutableBytes { bytes in
        SecRandomCopyBytes(kSecRandomDefault, bytes.count, bytes.baseAddress!)
      }
      guard randomStatus == errSecSuccess else {
        throw AlfaManagedConnectionError.randomGenerationFailed(randomStatus)
      }

      pmk = try WPA2Crypto.derivePMK(
        passphrase: password,
        ssid: network.ssidBytes
      )
      recorder.emit(
        .credentialValidation,
        .succeeded,
        "credentialAccepted=true networkProfileAccepted=true"
      )
      recorder.emit(
        .keyDerivation,
        .succeeded,
        "pmkDerived=true stationNonceGenerated=true sensitiveValuesLogged=false"
      )
      try Task.checkCancellation()
      try client.connect(
        to: AlfaStationNetworkSelection(
          ssid: network.ssidBytes,
          bssid: Data(network.bssidBytes),
          channel: network.channel,
          band: network.band.rawValue,
          activeProbeRequired: false
        )
      )
      driverConnectionStarted = true
      recorder.emit(
        .driverRequest,
        .succeeded,
        "selector=connect requestAccepted=true"
      )
      let securityProfile = try client.securityProfile()
      recorder.emit(
        .securityProfile,
        .observed,
        "akm=\(securityProfile.authenticationSuiteType) "
          + "pairwiseCipher=\(securityProfile.pairwiseCipherSuiteType) "
          + "groupCipher=\(securityProfile.groupCipherSuiteType) "
          + "rsnLength=\(securityProfile.rsnInformationElement.count)"
      )
      handshake = try WPA2FourWayHandshake(
        pmk: pmk,
        authenticatorAddress: Data(network.bssidBytes),
        stationAddress: Self.stationAddress,
        stationNonce: stationNonce,
        rsnInformationElement: securityProfile.rsnInformationElement,
        authenticatorRsnInformationElement:
          securityProfile.authenticatorRsnInformationElement
      )
      let associatedStatus = try await waitForAssociation(
        recorder: recorder,
        stateChanged: stateChanged
      )
      guard associatedStatus.bssid == Data(network.bssidBytes),
        associatedStatus.stationAddress == Self.stationAddress
      else {
        throw AlfaManagedConnectionError.unexpectedEAPOLAddress
      }

      let completedGroupKeyHandshake = try await completeHandshake(
        bssid: Data(network.bssidBytes),
        handshake: &handshake,
        recorder: recorder,
        stateChanged: stateChanged
      )
      let finalStatus = try client.connectionStatus()
      recorder.record(finalStatus)
      guard finalStatus.connectionState == .connected else {
        throw AlfaManagedConnectionError.handshakeDidNotComplete
      }
      do {
        let diagnostics = try client.dataPathDiagnostics()
        recorder.recordDataPath(diagnostics)
      } catch {
        recorder.recordFailure(error, stage: .dataPath)
      }
      groupKeyHandshake = completedGroupKeyHandshake
      startGroupKeyMonitor(
        bssid: Data(network.bssidBytes),
        recorder: recorder,
        stateChanged: stateChanged
      )
      stateChanged(.connected)
      recorder.emit(
        .attempt,
        .succeeded,
        "secureLink=true groupKeyMonitorStarted=true"
      )
    } catch {
      recorder.recordFailure(error)
      if driverConnectionStarted {
        do {
          let diagnostics = try client.dataPathDiagnostics()
          recorder.recordDataPath(diagnostics)
        } catch {
          recorder.recordFailure(error, stage: .dataPath)
        }
      }
      stopGroupKeyMonitor()
      if driverConnectionStarted {
        do {
          try client.disconnect()
          recorder.emit(.cleanup, .succeeded, "driverDisconnected=true")
        } catch {
          recorder.emit(.cleanup, .failed, "driverDisconnected=false")
        }
      }
      activeDiagnosticRecorder = nil
      throw error
    }
  }

  func disconnect() throws {
    let recorder = activeDiagnosticRecorder
    stopGroupKeyMonitor()
    do {
      try client.disconnect()
      recorder?.emit(.cleanup, .succeeded, "driverDisconnected=true")
      activeDiagnosticRecorder = nil
    } catch {
      recorder?.emit(.cleanup, .failed, "driverDisconnected=false")
      throw error
    }
  }

  func connectionStatus() throws -> AlfaStationConnectionStatus {
    try client.connectionStatus()
  }

  private func waitForAssociation(
    recorder: AlfaConnectionDiagnosticRecorder,
    stateChanged: @escaping @MainActor (AlfaConnectionState) -> Void
  ) async throws -> AlfaStationConnectionStatus {
    let deadline = Date().addingTimeInterval(12)
    while Date() < deadline {
      try Task.checkCancellation()
      let status = try client.connectionStatus()
      recorder.record(status)
      stateChanged(status.connectionState)
      switch status.connectionState {
      case .performingWPA2Handshake:
        return status
      case .failed, .recoveryRequired:
        throw AlfaManagedConnectionError.associationFailed(
          status.connectionState,
          status.statusCode
        )
      default:
        try await Task.sleep(for: .milliseconds(75))
      }
    }
    throw AlfaManagedConnectionError.associationTimedOut
  }

  private func completeHandshake(
    bssid: Data,
    handshake: inout WPA2FourWayHandshake?,
    recorder: AlfaConnectionDiagnosticRecorder,
    stateChanged: @escaping @MainActor (AlfaConnectionState) -> Void
  ) async throws -> WPA2GroupKeyHandshake {
    let deadline = Date().addingTimeInterval(15)
    while Date() < deadline {
      try Task.checkCancellation()
      let received: AlfaStationEAPOLFrame
      do {
        received = try client.nextEAPOLFrame()
      } catch let error as IOKitFirmwareControlTransportError {
        if case .requestFailed(let result) = error,
          result == kIOReturnNotReady
        {
          try await Task.sleep(for: .milliseconds(50))
          continue
        }
        throw error
      }

      let ethernet = received.ethernetFrame
      guard ethernet.prefix(6) == Self.stationAddress,
        ethernet.subdata(in: 6..<12) == bssid
      else {
        throw AlfaManagedConnectionError.unexpectedEAPOLAddress
      }
      guard var activeHandshake = handshake else {
        throw AlfaManagedConnectionError.handshakeDidNotComplete
      }
      let receivedPayload = ethernet.subdata(in: 14..<ethernet.count)
      recorder.recordEAPOL(
        receivedPayload,
        sequence: received.sequence,
        stage: .eapolReceive
      )
      let output = try activeHandshake.receive(receivedPayload)
      handshake = activeHandshake

      if var keys = output.installedKeys {
        defer { keys.clear() }
        guard let completedGroupKeyHandshake = output.groupKeyHandshake else {
          throw AlfaManagedConnectionError.handshakeDidNotComplete
        }
        recorder.recordEAPOL(output.response, stage: .eapolTransmit)
        try client.transmitEAPOLFrame(
          ethernetFrame(
            destination: bssid,
            source: Self.stationAddress,
            payload: output.response
          )
        )
        recorder.emit(
          .keyInstallation,
          .started,
          "pairwiseKey=true groupKey=true keyIndex=\(keys.groupKeyIndex)"
        )
        try client.installKeys(
          pairwiseTemporalKey: keys.pairwiseTemporalKey,
          groupTemporalKey: keys.groupTemporalKey,
          groupKeyIndex: keys.groupKeyIndex,
          groupReceiveSequenceCounter: keys.groupReceiveSequenceCounter
        )
        recorder.emit(
          .keyInstallation,
          .succeeded,
          "pairwiseKey=true groupKey=true"
        )
        try client.securePort()
        recorder.emit(.portSecurity, .succeeded, "controlledPortOpen=true")
        stateChanged(.connected)
        return completedGroupKeyHandshake
      }

      recorder.recordEAPOL(output.response, stage: .eapolTransmit)
      try client.transmitEAPOLFrame(
        ethernetFrame(
          destination: bssid,
          source: Self.stationAddress,
          payload: output.response
        )
      )
    }
    throw AlfaManagedConnectionError.handshakeTimedOut
  }

  private func startGroupKeyMonitor(
    bssid: Data,
    recorder: AlfaConnectionDiagnosticRecorder,
    stateChanged: @escaping @MainActor (AlfaConnectionState) -> Void
  ) {
    groupKeyMonitorTask?.cancel()
    groupKeyMonitorTask = Task { [weak self] in
      guard let self else {
        return
      }
      while !Task.isCancelled {
        do {
          let received: AlfaStationEAPOLFrame
          do {
            received = try client.nextEAPOLFrame()
          } catch let error as IOKitFirmwareControlTransportError {
            if case .requestFailed(let result) = error,
              result == kIOReturnNotReady
            {
              try await Task.sleep(for: .milliseconds(50))
              continue
            }
            throw error
          }

          let ethernet = received.ethernetFrame
          guard ethernet.prefix(6) == Self.stationAddress,
            ethernet.subdata(in: 6..<12) == bssid,
            var activeHandshake = groupKeyHandshake
          else {
            throw AlfaManagedConnectionError.unexpectedEAPOLAddress
          }
          let receivedPayload = ethernet.subdata(in: 14..<ethernet.count)
          recorder.recordEAPOL(
            receivedPayload,
            sequence: received.sequence,
            stage: .eapolReceive
          )
          var output = try activeHandshake.receive(receivedPayload)
          groupKeyHandshake = activeHandshake
          if var keyUpdate = output.keyUpdate {
            defer {
              keyUpdate.clear()
              output.keyUpdate?.clear()
            }
            try client.replaceGroupKey(
              temporalKey: keyUpdate.temporalKey,
              keyIndex: keyUpdate.keyIndex,
              receiveSequenceCounter: keyUpdate.receiveSequenceCounter
            )
            recorder.emit(
              .groupKeyUpdate,
              .succeeded,
              "keyIndex=\(keyUpdate.keyIndex)"
            )
          }
          recorder.recordEAPOL(output.response, stage: .eapolTransmit)
          try client.transmitEAPOLFrame(
            ethernetFrame(
              destination: bssid,
              source: Self.stationAddress,
              payload: output.response
            )
          )
        } catch is CancellationError {
          return
        } catch {
          recorder.recordFailure(error)
          stopGroupKeyMonitor()
          try? client.disconnect()
          activeDiagnosticRecorder = nil
          stateChanged(.failed)
          return
        }
      }
    }
  }

  private func stopGroupKeyMonitor() {
    groupKeyMonitorTask?.cancel()
    groupKeyMonitorTask = nil
    if var groupKeyHandshake {
      groupKeyHandshake.clear()
      self.groupKeyHandshake = nil
    }
  }

  private func ethernetFrame(
    destination: Data,
    source: Data,
    payload: Data
  ) -> Data {
    var frame = Data()
    frame.append(destination)
    frame.append(source)
    frame.append(contentsOf: [0x88, 0x8e])
    frame.append(payload)
    return frame
  }
}
