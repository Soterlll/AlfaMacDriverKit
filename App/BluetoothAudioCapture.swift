@preconcurrency import AVFoundation
import CoreAudio
import Foundation

enum AlfaBluetoothAudioCaptureError: LocalizedError {
  case usageDescriptionMissing
  case coreAudio(operation: String, status: OSStatus)
  case unsupportedTapFormat
  case converterInitializationFailed
  case conversionFailed(String)

  var errorDescription: String? {
    switch self {
    case .usageDescriptionMissing:
      "The application bundle is missing NSAudioCaptureUsageDescription."
    case .coreAudio(let operation, let status):
      "Core Audio failed during \(operation) with OSStatus \(status)."
    case .unsupportedTapFormat:
      "The system audio tap returned an unsupported PCM format."
    case .converterInitializationFailed:
      "The system audio converter could not be initialized."
    case .conversionFailed(let detail):
      "System audio conversion failed: \(detail)"
    }
  }
}

private struct AlfaCapturedAudioChunk: Sendable {
  let frameCount: AVAudioFrameCount
  let buffers: [Data]
}

struct AlfaBluetoothAudioCaptureSnapshot: Sendable {
  let capturedFrames: UInt64
  let droppedFrames: UInt64
  let rawNonzeroBytes: UInt64
  let convertedPCMBytes: UInt64
  let nonzeroSamples: UInt64
  let peakMagnitude: UInt32
  let outputVolume: Float32
  let outputMuted: Bool
  let outputGain: Float32
}

private struct AlfaSystemOutputVolumeSnapshot: Sendable {
  static let fullVolume = Self(volume: 1, muted: false, gain: 1)

  let volume: Float32
  let muted: Bool
  let gain: Float32
}

private final class AlfaSystemOutputVolumeMonitor: @unchecked Sendable {
  private let deviceID: AudioObjectID
  private let listenerQueue = DispatchQueue(
    label: "com.MohallabKanan.AlfaMacDriver.bluetooth-output-volume"
  )
  private let stateLock = NSLock()
  private var current = AlfaSystemOutputVolumeSnapshot.fullVolume
  private var listener: AudioObjectPropertyListenerBlock?
  private var listensForVolume = false
  private var listensForMute = false

  init(deviceID: AudioObjectID) throws {
    self.deviceID = deviceID
    current = Self.readSnapshot(deviceID: deviceID)

    let listener: AudioObjectPropertyListenerBlock = { [weak self] _, _ in
      self?.refresh()
    }
    self.listener = listener

    var volumeAddress = Self.volumeAddress
    if AudioObjectHasProperty(deviceID, &volumeAddress) {
      let status = AudioObjectAddPropertyListenerBlock(
        deviceID,
        &volumeAddress,
        listenerQueue,
        listener
      )
      guard status == noErr else {
        throw AlfaBluetoothAudioCaptureError.coreAudio(
          operation: "monitoring the output volume",
          status: status
        )
      }
      listensForVolume = true
    }

    var muteAddress = Self.muteAddress
    if AudioObjectHasProperty(deviceID, &muteAddress) {
      let status = AudioObjectAddPropertyListenerBlock(
        deviceID,
        &muteAddress,
        listenerQueue,
        listener
      )
      guard status == noErr else {
        if listensForVolume {
          _ = AudioObjectRemovePropertyListenerBlock(
            deviceID,
            &volumeAddress,
            listenerQueue,
            listener
          )
          listensForVolume = false
        }
        throw AlfaBluetoothAudioCaptureError.coreAudio(
          operation: "monitoring output mute",
          status: status
        )
      }
      listensForMute = true
    }
  }

  deinit {
    guard let listener else {
      return
    }
    if listensForVolume {
      var address = Self.volumeAddress
      _ = AudioObjectRemovePropertyListenerBlock(
        deviceID,
        &address,
        listenerQueue,
        listener
      )
    }
    if listensForMute {
      var address = Self.muteAddress
      _ = AudioObjectRemovePropertyListenerBlock(
        deviceID,
        &address,
        listenerQueue,
        listener
      )
    }
  }

  func snapshot() -> AlfaSystemOutputVolumeSnapshot {
    stateLock.lock()
    defer { stateLock.unlock() }
    return current
  }

