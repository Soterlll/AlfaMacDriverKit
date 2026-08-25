import ApplicationServices
import Carbon.HIToolbox
import Foundation

@main
private enum BluetoothHIDProfileTests {
  static func main() throws {
    try testKeyboardReportDescriptor()
    try testMouseReportDescriptorWithReportID()
    try testSplitDellMouseReports()
    try testBootReports()
    try testKeyboardRepeatEvents()
    testKeyboardRepeatState()
    testDeviceKind()
    testMalformedDescriptor()
  }

  private static func testKeyboardRepeatEvents() throws {
    let letterEvent = try AlfaBluetoothHIDBridge.keyboardEvent(
      usage: 0x04,
      keyDown: true,
      flags: [],
      isRepeat: true
    )
    precondition(
      letterEvent.getIntegerValueField(.keyboardEventKeycode)
        == Int64(kVK_ANSI_A)
    )
    precondition(
      letterEvent.getIntegerValueField(.keyboardEventAutorepeat) == 1
    )

    let deleteEvent = try AlfaBluetoothHIDBridge.keyboardEvent(
      usage: 0x2a,
      keyDown: true,
      flags: [],
      isRepeat: true
    )
    precondition(
      deleteEvent.getIntegerValueField(.keyboardEventKeycode)
        == Int64(kVK_Delete)
    )
    precondition(
      deleteEvent.getIntegerValueField(.keyboardEventAutorepeat) == 1
    )

    let initialEvent = try AlfaBluetoothHIDBridge.keyboardEvent(
      usage: 0x04,
      keyDown: true,
      flags: [],
      isRepeat: false
    )
    precondition(
      initialEvent.getIntegerValueField(.keyboardEventAutorepeat) == 0
    )
  }

  private static func testKeyboardRepeatState() {
    var state = AlfaBluetoothKeyRepeatState()

    state.update(pressedUsages: [0x04])
    precondition(state.activeUsage == 0x04)

    state.update(pressedUsages: [0x04, 0x05])
    precondition(state.activeUsage == 0x05)

    state.update(pressedUsages: [0x04])
    precondition(state.activeUsage == 0x04)

    state.update(pressedUsages: [])
    precondition(state.activeUsage == nil)

    state.update(pressedUsages: [0x2a])
    precondition(state.activeUsage == 0x2a)
  }

  private static func testKeyboardReportDescriptor() throws {
    let descriptor = Data([
      0x05, 0x01, 0x09, 0x06, 0xa1, 0x01,
      0x05, 0x07, 0x19, 0xe0, 0x29, 0xe7,
      0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
      0x95, 0x01, 0x75, 0x08, 0x81, 0x01,
      0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x65,
      0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00,
      0xc0,
    ])
    let decoder = try AlfaBluetoothHIDReportDecoder(descriptor: descriptor)
    let report = try decoder.decode(
      Data([0x02, 0x00, 0x04, 0x05, 0x00, 0x00, 0x00, 0x00])
    )
    precondition(
      report.keyboard
        == AlfaBluetoothKeyboardInput(
          modifierMask: 0x02,
          keys: [0x04, 0x05]
        )
    )
    precondition(report.mouse == nil)
  }

  private static func testMouseReportDescriptorWithReportID() throws {
    let descriptor = Data([
      0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x85, 0x01,
      0x09, 0x01, 0xa1, 0x00,
      0x05, 0x09, 0x19, 0x01, 0x29, 0x03,
      0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01, 0x81, 0x02,
      0x95, 0x01, 0x75, 0x05, 0x81, 0x01,
      0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38,
      0x15, 0x81, 0x25, 0x7f, 0x75, 0x08, 0x95, 0x03, 0x81, 0x06,
      0xc0, 0xc0,
    ])
    let decoder = try AlfaBluetoothHIDReportDecoder(descriptor: descriptor)
    let report = try decoder.decode(Data([0x01, 0x05, 0x0a, 0xf6, 0x01]))
    precondition(report.keyboard == nil)
    precondition(
      report.mouse
        == AlfaBluetoothMouseInput(
          buttons: 0x05,
          deltaX: 10,
          deltaY: -10,
          wheel: 1
        )
    )
  }

