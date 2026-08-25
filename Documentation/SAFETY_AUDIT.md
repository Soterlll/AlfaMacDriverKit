# Safety audit

Latest review:

```text
2026-08-25
```

The following controls were added after the historical audit below:

- Separate reception of MCU command responses on endpoint `0x84` from monitor
  data and TX status on endpoint `0x85`, with four asynchronous slots per
  endpoint.
- One TX-result sequence per `Packet ID` to prevent stale-result matching.
- A fixed-size TX-status query with complete validation of reserved fields.
- Optional CLI waiting that distinguishes USB delivery from the wireless result.
- Rejection of injection on DFS channels, `6 GHz`, and channel 14 outside `JP`.
- Classification of the observed `UDMA-only` boot state as safe only when
  `WFDMA` enable/busy, event routing, and reinitialization request bits are clear.
- A fresh live register snapshot inside `Mt7921DeviceInitializer`, with
  initialization rejected before the first write when
  `safeForDmaConfiguration` is false.
- A separate injection-channel allowlist, monitor mode, and a matching current
  channel.
- Radiotap removal before injecting a frame received from Scapy.
- Kismet child processes launched without a shell and stopped with a bounded
  timeout.
- Monitor mode is not disabled when Kismet exits if it was already enabled.
- CLI mode is hosted inside the signed application so tool integrations use the
  correct DriverKit entitlement.
- A read-only verifier rejects invalid signatures, team mismatches, expired
  provisioning profiles, missing entitlements, and mismatched USB identities
  before activation.
- The CLI `diagnostics` command uses selector 0 only and performs no firmware
  loading or radio-configuration writes.
- Driver service registration occurs after internal graph construction, with
  complete cleanup on `SetName` or `RegisterService` failure and contract tests
  for the service name used by both IOKit clients.
- Bounded RX-slot resubmission retries stop on cancellation or disconnection.
- Running firmware can be adopted only after chip, N9-ready, DMA, and live MCU
  capability checks succeed.
- Capture wire format v2 carries USB completion timestamps while retaining v1
  decode compatibility.
- USB endpoint meanings are defined once and shared by the driver, MCU-response
  source, and RX engine.

Current verification results:

```text
make test       passed
make sanitize   passed
Debug build     passed
Release build   passed
Kismet build    passed
Hardware test   firmware, scan, capture, injection, TX status, reconnect,
                sleep/wake, timestamps, and endpoint paths passed
```

The current local release `0.7.0/126` was exercised on the physical target
adapter. In addition to the established monitor, capture, and authorized
injection paths, it completed WPA2-Personal association, DHCP, data transfer,
disconnect, and reconnect through the Ethernet-style station path. The
application-owned Bluetooth path completed discovery, pairing, encrypted
bonding, saved-device reconnect, Classic HID and HOGP input, and A2DP/SBC audio
with representative peripherals.

Current details:

```text
Documentation/CURRENT_STATUS.md
Documentation/HARDWARE_TEST_PLAN.md
```

---

## Historical audit record

Audit date:

```text
2026-07-30
```

### Scope

The audit covered USB-interface open/close lifecycle, descriptor parsing,
endpoint mapping, register-request encoding, firmware parsing, download-plan
construction, firmware-loader state transitions, entitlement files, and
application/extension builds.

At that historical point, it did not include running the extension on hardware
or loading firmware.

### Corrected findings

1. Replaced the eight-bit endpoint counter with a 32-bit counter to prevent
   wraparound while parsing a malformed descriptor.
2. Endpoint validation now rejects reserved address bits.
3. Endpoint validation now rejects a zero packet size or a size above the
   high-speed USB transfer limit.
4. All four outbound data paths are required in addition to command, firmware,
   and receive paths.
5. Added tests for duplicate addresses, missing paths, wrong transfer types, and
   unacceptable packet sizes.
6. A register value is not updated after a partial USB read.
7. Retries are limited to transient transfer errors; permission and input errors
   are not retried.
8. Driver state does not advance to USB-open until chip identity and hardware
   revision reads succeed.
9. Control requests use a fixed 500 ms timeout instead of waiting indefinitely.
10. Retries stop after three attempts, with 5 ms between transient attempts.
11. `IOBufferMemoryDescriptor` memory is released on every success and failure
    path.