  private func refresh() {
    let updated = Self.readSnapshot(deviceID: deviceID)
    stateLock.lock()
    current = updated
    stateLock.unlock()
  }

  private static func readSnapshot(
    deviceID: AudioObjectID
  ) -> AlfaSystemOutputVolumeSnapshot {
    let volume = readFloat(
      deviceID: deviceID,
      address: volumeAddress,
      fallback: 1
    )
    let muted =
      readUInt32(
        deviceID: deviceID,
        address: muteAddress,
        fallback: 0
      ) != 0
    guard !muted, volume > 0 else {
      return AlfaSystemOutputVolumeSnapshot(
        volume: volume,
        muted: muted,
        gain: 0
      )
    }
    let decibels = readFloat(
      deviceID: deviceID,
      address: decibelAddress,
      fallback: .nan
    )
    let gain =
      decibels.isFinite
      ? AlfaBluetoothPCMVolume.linearGain(decibels: decibels)
      : min(max(volume, 0), 1)
    return AlfaSystemOutputVolumeSnapshot(
      volume: volume,
      muted: muted,
      gain: gain
    )
  }

  private static func readFloat(
    deviceID: AudioObjectID,
    address: AudioObjectPropertyAddress,
    fallback: Float32
  ) -> Float32 {
    var address = address
    guard AudioObjectHasProperty(deviceID, &address) else {
      return fallback
    }
    var value: Float32 = 0
    var size = UInt32(MemoryLayout.size(ofValue: value))
    guard
      AudioObjectGetPropertyData(
        deviceID,
        &address,
        0,
        nil,
        &size,
        &value
      ) == noErr
    else {
      return fallback
    }
    return value
  }

  private static func readUInt32(
    deviceID: AudioObjectID,
    address: AudioObjectPropertyAddress,
    fallback: UInt32
  ) -> UInt32 {
    var address = address
    guard AudioObjectHasProperty(deviceID, &address) else {
      return fallback
    }
    var value: UInt32 = 0
    var size = UInt32(MemoryLayout.size(ofValue: value))
    guard
      AudioObjectGetPropertyData(
        deviceID,
        &address,
        0,
        nil,
        &size,
        &value
      ) == noErr
    else {
      return fallback
    }
    return value
  }

  private static let volumeAddress = AudioObjectPropertyAddress(
    mSelector: kAudioDevicePropertyVolumeScalar,
    mScope: kAudioDevicePropertyScopeOutput,
    mElement: kAudioObjectPropertyElementMain
  )
  private static let decibelAddress = AudioObjectPropertyAddress(
    mSelector: kAudioDevicePropertyVolumeDecibels,
    mScope: kAudioDevicePropertyScopeOutput,
    mElement: kAudioObjectPropertyElementMain
  )
  private static let muteAddress = AudioObjectPropertyAddress(
    mSelector: kAudioDevicePropertyMute,
    mScope: kAudioDevicePropertyScopeOutput,
    mElement: kAudioObjectPropertyElementMain
  )
}

private final class AlfaAudioConverterInput: @unchecked Sendable {
  let buffer: AVAudioPCMBuffer
  var supplied = false

  init(buffer: AVAudioPCMBuffer) {
    self.buffer = buffer
  }
}

final class AlfaSystemAudioTap: @unchecked Sendable {
  typealias PCMHandler = @Sendable (Data) throws -> Void

  private let sampleRate: Double
  private let pcmHandler: PCMHandler
  private let captureQueue = DispatchQueue(
    label: "com.MohallabKanan.AlfaMacDriver.bluetooth-audio-capture",
    qos: .userInteractive
  )
  private let conversionQueue = DispatchQueue(
    label: "com.MohallabKanan.AlfaMacDriver.bluetooth-audio-conversion",
    qos: .userInitiated
  )
  private let stateLock = NSLock()

