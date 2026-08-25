import AppKit
import ApplicationServices
import Carbon.HIToolbox
import Foundation
import OSLog

private let alfaBluetoothHIDBridgeLogger = Logger(
  subsystem: "com.MohallabKanan.AlfaMacDriver",
  category: "BluetoothHIDBridge"
)

enum AlfaBluetoothHIDBridgeError: LocalizedError {
  case accessibilityPermissionRequired
  case unsupportedKeyboardUsage(UInt8)
  case eventCreationFailed

  var errorDescription: String? {
    switch self {
    case .accessibilityPermissionRequired:
      "Remove any older AlfaMacDriver entry from System Settings > Privacy & Security > Accessibility, add this exact app, enable it, and relaunch the app."
    case .unsupportedKeyboardUsage(let usage):
      "The Bluetooth keyboard sent unsupported HID usage 0x\(String(usage, radix: 16))."
    case .eventCreationFailed:
      "macOS could not create the Bluetooth HID input event."
    }
  }
}

struct AlfaBluetoothKeyboardInput: Equatable, Sendable {
  let modifierMask: UInt8
  let keys: Set<UInt8>
}

struct AlfaBluetoothMouseInput: Equatable, Sendable {
  let buttons: UInt8
  let deltaX: Int32
  let deltaY: Int32
  let wheel: Int32
  let updatesButtons: Bool

  init(
    buttons: UInt8,
    deltaX: Int32,
    deltaY: Int32,
    wheel: Int32,
    updatesButtons: Bool = true
  ) {
    self.buttons = buttons
    self.deltaX = deltaX
    self.deltaY = deltaY
    self.wheel = wheel
    self.updatesButtons = updatesButtons
  }
}

struct AlfaBluetoothKeyRepeatState: Equatable, Sendable {
  private(set) var pressedUsages: [UInt8] = []

  var activeUsage: UInt8? {
    pressedUsages.last
  }

  mutating func update(pressedUsages usages: Set<UInt8>) {
    pressedUsages.removeAll { !usages.contains($0) }
    let trackedUsages = Set(pressedUsages)
    pressedUsages.append(
      contentsOf: usages.subtracting(trackedUsages).sorted()
    )
  }
}

final class AlfaBluetoothHIDBridge: @unchecked Sendable {
  private var keyboardState = AlfaBluetoothKeyboardInput(
    modifierMask: 0,
    keys: []
  )
  private var mouseButtons: UInt8 = 0
  private let keyRepeatQueue = DispatchQueue(
    label: "com.MohallabKanan.AlfaMacDriver.bluetooth-key-repeat"
  )
  private let keyRepeatLock = NSLock()
  private var keyRepeatState = AlfaBluetoothKeyRepeatState()
  private var keyRepeatTimer: DispatchSourceTimer?
  private var keyRepeatFlags: CGEventFlags = []
  private var keyRepeatGeneration: UInt64 = 0

  deinit {
    cancelKeyboardRepeat(resetState: true)
  }

  static func hasAccessibilityPermission(prompt: Bool) -> Bool {
    let options =
      [
        "AXTrustedCheckOptionPrompt": prompt
      ] as CFDictionary
    return AXIsProcessTrustedWithOptions(options)
  }

  func submit(keyboard input: AlfaBluetoothKeyboardInput) throws {
    try requireAccessibilityPermission()
    let previousModifierUsages = Self.modifierUsages(
      mask: keyboardState.modifierMask
    )
    let modifierUsages = Self.modifierUsages(mask: input.modifierMask)
    let previousUsages = keyboardState.keys.union(previousModifierUsages)
    let usages = input.keys.union(modifierUsages)
    let flags = Self.eventFlags(modifierMask: input.modifierMask)

    updateKeyboardRepeat(pressedUsages: input.keys, flags: flags)
    do {
      for usage in previousUsages.subtracting(usages).sorted() {
        try postKeyboard(usage: usage, keyDown: false, flags: flags)
      }
      for usage in usages.subtracting(previousUsages).sorted() {
        try postKeyboard(usage: usage, keyDown: true, flags: flags)
      }
      keyboardState = input
    } catch {
      cancelKeyboardRepeat(resetState: true)
      throw error
    }
  }