12. The firmware parser rejects files larger than 16 MiB, more than 64 regions,
    and any addition or multiplication that could overflow a size boundary.
13. The parser rejects zero-length regions, regions overlapping the descriptor
    table, and regions extending beyond the file.
14. The parser validated the two real MT7961 files read-only without loading
    them onto hardware.
15. The parser rejects overlapping ROM Patch regions and target-address wrap
    after adding region length.
16. The download plan independently revalidates boundaries and overlap.
17. No download chunk exceeds 4096 bytes, and plans above 8192 chunks are
    rejected.
18. The loader state machine enforces ROM Patch before WM RAM, releases a held
    resource, and aborts on transfer failure.
19. A modified plan is rejected when it contains gaps, duplicates, discontinuous
    target addresses, or incorrect totals.
20. A truncated firmware file is rejected before reserving the ROM Patch
    resource or invoking the data transport.
21. The state machine was added to the DriverKit target and built/analyzed, but
    at that historical point was not yet connected to MCU commands or real USB
    transfer.
22. MCU command encoding was separated from Firmware Scatter encoding to prevent
    use of the wrong header or endpoint.
23. The encoder rejects sequence zero, sequence values above 15, and command
    payloads that do not fit the 16-bit length field.
24. The Firmware Scatter path rejects empty payloads and payloads above 4096
    bytes, and zero-fills alignment and USB trailer bytes.
25. Critical fields were tested byte-for-byte: SDIO length, both TX
    descriptors, command ID, MCU packet type, sequence, and little-endian order.
26. A local-reference conflict about the response-sequence location was
    corrected; the official structure places it at byte 29 after a 24-byte RX
    descriptor.
27. The response parser rejects packets shorter than 36 bytes and declared
    lengths smaller than the header or larger than received data.
28. The parser distinguishes RX Event from Normal MCU packets and does not pass
    ordinary data packets as command responses.
29. The parser does not infer status from the final four bytes; it returns raw
    payload for command-specific interpretation.
30. The response waiter bounds each read to 10 ms and 1000 attempts, giving a
    theoretical ten-second limit when the source honors the timeout.
31. The waiter skips data packets and sequence mismatches, but stops on malformed
    packets or device disconnection.
32. A matching response is copied into owned memory so its payload is not tied
    to a USB buffer reused by the next read.
33. A transport that reports more bytes than the receive buffer is rejected.
34. Added a USBDriverKit source for command-response endpoint `0x84`, using an
    input-direction DMA buffer and bounded synchronous reads.
35. The source validates buffer address, capacity, and actual byte count before
    copying, and releases the memory descriptor on every exit path.
36. Timeout, cancellation, disconnection, and allocation failure map to distinct
    standard errors.
37. A successful zero-byte read means no response yet, not a malformed protocol
    packet.
38. The source supports synchronous cancellation before its USB pipe is
    released; at that point it had not yet been exercised on hardware.
39. Extension state was added to retain the response source across `Start` and
    `Stop`.
40. The source is created only after interface open, descriptor validation, and
    chip-identity read succeed.
41. `Stop` synchronously aborts the pipe, deletes the source and its state, then
    closes the USB interface, in that order.
42. Allocation-state, source-creation, and pipe-acquisition failure paths clean
    every resource and stop the base service.
43. Source initialization starts no read and sends no command or firmware.
44. The response parser rejects unsolicited-event flag `0x04` before sequence
    matching so a periodic event cannot satisfy an in-flight request.
45. Firmware-command response interpretation was separated from the generic
    parser; merely having a `payload` is no longer misleading for those commands.
46. ROM Patch semaphore interpretation reads the result from `extendedEventId`
    at byte 32: 1 means already loaded, 2 means reservation succeeded, 0 means
    retry, and other values are invalid.
47. ROM Patch release succeeds only for value 3, and patch completion succeeds
    only for value 0.
48. Tests prevent accidental use of the first payload byte instead of
    `extendedEventId`.
49. The 16 MiB, 64-region, and 8192-chunk limits are enforced again inside the
    loader so mutating a previously valid plan cannot bypass them.
50. The loader rejects overlapping file ranges or target-address ranges and uses
    checked addition for offsets and totals.
51. The USB transport returns `message_size` when the system reports more bytes
    than the buffer instead of reporting misleading partial success.