  private var tapID = AudioObjectID(kAudioObjectUnknown)
  private var aggregateDeviceID = AudioObjectID(kAudioObjectUnknown)
  private var ioProcID: AudioDeviceIOProcID?
  private var inputFormat: AVAudioFormat?
  private var outputFormat: AVAudioFormat?
  private var converter: AVAudioConverter?
  private var volumeMonitor: AlfaSystemOutputVolumeMonitor?
  private var pendingChunks = 0
  private var failure: Error?
  private var running = false
  private var capturedFrames: UInt64 = 0
  private var droppedFrames: UInt64 = 0
  private var rawNonzeroBytes: UInt64 = 0
  private var convertedPCMBytes: UInt64 = 0
  private var nonzeroSamples: UInt64 = 0
  private var peakMagnitude: UInt32 = 0

  init(sampleRate: Double, pcmHandler: @escaping PCMHandler) {
    self.sampleRate = sampleRate
    self.pcmHandler = pcmHandler
  }

  deinit {
    stop()
  }

  func start() throws {
    stateLock.lock()
    let alreadyRunning = running
    stateLock.unlock()
    guard !alreadyRunning else {
      return
    }
    guard
      let usageDescription = Bundle.main.object(
        forInfoDictionaryKey: "NSAudioCaptureUsageDescription"
      ) as? String,
      !usageDescription.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
    else {
      throw AlfaBluetoothAudioCaptureError.usageDescriptionMissing
    }

    do {
      let description = CATapDescription(
        stereoGlobalTapButExcludeProcesses: []
      )
      description.name = "Alfa Bluetooth Audio"
      description.isPrivate = true
      description.muteBehavior = .mutedWhenTapped

      var createdTapID = AudioObjectID(kAudioObjectUnknown)
      try Self.check(
        AudioHardwareCreateProcessTap(description, &createdTapID),
        operation: "creating the system audio tap"
      )
      tapID = createdTapID

      var streamDescription = AudioStreamBasicDescription()
      var formatSize = UInt32(MemoryLayout.size(ofValue: streamDescription))
      var formatAddress = AudioObjectPropertyAddress(
        mSelector: kAudioTapPropertyFormat,
        mScope: kAudioObjectPropertyScopeGlobal,
        mElement: kAudioObjectPropertyElementMain
      )
      try Self.check(
        AudioObjectGetPropertyData(
          tapID,
          &formatAddress,
          0,
          nil,
          &formatSize,
          &streamDescription
        ),
        operation: "reading the system audio tap format"
      )
      guard
        let inputFormat = AVAudioFormat(
          streamDescription: &streamDescription
        ),
        let outputFormat = AVAudioFormat(
          commonFormat: .pcmFormatInt16,
          sampleRate: sampleRate,
          channels: 2,
          interleaved: true
        )
      else {
        throw AlfaBluetoothAudioCaptureError.unsupportedTapFormat
      }
      guard
        let converter = AVAudioConverter(
          from: inputFormat,
          to: outputFormat
        )
      else {
        throw AlfaBluetoothAudioCaptureError.converterInitializationFailed
      }
      self.inputFormat = inputFormat
      self.outputFormat = outputFormat
      self.converter = converter

      var tapUIDReference: Unmanaged<CFString>?
      var uidSize = UInt32(
        MemoryLayout<Unmanaged<CFString>?>.size
      )
      var uidAddress = AudioObjectPropertyAddress(
        mSelector: kAudioTapPropertyUID,
        mScope: kAudioObjectPropertyScopeGlobal,
        mElement: kAudioObjectPropertyElementMain
      )
      try Self.check(
        AudioObjectGetPropertyData(
          tapID,
          &uidAddress,
          0,
          nil,
          &uidSize,
          &tapUIDReference
        ),
        operation: "reading the system audio tap identifier"
      )
      guard let tapUIDReference else {
        throw AlfaBluetoothAudioCaptureError.unsupportedTapFormat
      }
      let tapUID = tapUIDReference.takeRetainedValue()
      let outputDevice = try Self.defaultOutputDevice()
      volumeMonitor = try AlfaSystemOutputVolumeMonitor(
        deviceID: outputDevice.id
      )

      let aggregateDescription: [String: Any] = [
        kAudioAggregateDeviceNameKey: "Alfa Bluetooth Audio",
        kAudioAggregateDeviceUIDKey: UUID().uuidString,
        kAudioAggregateDeviceSubDeviceListKey: [
          [kAudioSubDeviceUIDKey: outputDevice.uid]
        ],
        kAudioAggregateDeviceMainSubDeviceKey: outputDevice.uid,
        kAudioAggregateDeviceIsPrivateKey: true,
        kAudioAggregateDeviceTapAutoStartKey: true,
      ]
      var createdAggregateID = AudioObjectID(kAudioObjectUnknown)
      try Self.check(
        AudioHardwareCreateAggregateDevice(
          aggregateDescription as CFDictionary,
          &createdAggregateID
        ),
        operation: "creating the private tap audio device"
      )
      aggregateDeviceID = createdAggregateID

      var tapList: CFArray? = [tapUID] as CFArray
      var tapListAddress = AudioObjectPropertyAddress(
        mSelector: kAudioAggregateDevicePropertyTapList,
        mScope: kAudioObjectPropertyScopeGlobal,
        mElement: kAudioObjectPropertyElementMain
      )
      let tapListSize = UInt32(MemoryLayout<CFArray?>.size)
      let tapListStatus = withUnsafeMutablePointer(to: &tapList) {
        AudioObjectSetPropertyData(
          aggregateDeviceID,
          &tapListAddress,
          0,
          nil,
          tapListSize,
          $0
        )
      }
      try Self.check(
        tapListStatus,
        operation: "attaching the system audio tap"
      )

      var createdIOProcID: AudioDeviceIOProcID?
      try Self.check(
        AudioDeviceCreateIOProcIDWithBlock(
          &createdIOProcID,
          aggregateDeviceID,
          captureQueue
        ) { [weak self] _, inputData, _, _, _ in
          self?.capture(inputData)
        },
        operation: "creating the system audio reader"
      )
      guard let createdIOProcID else {
        throw AlfaBluetoothAudioCaptureError.unsupportedTapFormat
      }
      ioProcID = createdIOProcID
      try Self.check(
        AudioDeviceStart(aggregateDeviceID, createdIOProcID),
        operation: "starting system audio capture"
      )
      stateLock.lock()
      failure = nil
      capturedFrames = 0
      droppedFrames = 0
      rawNonzeroBytes = 0
      convertedPCMBytes = 0
      nonzeroSamples = 0
      peakMagnitude = 0
      running = true
      stateLock.unlock()
    } catch {
      stop()
      throw error
    }
  }

