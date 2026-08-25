import Foundation
import IOKit

protocol DiagnosticSnapshotTransport {
  func fetchSnapshotData() throws -> Data
}

struct DiagnosticClient {
  private let transport: any DiagnosticSnapshotTransport

  init(transport: any DiagnosticSnapshotTransport) {
    self.transport = transport
  }

  func collectSnapshot() throws -> DiagnosticSnapshot {
    try DiagnosticSnapshotDecoder.decode(transport.fetchSnapshotData())
  }
}

enum IOKitDiagnosticTransportError: Error, Equatable {
  case serviceNotFound
  case openFailed(kern_return_t)
  case requestFailed(kern_return_t)
  case invalidOutputSize(Int)
}

struct IOKitDiagnosticTransport: DiagnosticSnapshotTransport {
  private static let serviceName =
    "com.MohallabKanan.AlfaMacDriver.AlfaUsbDriver"
  private static let connectionType: UInt32 = 0
  private static let snapshotSelector: UInt32 = 0

  func fetchSnapshotData() throws -> Data {
    guard let matching = IOServiceNameMatching(Self.serviceName) else {
      throw IOKitDiagnosticTransportError.serviceNotFound
    }

    let service = IOServiceGetMatchingService(kIOMainPortDefault, matching)
    guard service != IO_OBJECT_NULL else {
      throw IOKitDiagnosticTransportError.serviceNotFound
    }
    defer { IOObjectRelease(service) }

    var connection = io_connect_t()
    let openResult = IOServiceOpen(
      service,
      mach_task_self_,
      Self.connectionType,
      &connection
    )
    guard openResult == kIOReturnSuccess else {
      throw IOKitDiagnosticTransportError.openFailed(openResult)
    }
    defer { IOServiceClose(connection) }

    var bytes = [UInt8](repeating: 0, count: DiagnosticSnapshotDecoder.wireSize)
    var outputSize = bytes.count
    let requestResult = bytes.withUnsafeMutableBytes { outputBuffer in
      IOConnectCallStructMethod(
        connection,
        Self.snapshotSelector,
        nil,
        0,
        outputBuffer.baseAddress,
        &outputSize
      )
    }
    guard requestResult == kIOReturnSuccess else {
      throw IOKitDiagnosticTransportError.requestFailed(requestResult)
    }
    guard outputSize == DiagnosticSnapshotDecoder.wireSize else {
      throw IOKitDiagnosticTransportError.invalidOutputSize(outputSize)
    }
    return Data(bytes)
  }
}