52. The ROM Patch semaphore contract distinguishes successful reservation from
    an already-loaded patch; the latter skips download and does not release an
    unowned resource.
53. Added tests for overlap, excessive chunk count, excessive firmware size, and
    the already-loaded patch path.
54. `clang-format` normalized all C++ core and test files; the formatting check
    passed without further changes.
55. Added an independent MCU client that connects command encoding, send, and
    response waiting, and manages sequence numbers 1 through 15 with safe wrap
    and zero skipped.
56. The client prevents two commands, or a command and Firmware Scatter, from
    executing concurrently and returns `operation_in_progress` instead of
    mixing responses.
57. No response wait begins when command send fails, and Firmware Scatter never
    waits for a response.
58. Cancellation became part of the response-source contract; the MCU client
    cancels both send and receive sides so no synchronous read remains blocked.
59. Sequence wrap, response matching, send failure, no Scatter wait, and source
    and sink cancellation were tested with mock components only.
60. Endpoint `0x09` was renamed from `firmwareOut` to `hccaOut`; the old path had
    not been used for firmware transmission.
61. In the reference MT7921U path, MCU commands use `INBAND_CMD` endpoint `0x08`,
    while `FW_SCATTER` uses the `AC_BE` queue on `0x04`.
62. Added a real USBDriverKit sink retaining pipes `0x08` and `0x04`; at that
    point it was not yet created or invoked from `Start`.
63. The sink uses an output-direction DMA buffer, validates address and capacity,
    rejects empty or oversized packets, and requires a full transfer within
    1000 ms.
64. The sink synchronously aborts both pipes before release and maps timeout,
    disconnection, cancellation, and allocation failure to distinct errors.
65. The audit found that the ROM Patch parser discarded 32-bit `sec_key_idx` and
    zeroed download information, which would have produced the wrong mode for
    encrypted sections.
66. The eight-bit `featureSet` was replaced by 32-bit `downloadInfo` throughout
    parser, plan, and loader while preserving WM feature information.
67. The ROM Patch parser now reads `sec_key_idx` at offset 20 in the region
    descriptor and preserves it through the transport layer.
68. Added an independent download-mode generator supporting plain, AES, and
    scramble ROM Patch modes, and WM RAM encrypt, key index, and encryption-mode
    fields; it always adds `DL_MODE_NEED_RSP`.
69. The generator rejects unknown ROM encryption types, WM information above
    eight bits, and non-downloadable regions.
70. Added byte/bit-level mode tests so AES or scramble cannot silently use plain
    mode.
71. Added a `McuCommandTransport` interface so firmware transport can be tested
    without USB or hardware.
72. `Mt7921FirmwareTransport` implements the full `FirmwareLoadTransport`
    contract: semaphore reserve/release, region start, Scatter, patch finish,
    and WM RAM start.
73. `PATCH_START` is used only for Connac2 address `0x900000`; other regions use
    `TARGET_ADDRESS_LEN`, matching the reference path.
74. The transport rejects chunk/data length mismatch, zero or above-4096 chunks,
    and unsupported download mode before Scatter.
75. Semaphore results map as follows: already loaded skips, reserved continues,
    temporary failure becomes `resource_unavailable_try_again`, and unknown
    value becomes `bad_message`.
76. Synchronous transport `abort()` remains a logical stop rather than permanent
    cancellation so an error path can release the semaphore; permanent pipe
    cancellation belongs to extension `Stop` lifecycle.
77. The full mock path was tested: two-chunk AES Patch, patch finish and release,
    WM region and firmware start with address override, already-loaded patch,
    and invalid encryption mode.
78. Extension build exposed invalid IIG metaclass generation for ordinary
    namespace types placed directly in `IVars`; these were replaced by an opaque
    state pointer with real types confined to the implementation file.
79. The firmware chain is created in `Start` in this order: response source,
    packet sink, MCU client, transport, loader. Initialization obtains pipes and
    buffers only and performs no packet read or write.
80. `Stop` cancels the client first to unblock synchronous send/receive, then
    releases the chain in reverse order before releasing the response source and
    closing USB.
81. Every allocation or pipe-initialization failure path releases prior objects,
    and the chain pointer is published to extension state only after complete
    construction.
82. Added a complete integration test that does not replace the MCU client with
    a mock transport; it covers `FirmwareLoader`, `Mt7921FirmwareTransport`,
    `Mt7921McuCommandClient`, encoding, response wait, and parsing.