  func stop() {
    stateLock.lock()
    running = false
    stateLock.unlock()

    if aggregateDeviceID != kAudioObjectUnknown, let ioProcID {
      _ = AudioDeviceStop(aggregateDeviceID, ioProcID)
      _ = AudioDeviceDestroyIOProcID(aggregateDeviceID, ioProcID)
      self.ioProcID = nil
    }
    if aggregateDeviceID != kAudioObjectUnknown {
      _ = AudioHardwareDestroyAggregateDevice(aggregateDeviceID)
      aggregateDeviceID = kAudioObjectUnknown
    }
    if tapID != kAudioObjectUnknown {
      _ = AudioHardwareDestroyProcessTap(tapID)
      tapID = kAudioObjectUnknown
    }
    converter = nil
    inputFormat = nil
    outputFormat = nil
    stateLock.lock()
    volumeMonitor = nil
    stateLock.unlock()
  }

  func throwIfFailed() throws {
    stateLock.lock()
    let failure = failure
    stateLock.unlock()
    if let failure {
      throw failure
    }
  }

  func snapshot() -> AlfaBluetoothAudioCaptureSnapshot {
    stateLock.lock()
    let capturedFrames = capturedFrames
    let droppedFrames = droppedFrames
    let rawNonzeroBytes = rawNonzeroBytes
    let convertedPCMBytes = convertedPCMBytes
    let nonzeroSamples = nonzeroSamples
    let peakMagnitude = peakMagnitude
    let volumeMonitor = volumeMonitor
    stateLock.unlock()
    let output = volumeMonitor?.snapshot() ?? .fullVolume
    return AlfaBluetoothAudioCaptureSnapshot(
      capturedFrames: capturedFrames,
      droppedFrames: droppedFrames,
      rawNonzeroBytes: rawNonzeroBytes,
      convertedPCMBytes: convertedPCMBytes,
      nonzeroSamples: nonzeroSamples,
      peakMagnitude: peakMagnitude,
      outputVolume: output.volume,
      outputMuted: output.muted,
      outputGain: output.gain
    )
  }