  func submit(mouse input: AlfaBluetoothMouseInput) throws {
    try requireAccessibilityPermission()
    let buttons = Self.resolvedButtons(
      currentButtons: mouseButtons,
      input: input
    )
    let cursor = CGEvent(source: nil)?.location ?? .zero
    let destination = CGPoint(
      x: cursor.x + CGFloat(input.deltaX),
      y: cursor.y + CGFloat(input.deltaY)
    )
    let changedButtons = mouseButtons ^ buttons
    for index: UInt8 in 0..<5 where changedButtons & (1 << index) != 0 {
      let pressed = buttons & (1 << index) != 0
      try postMouseButton(
        index: index,
        pressed: pressed,
        location: destination
      )
    }
    if input.deltaX != 0 || input.deltaY != 0 {
      let movement = Self.movementEvent(buttons: buttons)
      guard
        let event = CGEvent(
          mouseEventSource: nil,
          mouseType: movement.type,
          mouseCursorPosition: destination,
          mouseButton: movement.button
        )
      else {
        throw AlfaBluetoothHIDBridgeError.eventCreationFailed
      }
      event.setIntegerValueField(
        .mouseEventButtonNumber,
        value: movement.buttonNumber
      )
      event.setIntegerValueField(.mouseEventDeltaX, value: Int64(input.deltaX))
      event.setIntegerValueField(.mouseEventDeltaY, value: Int64(input.deltaY))
      event.post(tap: .cghidEventTap)
    }
    if input.wheel != 0 {
      guard
        let event = CGEvent(
          scrollWheelEvent2Source: nil,
          units: .line,
          wheelCount: 1,
          wheel1: input.wheel,
          wheel2: 0,
          wheel3: 0
        )
      else {
        throw AlfaBluetoothHIDBridgeError.eventCreationFailed
      }
      event.post(tap: .cghidEventTap)
    }
    mouseButtons = buttons
  }

  static func resolvedButtons(
    currentButtons: UInt8,
    input: AlfaBluetoothMouseInput
  ) -> UInt8 {
    input.updatesButtons ? input.buttons : currentButtons
  }

  static func movementEvent(
    buttons: UInt8
  ) -> (type: CGEventType, button: CGMouseButton, buttonNumber: Int64) {
    if buttons & 0x01 != 0 {
      return (.leftMouseDragged, .left, 0)
    }
    if buttons & 0x02 != 0 {
      return (.rightMouseDragged, .right, 1)
    }
    for index: UInt8 in 2..<5 where buttons & (1 << index) != 0 {
      return (.otherMouseDragged, .center, Int64(index))
    }
    return (.mouseMoved, .left, 0)
  }

  private func requireAccessibilityPermission() throws {
    guard Self.hasAccessibilityPermission(prompt: false) else {
      throw AlfaBluetoothHIDBridgeError.accessibilityPermissionRequired
    }
  }

  private func postKeyboard(
    usage: UInt8,
    keyDown: Bool,
    flags: CGEventFlags,
    isRepeat: Bool = false
  ) throws {
    let event = try Self.keyboardEvent(
      usage: usage,
      keyDown: keyDown,
      flags: flags,
      isRepeat: isRepeat
    )
    event.post(tap: .cghidEventTap)
  }

  static func keyboardEvent(
    usage: UInt8,
    keyDown: Bool,
    flags: CGEventFlags,
    isRepeat: Bool
  ) throws -> CGEvent {
    guard let keyCode = Self.keyCode(for: usage) else {
      throw AlfaBluetoothHIDBridgeError.unsupportedKeyboardUsage(usage)
    }
    guard
      let event = CGEvent(
        keyboardEventSource: nil,
        virtualKey: keyCode,
        keyDown: keyDown
      )
    else {
      throw AlfaBluetoothHIDBridgeError.eventCreationFailed
    }
    event.flags = flags
    event.setIntegerValueField(
      .keyboardEventAutorepeat,
      value: isRepeat ? 1 : 0
    )
    return event
  }

  private func updateKeyboardRepeat(
    pressedUsages: Set<UInt8>,
    flags: CGEventFlags
  ) {
    let delayNanoseconds = Self.nanoseconds(
      seconds: NSEvent.keyRepeatDelay,
      minimum: 0
    )
    let intervalNanoseconds = Self.nanoseconds(
      seconds: NSEvent.keyRepeatInterval,
      minimum: 0.001
    )

    keyRepeatLock.lock()
    defer { keyRepeatLock.unlock() }

    let previousUsage = keyRepeatState.activeUsage
    keyRepeatState.update(pressedUsages: pressedUsages)
    keyRepeatFlags = flags
    guard keyRepeatState.activeUsage != previousUsage else {
      return
    }

    keyRepeatGeneration &+= 1
    keyRepeatTimer?.cancel()
    keyRepeatTimer = nil
    guard keyRepeatState.activeUsage != nil else {
      return
    }

    let generation = keyRepeatGeneration
    let timer = DispatchSource.makeTimerSource(queue: keyRepeatQueue)
    timer.schedule(
      deadline: .now() + .nanoseconds(delayNanoseconds),
      repeating: .nanoseconds(intervalNanoseconds),
      leeway: .milliseconds(1)
    )
    timer.setEventHandler { [weak self] in
      self?.postKeyboardRepeat(generation: generation)
    }
    keyRepeatTimer = timer
    timer.resume()
  }