83. The integration test verifies six-command ordering, sequences 1 through 6,
    three Scatter packets, semaphore reserve/release, and loader transition to
    `started`.
84. The DriverKit sink rejects unknown `FirmwarePacketRoute` values instead of
    implicitly routing them to the Firmware Scatter pipe.
85. The response source distinguishes canceled from uninitialized state,
    returning `operation_canceled` for the former and `not_connected` for the
    latter.
86. Startup logging was corrected so it no longer claims all USB I/O is disabled;
    chip-identity reads do occur, while firmware-packet send/receive was the
    disabled portion at that point.
87. Lifecycle review found that `Abort(kIOUSBAbortSynchronous)` protects the
    registered request but alone does not prevent a new request from starting in
    a race with `cancel`; a lifecycle gate was required before using the chain
    from worker or asynchronous paths.
88. Added a permanent cancellation flag to the MCU client, checked before and
    after operation acquisition, so a new operation cannot pass between the
    first check and transport start.
89. `cancel()` waits for the active operation to exit using atomic wait/notify
    after canceling sink and source; `Stop` therefore does not free objects still
    used by another thread.
90. Added a concurrency test with a command blocked in a sink on one thread and
    cancellation from another; it verifies unblocking, waiting for command exit,
    and rejection of send/read after cancellation.
91. Atomic wait/notify linked in the DriverKit target for both arm64 and x86_64,
    not only in ordinary macOS tests.
92. Reference audit found `MT_TXD0_PKT_FMT` incorrectly set to 1
    (`MT_TX_TYPE_SF`) instead of 2 (`MT_TX_TYPE_CMD`) for all MCU commands; it was
    corrected before hardware transmission.
93. Protocol tests now extract `TX_BYTES`, `PKT_FMT`, and `Q_IDX` independently
    instead of comparing one 32-bit word constructed from the same wrong
    constant.
94. USB inputs were renamed `commandResponseIn` and `packetIn` to prevent semantic
    confusion; MCU responses remain on `0x84`, consistent with
    `MT_WFDMA_HOST_CONFIG_USB_RXEVT_EP4_EN` in the reference MT7921U setup.
95. A temporary inspection showed that inferring input roles from USB descriptor
    order alone would reverse them; that inference was rejected and the official
    DMA path was rechecked before fixing the address.
96. Added standalone `Mt7921DmaInitializer`, not yet connected to `Start` at that
    point, covering WFDMA prefetch, DMASHDL, UDMA, and MCU-event routing to
    endpoint `0x84`.
97. DMA initialization stops on the first error, bounds `RX_DMA_BUSY` wait to
    1000 reads by default, and does not enable event routing after timeout.
98. `MT_SSUSB_EPCTL_CSR_EP_RST_OPT` was deliberately omitted because it uses UHW
    vendor requests different from normal register transport and required a
    separate transport before hardware use.
99. The sequence was tested with a mock register transport for success, timeout,
    transport error, and zero-attempt limit, then passed ASan and UBSan.
100. Added independent `Mt7921UhwRegisterTransport`: request type `0xDE` with
     request `0x01` for reads, and `0x5E` with `0x02` for writes, matching
     `MT_USB_TYPE_UHW_VENDOR` definitions.
101. UHW transport initially used a closed allowlist containing only
     `MT_SSUSB_EPCTL_CSR_EP_RST_OPT` at `0x74011890`; other addresses were rejected
     before USB I/O.
102. Added `Mt7921EndpointResetController` to clear only bits 9:4 and 22:20 with
     read-modify-write, stopping without a write if the read fails.
103. UHW transport and endpoint controller remained outside `Start`; no hardware
     write occurred during builds or tests.
104. The test-program count rose to 14; short-transfer, retry, allowlist,
     read/write order, ASan, UBSan, DriverKit build, and static analysis passed.
105. Added `Mt7921UsbDmaConfigurator` to enforce DMA initialization before UHW
     endpoint-option clearing; step two cannot start when step one fails.
106. DMA failure became terminal `failed` to prevent rerunning a sequence that may
     have left partial hardware state; UHW failure after DMA success permits only
     UHW retry without repeating DMA writes.