  private func capture(_ inputData: UnsafePointer<AudioBufferList>) {
    guard let inputFormat else {
      return
    }
    let audioBuffers = UnsafeMutableAudioBufferListPointer(
      UnsafeMutablePointer(mutating: inputData)
    )
    guard let firstBuffer = audioBuffers.first,
      firstBuffer.mData != nil,
      inputFormat.streamDescription.pointee.mBytesPerFrame > 0
    else {
      return
    }
    let frameCount = AVAudioFrameCount(
      firstBuffer.mDataByteSize
        / inputFormat.streamDescription.pointee.mBytesPerFrame
    )
    guard frameCount > 0 else {
      return
    }

    stateLock.lock()
    guard running, failure == nil else {
      stateLock.unlock()
      return
    }
    capturedFrames &+= UInt64(frameCount)
    guard pendingChunks < 8 else {
      droppedFrames &+= UInt64(frameCount)
      stateLock.unlock()
      return
    }
    pendingChunks += 1
    stateLock.unlock()

    let buffers = audioBuffers.map { audioBuffer -> Data in
      guard let data = audioBuffer.mData, audioBuffer.mDataByteSize > 0 else {
        return Data()
      }
      return Data(bytes: data, count: Int(audioBuffer.mDataByteSize))
    }
    let chunk = AlfaCapturedAudioChunk(
      frameCount: frameCount,
      buffers: buffers
    )
    conversionQueue.async { [weak self] in
      guard let self else {
        return
      }
      defer {
        stateLock.lock()
        pendingChunks -= 1
        stateLock.unlock()
      }
      do {
        let chunkNonzeroBytes = Self.nonzeroByteCount(in: chunk.buffers)
        let pcm = try convert(chunk)
        if !pcm.isEmpty {
          stateLock.lock()
          let volumeMonitor = volumeMonitor
          stateLock.unlock()
          let output = volumeMonitor?.snapshot() ?? .fullVolume
          let adjustedPCM = AlfaBluetoothPCMVolume.apply(
            to: pcm,
            gain: output.gain
          )
          try pcmHandler(adjustedPCM)
          let levels = Self.sampleLevels(adjustedPCM)
          stateLock.lock()
          rawNonzeroBytes &+= chunkNonzeroBytes
          convertedPCMBytes &+= UInt64(pcm.count)
          nonzeroSamples &+= levels.nonzeroSamples
          peakMagnitude = max(peakMagnitude, levels.peakMagnitude)
          stateLock.unlock()
        }
      } catch {
        recordFailure(error)
      }
    }
  }

  private func convert(_ chunk: AlfaCapturedAudioChunk) throws -> Data {
    guard let inputFormat, let outputFormat, let converter,
      let inputBuffer = AVAudioPCMBuffer(
        pcmFormat: inputFormat,
        frameCapacity: chunk.frameCount
      )
    else {
      throw AlfaBluetoothAudioCaptureError.converterInitializationFailed
    }
    inputBuffer.frameLength = chunk.frameCount
    let destinationBuffers = UnsafeMutableAudioBufferListPointer(
      inputBuffer.mutableAudioBufferList
    )
    guard destinationBuffers.count == chunk.buffers.count else {
      throw AlfaBluetoothAudioCaptureError.unsupportedTapFormat
    }
    for (destination, source) in zip(destinationBuffers, chunk.buffers) {
      guard let data = destination.mData,
        source.count <= Int(destination.mDataByteSize)
      else {
        throw AlfaBluetoothAudioCaptureError.unsupportedTapFormat
      }
      source.copyBytes(
        to: data.assumingMemoryBound(to: UInt8.self),
        count: source.count
      )
    }

    let ratio = outputFormat.sampleRate / inputFormat.sampleRate
    let outputCapacity = AVAudioFrameCount(
      ceil(Double(chunk.frameCount) * ratio) + 64
    )
    guard
      let outputBuffer = AVAudioPCMBuffer(
        pcmFormat: outputFormat,
        frameCapacity: outputCapacity
      )
    else {
      throw AlfaBluetoothAudioCaptureError.converterInitializationFailed
    }

    converter.reset()
    let converterInput = AlfaAudioConverterInput(buffer: inputBuffer)
    var conversionError: NSError?
    let status = converter.convert(
      to: outputBuffer,
      error: &conversionError
    ) { _, inputStatus in
      if converterInput.supplied {
        inputStatus.pointee = .endOfStream
        return nil
      }
      converterInput.supplied = true
      inputStatus.pointee = .haveData
      return converterInput.buffer
    }
    guard status != .error else {
      throw AlfaBluetoothAudioCaptureError.conversionFailed(
        conversionError?.localizedDescription ?? "unknown converter error"
      )
    }
    let outputBuffers = UnsafeMutableAudioBufferListPointer(
      UnsafeMutablePointer(mutating: outputBuffer.audioBufferList)
    )
    guard let output = outputBuffers.first, let data = output.mData else {
      return Data()
    }
    return Data(bytes: data, count: Int(output.mDataByteSize))
  }