  private static func testBootReports() throws {
    let keyboard = try AlfaBluetoothHIDReportDecoder.decodeBootReport(
      Data([0x01, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00]),
      kind: .keyboard
    )
    precondition(keyboard.keyboard?.modifierMask == 0x01)
    precondition(keyboard.keyboard?.keys == [0x04])

    let mouse = try AlfaBluetoothHIDReportDecoder.decodeBootReport(
      Data([0x03, 0xff, 0x02, 0xfe]),
      kind: .mouse
    )
    precondition(
      mouse.mouse
        == AlfaBluetoothMouseInput(
          buttons: 0x03,
          deltaX: -1,
          deltaY: 2,
          wheel: -2
        )
    )
  }

  private static func testSplitDellMouseReports() throws {
    let descriptor = Data([
      0x05, 0x01, 0x09, 0x02, 0xa1, 0x01, 0x85, 0x01,
      0x09, 0x01, 0xa1, 0x00, 0x95, 0x05, 0x75, 0x01,
      0x05, 0x09, 0x19, 0x01, 0x29, 0x05, 0x15, 0x00,
      0x25, 0x01, 0x81, 0x02, 0x95, 0x01, 0x75, 0x03,
      0x81, 0x01, 0x75, 0x08, 0x95, 0x01, 0x05, 0x01,
      0x09, 0x38, 0x15, 0x81, 0x25, 0x7f, 0x81, 0x06,
      0x05, 0x0c, 0x0a, 0x38, 0x02, 0x95, 0x01, 0x81,
      0x06, 0xc0, 0x85, 0x02, 0x09, 0x01, 0xa1, 0x00,
      0x75, 0x0c, 0x95, 0x02, 0x05, 0x01, 0x09, 0x30,
      0x09, 0x31, 0x16, 0x01, 0xf8, 0x26, 0xff, 0x07,
      0x81, 0x06, 0xc0, 0xc0,
    ])
    let decoder = try AlfaBluetoothHIDReportDecoder(descriptor: descriptor)
    let buttonReport = try decoder.decode(Data([0x01, 0x02, 0x00, 0x00]))
    let movementReport = try decoder.decode(Data([0x02, 0x01, 0x20, 0x00]))

    precondition(buttonReport.mouse?.buttons == 0x02)
    precondition(buttonReport.mouse?.updatesButtons == true)
    precondition(movementReport.mouse?.deltaX == 1)
    precondition(movementReport.mouse?.deltaY == 2)
    precondition(movementReport.mouse?.updatesButtons == false)
    precondition(
      AlfaBluetoothHIDBridge.resolvedButtons(
        currentButtons: buttonReport.mouse?.buttons ?? 0,
        input: movementReport.mouse!
      ) == 0x02
    )

    let rightDrag = AlfaBluetoothHIDBridge.movementEvent(buttons: 0x02)
    precondition(rightDrag.type == .rightMouseDragged)
    precondition(rightDrag.button == .right)
    precondition(rightDrag.buttonNumber == 1)

    let auxiliaryDrag = AlfaBluetoothHIDBridge.movementEvent(buttons: 0x04)
    precondition(auxiliaryDrag.type == .otherMouseDragged)
    precondition(auxiliaryDrag.buttonNumber == 2)
  }

  private static func testDeviceKind() {
    precondition(
      AlfaBluetoothHIDDeviceKind(classOfDevice: 0x0540) == .keyboard
    )
    precondition(
      AlfaBluetoothHIDDeviceKind(classOfDevice: 0x0580) == .mouse
    )
    precondition(
      AlfaBluetoothHIDDeviceKind(classOfDevice: 0x05c0) == .combo
    )
    precondition(
      AlfaBluetoothHIDDeviceKind(classOfDevice: 0x240404) == .unknown
    )
  }

  private static func testMalformedDescriptor() {
    do {
      _ = try AlfaBluetoothHIDReportDecoder(descriptor: Data([0x75]))
      preconditionFailure("Expected a malformed descriptor error")
    } catch AlfaBluetoothHIDProfileError.malformedReportDescriptor {
    } catch {
      preconditionFailure("Unexpected error: \(error)")
    }
  }
}