107. The configurator prevents reinitialization after success; `idle`,
     `dmaConfigured`, `complete`, `failed`, and exact call order were tested.
108. The audit found that real `RX_DMA_BUSY` polling had a count limit but no
     delay; a separate wait path now calls `IODelay(10)` between reads, distinct
     from the 5 ms USB-retry delay.
109. The test-program count rose to 15; arm64 and x86_64 build/analysis passed,
     while the configurator and all DMA/UHW writes remained outside `Start`.
110. Added `Mt7921WfsysResetController` for the reference recovery path: clear
     endpoint options, assert whole-path reset, wait 10 us, deassert reset,
     select status register, and wait for `WFSYS_INIT_DONE`.
111. The UHW allowlist expanded to exactly four registers: endpoint reset
     `0x74011890`, reset control `0x70002600`, WFSYS status `0x74000A20`, and
     status select `0x74000A24`.
112. WFSYS readiness wait defaults to two reads 100 ms apart; a zero limit is
     rejected before I/O and timeout returns `timed_out` rather than waiting
     indefinitely.
113. Assert/deassert values, endpoint-first ordering, timeout, endpoint failure,
     and zero-limit rejection were tested through an injectable delay layer.
114. The test-program count rose to 16; all tests, ASan, UBSan, Debug/Release
     builds, and static analysis passed. Reset remained outside `Start` and was
     not sent to the connected adapter.
115. `Mt7921UsbDmaConfigurator` gained `recoveryRequired` and explicit
     `recover()`; DMA failure does not automatically trigger WFSYS reset.
116. DMA failure moves to recovery-required, successful recovery returns to
     `idle`, and failed recovery becomes terminal `failed` and blocks retries.
117. Endpoint attempts default to two; exhaustion requires recovery without
     repeating DMA between those attempts.
118. Added integration coverage connecting real DMA initializer, endpoint
     controller, WFSYS recovery, and configurator to two mock register
     transports, including success and DMA failure/recovery/reinitialize paths.
119. The test-program count rose to 17; normal tests, ASan, and UBSan passed
     without running the extension or touching hardware.
120. Integration review found the UHW allowlist was address-only and could
     theoretically write the WFSYS status register; read and write permissions
     were separated, making status read-only and status-select write-only.
121. Review found a more serious case: read failure after asserting whole-path
     reset could leave reset asserted; a fallback deassert using the saved
     original value was added.
122. If primary deassert fails and fallback succeeds, the original operation
     error is returned; if fallback also fails, `state_not_recoverable` reports
     that hardware state is uncertain.
123. WFSYS-status reads are constrained to 1 through 10, rejecting other values
     before endpoint or UHW I/O.
124. Added tests for operation permissions, read failure after assert, primary
     and fallback deassert failure, and full memory/static analysis.
125. Added read-only atomic `Mt7921HardwareDiagnostics` for chip identity and
     DMA/UDMA state; it performs no write and publishes no partial report after a
     failed read.
126. The test-program count rose to 18; Debug/Release build and static analysis
     passed with diagnostics still outside `Start`.
127. Added `Mt7921HardwareReportAssessor` mapping raw diagnostics to `invalid`,
     `quiescent`, `active`, `partiallyConfigured`, and `configured`.
128. The original `safeForDmaConfiguration` gate was conservative: it opened only
     for `quiescent` with TX/RX, UDMA, event path, and busy indications clear.
129. Assessment rejects chip IDs not ending in `0x7921` or `0x7961`, zero hardware
     revision, and `0xffffffff` sentinel status values; rejected reports never
     authorize initialization.
130. The test-program count rose to 19; tests, ASan, UBSan, Debug/Release build,
     and static analysis passed with no new hardware I/O.
131. The audit found a lone reinitialization request in `dmaDummyControl` was
     classified `quiescent`; it was added to partial-state detection and a test
     prevents DMA authorization when present.
132. Added read-only `Mt7921DiagnosticService` producing report and assessment
     from one snapshot and publishing neither after read failure.
133. The service exposes neither register transport nor write operation, and at
     that point remained outside `Start` and unavailable through `UserClient`.
134. The test-program count rose to 20; tests, ASan, UBSan, Debug/Release build,
     and static analysis passed after the service addition.
135. Audit found USB PID `0x7961` had been confused with `MT_HW_CHIPID`; assessment
     was aligned with `Start` to accept internal chip models `0x7921` and
     `0x7961`, with separate tests.