  private func recordFailure(_ error: Error) {
    stateLock.lock()
    if failure == nil {
      failure = error
    }
    stateLock.unlock()
  }

  private static func nonzeroByteCount(in buffers: [Data]) -> UInt64 {
    buffers.reduce(into: UInt64(0)) { total, buffer in
      total &+= buffer.withUnsafeBytes { bytes in
        bytes.reduce(into: UInt64(0)) { count, byte in
          if byte != 0 {
            count &+= 1
          }
        }
      }
    }
  }

  private static func defaultOutputDevice() throws -> (
    id: AudioObjectID, uid: CFString
  ) {
    var deviceID = AudioObjectID(kAudioObjectUnknown)
    var deviceSize = UInt32(MemoryLayout<AudioObjectID>.size)
    var defaultOutputAddress = AudioObjectPropertyAddress(
      mSelector: kAudioHardwarePropertyDefaultOutputDevice,
      mScope: kAudioObjectPropertyScopeGlobal,
      mElement: kAudioObjectPropertyElementMain
    )
    try check(
      AudioObjectGetPropertyData(
        AudioObjectID(kAudioObjectSystemObject),
        &defaultOutputAddress,
        0,
        nil,
        &deviceSize,
        &deviceID
      ),
      operation: "reading the default output audio device"
    )
    guard deviceID != kAudioObjectUnknown else {
      throw AlfaBluetoothAudioCaptureError.unsupportedTapFormat
    }

    var uidReference: Unmanaged<CFString>?
    var uidSize = UInt32(MemoryLayout<Unmanaged<CFString>?>.size)
    var uidAddress = AudioObjectPropertyAddress(
      mSelector: kAudioDevicePropertyDeviceUID,
      mScope: kAudioObjectPropertyScopeGlobal,
      mElement: kAudioObjectPropertyElementMain
    )
    try check(
      AudioObjectGetPropertyData(
        deviceID,
        &uidAddress,
        0,
        nil,
        &uidSize,
        &uidReference
      ),
      operation: "reading the default output audio device identifier"
    )
    guard let uidReference else {
      throw AlfaBluetoothAudioCaptureError.unsupportedTapFormat
    }
    return (deviceID, uidReference.takeRetainedValue())
  }

  private static func sampleLevels(
    _ pcm: Data
  ) -> (nonzeroSamples: UInt64, peakMagnitude: UInt32) {
    let bytes = [UInt8](pcm)
    guard bytes.count >= 2 else {
      return (0, 0)
    }
    var nonzeroSamples: UInt64 = 0
    var peakMagnitude: UInt32 = 0
    for offset in stride(from: 0, to: bytes.count - 1, by: 2) {
      let bits = UInt16(bytes[offset]) | (UInt16(bytes[offset + 1]) << 8)
      let sample = Int(Int16(bitPattern: bits))
      guard sample != 0 else {
        continue
      }
      nonzeroSamples &+= 1
      peakMagnitude = max(peakMagnitude, UInt32(abs(sample)))
    }
    return (nonzeroSamples, peakMagnitude)
  }

  private static func check(_ status: OSStatus, operation: String) throws {
    guard status == noErr else {
      throw AlfaBluetoothAudioCaptureError.coreAudio(
        operation: operation,
        status: status
      )
    }
  }
}