  private func postKeyboardRepeat(generation: UInt64) {
    keyRepeatLock.lock()
    defer { keyRepeatLock.unlock() }
    guard
      generation == keyRepeatGeneration,
      let usage = keyRepeatState.activeUsage
    else {
      return
    }

    do {
      try postKeyboard(
        usage: usage,
        keyDown: true,
        flags: keyRepeatFlags,
        isRepeat: true
      )
    } catch {
      alfaBluetoothHIDBridgeLogger.error(
        "Keyboard repeat stopped: \(error.localizedDescription, privacy: .public)"
      )
      keyRepeatGeneration &+= 1
      keyRepeatTimer?.cancel()
      keyRepeatTimer = nil
    }
  }

  private func cancelKeyboardRepeat(resetState: Bool) {
    keyRepeatLock.lock()
    defer { keyRepeatLock.unlock() }
    keyRepeatGeneration &+= 1
    keyRepeatTimer?.cancel()
    keyRepeatTimer = nil
    if resetState {
      keyRepeatState = AlfaBluetoothKeyRepeatState()
    }
  }

  private static func nanoseconds(
    seconds: TimeInterval,
    minimum: TimeInterval
  ) -> Int {
    Int((max(seconds, minimum) * 1_000_000_000).rounded())
  }

  private func postMouseButton(
    index: UInt8,
    pressed: Bool,
    location: CGPoint
  ) throws {
    let button: CGMouseButton
    let downType: CGEventType
    let upType: CGEventType
    switch index {
    case 0:
      button = .left
      downType = .leftMouseDown
      upType = .leftMouseUp
    case 1:
      button = .right
      downType = .rightMouseDown
      upType = .rightMouseUp
    default:
      button = .center
      downType = .otherMouseDown
      upType = .otherMouseUp
    }
    guard
      let event = CGEvent(
        mouseEventSource: nil,
        mouseType: pressed ? downType : upType,
        mouseCursorPosition: location,
        mouseButton: button
      )
    else {
      throw AlfaBluetoothHIDBridgeError.eventCreationFailed
    }
    event.setIntegerValueField(.mouseEventButtonNumber, value: Int64(index))
    event.post(tap: .cghidEventTap)
  }

  private static func modifierUsages(mask: UInt8) -> Set<UInt8> {
    Set(
      (0..<8).compactMap { bit in
        mask & (1 << bit) == 0 ? nil : UInt8(0xe0 + bit)
      })
  }

  private static func eventFlags(modifierMask: UInt8) -> CGEventFlags {
    var flags: CGEventFlags = []
    if modifierMask & 0x11 != 0 {
      flags.insert(.maskControl)
    }
    if modifierMask & 0x22 != 0 {
      flags.insert(.maskShift)
    }
    if modifierMask & 0x44 != 0 {
      flags.insert(.maskAlternate)
    }
    if modifierMask & 0x88 != 0 {
      flags.insert(.maskCommand)
    }
    return flags
  }

  private static func keyCode(for usage: UInt8) -> CGKeyCode? {
    keyboardKeyCodes[usage]
  }