136. Added fixed-size, version-1, 64-byte `Mt7921DiagnosticWireSnapshot` with no
     pointers, `bool`, or variable-size fields.
137. Reserved fields default to zero; `standard_layout`, `trivially_copyable`,
     and size are enforced by `static_assert` to prevent ABI drift or unexpected
     padding disclosure.
138. The encoder maps diagnostic states to defined numeric values and flags; it
     accepts no register address or application input and performs no I/O.
139. The test-program count rose to 21; tests, ASan, UBSan, Debug/Release build,
     and static analysis passed before adding a `UserClient` or new entitlement.
140. Added `Mt7921DiagnosticRequestHandler` with selector zero only; it rejects
     all scalar input, structure input, scalar output, and requires exactly 64
     bytes of structure output.
141. Every request-shape check occurs before calling the snapshot provider; the
     result is built locally and copied last, so output remains unchanged on
     validation or read failure.
142. `DiagnosticSnapshotProvider` separates the provider for success/failure
     coverage without USB, DriverKit, or hardware.
143. The test-program count rose to 22; tests, ASan, UBSan, Debug/Release build,
     and static analysis passed while `ExternalMethod` and access entitlement
     were still absent.
144. Lifecycle audit found local register transports in `Start` unsuitable for
     later requests; `Mt7921DiagnosticRuntime` was added to own service and
     handler above a long-lived transport.
145. `DiagnosticGraph` was added to extension state with explicit ownership:
     USB control, register transport, runtime; release occurs in reverse before
     closing USB.
146. Runtime construction is inert and performs no read or write; the first I/O
     occurs only on an explicit request and consists of six reads and zero
     writes.
147. Allocation failure releases diagnostic graph, firmware graph, response
     source, and ivar state before USB close; `Stop` releases diagnostic graph
     first so it cannot retain transport references.
148. The test-program count rose to 23; tests, ASan, UBSan, Debug/Release build,
     and static analysis passed before `NewUserClient`, `ExternalMethod`, or the
     access entitlement were added.
149. Added the real `AlfaDiagnosticUserClient` adapter accepting only connection
     `type = 0` and `selector = 0`.
150. `ExternalMethod` applies two validation layers: `IOUserClientMethodDispatch`
     constraints and explicit rejection of every input/output descriptor,
     completion, or size other than 64 bytes.
151. The application deliberately still lacked
     `com.apple.developer.driverkit.userclient-access` at that point, so it could
     not open the channel even though the extension built.
152. Shutdown audit found an in-flight diagnostic request could race runtime
     deletion; an atomic gate blocks new requests, counts active requests, and
     `Stop` waits before freeing the graph.
153. A concurrency test blocks one request during `beginShutdown()`, confirms it
     completes, and verifies every later request returns `operation_canceled`.
154. The count remained 23 after runtime-test expansion; tests, ASan, UBSan,
     Debug/Release build, static analysis, and plist validation passed.
155. The extension was not loaded and no application channel or new hardware I/O
     occurred; runtime/UserClient construction reads registers only after a
     valid explicit request.
156. Added application `DiagnosticSnapshotDecoder` for the 64-byte v1 contract
     without unaligned loads or dependence on Swift-specific layout.
157. The decoder rejects wrong length, version, declared size, unknown readiness,
     unknown flags, and any nonzero reserved field.
158. Added Swift tests for valid data and each rejection class; C++
     `static_assert` fixes shared offsets at 0, 4, 8, 32, 36, and 40.
159. `make test` reached 24 test programs including the decoder; the access
     entitlement and actual IOKit call were still absent.
160. Added isolated `IOKitDiagnosticTransport` using the extension bundle ID in
     `IOServiceNameMatching`, connection type 0, selector 0, and fixed 64-byte
     output, following the Apple pattern.
161. The transport always closes service and connection with `defer` and
     distinguishes not-found, open, request, and output-size errors before
     decoder handoff.
162. Added `DiagnosticClient` above a replaceable protocol and tests for success,
     transport failure, and malformed-data rejection; test-program count reached
     25.
163. The transport remained unused by `main.swift` and the entitlement was still
     absent, so runtime behavior did not change and no actual connection was
     attempted.
164. Added `DiagnosticSnapshotPresenter` producing fixed summary/details and
     highlighting invalid, DMA-busy, and reinitialization-request states without
     hardware action.
165. Added a read-only panel and explicitly disabled `Read Diagnostics` button,
     with message and tooltip explaining that the build did not attempt IOKit
     connection.
166. Presenter tests cover quiescent, active, invalid, flag ordering, and six
     hexadecimal values; test-program count reached 26.
167. UI audit found `NSWindow` was only locally retained; ownership moved to
     `AppDelegate` to prevent release after application startup completed.
168. Source checks confirmed `main.swift` did not reference
     `IOKitDiagnosticTransport`, `collectSnapshot`, or `fetchSnapshotData`, and
     the access entitlement remained absent.
169. Added compile-time `DiagnosticFeatureGate` named
     `DIAGNOSTICS_UI_ENABLED`; defaults in Xcode and Makefile were `false`.
170. The diagnostics button follows the gate and remained disabled; an
     independent test verified the effective value was `false`.
171. The test-program count reached 27; tests, ASan, UBSan, Debug/Release build,
     static analysis, and plist validation passed.
172. Added a second compile-time test with `-D DIAGNOSTICS_UI_ENABLED` to verify
     the enabled branch while the default project build stayed closed; count
     reached 28.
173. Xcode rebuild after the gate passed Debug, Release, and analyze;
     CoreSimulator/FSEvents warnings were environmental and did not affect the
     result.
174. Added application entitlement
     `com.apple.developer.driverkit.userclient-access` containing only the
     extension bundle ID, without enabling the compile-time flag.
175. Connected the UI button to `readDiagnostics` behind the gate; the current
     build still did not enable the button or create `IOKitDiagnosticTransport`
     at runtime.
176. The application built after entitlement and action wiring; the extension
     was not installed, `IOServiceOpen` was not called, and no hardware I/O
     occurred.
177. `DIAGNOSTICS_UI_ENABLED` was enabled for Xcode Debug only and remained off
     for Release; Debug, Release, and analyze passed.
178. Debug enablement did not imply automatic connection: the application had to
     run and the button had to be pressed manually, which had not occurred at
     that point.

### Errors found during comparison

The historical source comparison found two mismatches in the earlier local
reference:

```text
ROM region count offset: 44, not 36
Non-downloadable feature: 0x40, not 0x20
```

Offset 36 belongs to the subsystem field, and value `0x20` belongs to the
start-address override. The project was corrected and regression tests were
added.

### Reference verification

Register-access requests were compared with the official Linux source file:

```text
drivers/net/wireless/mediatek/mt76/mt792x_usb.c
```

The following values were confirmed:

```text
Read request:  0x63
Write request: 0x66
wValue:        address[31:16]
wIndex:        address[15:0]
Payload:       32-bit little-endian
```

### Tests completed at the historical audit point

```text
Compiler warnings as errors: passed
Unit tests: passed
AddressSanitizer: passed
UndefinedBehaviorSanitizer: passed
Xcode static analysis: passed
Unsigned Xcode build: passed
Property list validation: passed
```

### Historical risks recorded at that point

The following list is retained as a dated record and has been partly or fully
superseded by later hardware work described above and in
`Documentation/CURRENT_STATUS.md`:

- The then-current extension had not yet been tested with a valid signature on
  physical hardware.
- No local signing identity or valid application/DriverKit provisioning profiles
  were available.
- User-client, firmware, radio, capture, and injection contracts had been tested
  with mocks but not yet with an active extension.
- DMA, WFSYS, and MCU ordering still required physical proof.
- Disconnect during an active request, reconnect, and sleep/wake had not yet
  been tested.
- The parser did not cryptographically authenticate firmware; files had to come
  from a trusted source and match documented hashes.
- Capture timestamps were then generated in user space rather than from USB
  completion.
- Multi-client capture-session ownership had no final policy.
- No native macOS Wi-Fi interface was registered.

### Historical next-stage gate

The next stage at that time was to obtain a signing identity and valid
provisioning profiles, verify signatures and entitlements, activate manually,
then proceed through identity/read-only diagnostics, firmware loading, monitor
mode, and authorized injection in an owned laboratory.

Details:

```text
Documentation/HARDWARE_TEST_PLAN.md
Documentation/HARDWARE_PREFLIGHT_2026-07-31.md
```