  private static let keyboardKeyCodes: [UInt8: CGKeyCode] = [
    0x04: CGKeyCode(kVK_ANSI_A), 0x05: CGKeyCode(kVK_ANSI_B),
    0x06: CGKeyCode(kVK_ANSI_C), 0x07: CGKeyCode(kVK_ANSI_D),
    0x08: CGKeyCode(kVK_ANSI_E), 0x09: CGKeyCode(kVK_ANSI_F),
    0x0a: CGKeyCode(kVK_ANSI_G), 0x0b: CGKeyCode(kVK_ANSI_H),
    0x0c: CGKeyCode(kVK_ANSI_I), 0x0d: CGKeyCode(kVK_ANSI_J),
    0x0e: CGKeyCode(kVK_ANSI_K), 0x0f: CGKeyCode(kVK_ANSI_L),
    0x10: CGKeyCode(kVK_ANSI_M), 0x11: CGKeyCode(kVK_ANSI_N),
    0x12: CGKeyCode(kVK_ANSI_O), 0x13: CGKeyCode(kVK_ANSI_P),
    0x14: CGKeyCode(kVK_ANSI_Q), 0x15: CGKeyCode(kVK_ANSI_R),
    0x16: CGKeyCode(kVK_ANSI_S), 0x17: CGKeyCode(kVK_ANSI_T),
    0x18: CGKeyCode(kVK_ANSI_U), 0x19: CGKeyCode(kVK_ANSI_V),
    0x1a: CGKeyCode(kVK_ANSI_W), 0x1b: CGKeyCode(kVK_ANSI_X),
    0x1c: CGKeyCode(kVK_ANSI_Y), 0x1d: CGKeyCode(kVK_ANSI_Z),
    0x1e: CGKeyCode(kVK_ANSI_1), 0x1f: CGKeyCode(kVK_ANSI_2),
    0x20: CGKeyCode(kVK_ANSI_3), 0x21: CGKeyCode(kVK_ANSI_4),
    0x22: CGKeyCode(kVK_ANSI_5), 0x23: CGKeyCode(kVK_ANSI_6),
    0x24: CGKeyCode(kVK_ANSI_7), 0x25: CGKeyCode(kVK_ANSI_8),
    0x26: CGKeyCode(kVK_ANSI_9), 0x27: CGKeyCode(kVK_ANSI_0),
    0x28: CGKeyCode(kVK_Return), 0x29: CGKeyCode(kVK_Escape),
    0x2a: CGKeyCode(kVK_Delete), 0x2b: CGKeyCode(kVK_Tab),
    0x2c: CGKeyCode(kVK_Space), 0x2d: CGKeyCode(kVK_ANSI_Minus),
    0x2e: CGKeyCode(kVK_ANSI_Equal), 0x2f: CGKeyCode(kVK_ANSI_LeftBracket),
    0x30: CGKeyCode(kVK_ANSI_RightBracket),
    0x31: CGKeyCode(kVK_ANSI_Backslash),
    0x33: CGKeyCode(kVK_ANSI_Semicolon),
    0x34: CGKeyCode(kVK_ANSI_Quote), 0x35: CGKeyCode(kVK_ANSI_Grave),
    0x36: CGKeyCode(kVK_ANSI_Comma), 0x37: CGKeyCode(kVK_ANSI_Period),
    0x38: CGKeyCode(kVK_ANSI_Slash), 0x39: CGKeyCode(kVK_CapsLock),
    0x3a: CGKeyCode(kVK_F1), 0x3b: CGKeyCode(kVK_F2),
    0x3c: CGKeyCode(kVK_F3), 0x3d: CGKeyCode(kVK_F4),
    0x3e: CGKeyCode(kVK_F5), 0x3f: CGKeyCode(kVK_F6),
    0x40: CGKeyCode(kVK_F7), 0x41: CGKeyCode(kVK_F8),
    0x42: CGKeyCode(kVK_F9), 0x43: CGKeyCode(kVK_F10),
    0x44: CGKeyCode(kVK_F11), 0x45: CGKeyCode(kVK_F12),
    0x49: CGKeyCode(kVK_Help), 0x4a: CGKeyCode(kVK_Home),
    0x4b: CGKeyCode(kVK_PageUp), 0x4c: CGKeyCode(kVK_ForwardDelete),
    0x4d: CGKeyCode(kVK_End), 0x4e: CGKeyCode(kVK_PageDown),
    0x4f: CGKeyCode(kVK_RightArrow), 0x50: CGKeyCode(kVK_LeftArrow),
    0x51: CGKeyCode(kVK_DownArrow), 0x52: CGKeyCode(kVK_UpArrow),
    0x54: CGKeyCode(kVK_ANSI_KeypadDivide),
    0x55: CGKeyCode(kVK_ANSI_KeypadMultiply),
    0x56: CGKeyCode(kVK_ANSI_KeypadMinus),
    0x57: CGKeyCode(kVK_ANSI_KeypadPlus),
    0x58: CGKeyCode(kVK_ANSI_KeypadEnter),
    0x59: CGKeyCode(kVK_ANSI_Keypad1), 0x5a: CGKeyCode(kVK_ANSI_Keypad2),
    0x5b: CGKeyCode(kVK_ANSI_Keypad3), 0x5c: CGKeyCode(kVK_ANSI_Keypad4),
    0x5d: CGKeyCode(kVK_ANSI_Keypad5), 0x5e: CGKeyCode(kVK_ANSI_Keypad6),
    0x5f: CGKeyCode(kVK_ANSI_Keypad7), 0x60: CGKeyCode(kVK_ANSI_Keypad8),
    0x61: CGKeyCode(kVK_ANSI_Keypad9), 0x62: CGKeyCode(kVK_ANSI_Keypad0),
    0x63: CGKeyCode(kVK_ANSI_KeypadDecimal),
    0x64: CGKeyCode(kVK_ISO_Section),
    0xe0: CGKeyCode(kVK_Control), 0xe1: CGKeyCode(kVK_Shift),
    0xe2: CGKeyCode(kVK_Option), 0xe3: CGKeyCode(kVK_Command),
    0xe4: CGKeyCode(kVK_RightControl), 0xe5: CGKeyCode(kVK_RightShift),
    0xe6: CGKeyCode(kVK_RightOption), 0xe7: CGKeyCode(kVK_RightCommand),
  ]
}
