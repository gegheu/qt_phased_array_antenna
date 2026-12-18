# Terminal modem standard protocol

`src/protocol/TerminalModemProtocol.*` implements the controller side of the supplied
`../terminal_modem.c/.h`. It keeps the command registration table (`gowmf`), keyword
registration tables (`gkwmff_*`) and individual field parsing functions directly in
the protocol class. There is no C ABI wrapper, MCU driver or hardware control code.

## Wire format and checks

Unescaped frame: `7E | length:u16be | command:u8 | body | sum:u8 | 7E`.
Canonical length counts command plus body. Sum is the low eight bits of command
plus body, before escaping. All interior `7E`/`7D` bytes, including length/checksum,
are escaped as `7D 5E`/`7D 5D`. A complete unescaped frame is limited to 256 bytes.
Input can contain arbitrary chunks, multiple frames, adjacent flags or a shared
closing/opening flag. Parsing checks frame boundaries, lengths and checksum once;
field lengths are checked before reading. Unknown TLVs are retained/skipped using
their declared length. A malformed frame does not change accumulated values.

Incoming commands are registered as `81` (result pairs), `83` (query TLVs), `84`
(self-check/TOD TLVs), `87` (factory TLVs). Outgoing commands are `80/90/A0/B0/C0`
(set), `82/86` (query) and `85` (proactive acknowledgement). `88/89/8A/8B` are not
implemented in the supplied firmware. Set keys follow its actual control-write
registry; `05` is not registered there and is therefore not sent as a set key.

`Frame.values` is the current frame's decoded values. `values()` accumulates only
actually received fields for this protocol instance; `reset()` clears stream/state.
Result pairs remain numeric protocol codes (`20` is success), separate from
readback. `81` contains no transaction/beam ID: no automatic request association,
retry or promotion of requested values to measured state is performed.

Four per-beam keywords (`04`, `07`, `0D`, `12`, plus `beam*20`) use indices 0..3.
No missing beam or field is filled with zero; no fields for display beams 4..7 are
synthesized. In the supplied definitions `47` collides: length 1 is transmit gain,
length 2 is beam-2 BDC attenuation. The declared lengths select the corresponding
registered parser. `C0` is retained as a command/mode, never converted to index 4.

Numbers use explicit big-endian reads/writes and fixed widths. Frequency is MHz;
attenuation and pointing are divided by 100. TOD preserves date/UTC seconds and
converts coordinates, height, velocity, angles and gyro using the source scales.
Factory strings stay byte arrays because their encoding is unspecified. Temperature,
status/type bitfields and self-check remain raw when their interpretation is ambiguous.

## Existing communication integration

`CommunicationManager::selectProtocol(id, ProtocolMode::Standard)` binds one
`TerminalModemProtocol` instance to a registered, disconnected `ICommunication`.
Both `SerialPort` and `Tcp` already emit `dataReceived(instanceId, bytes)`; explicitly
selected links bypass the old first-byte dispatcher, so continuation chunks need
not begin with `7E`. Unrelated legacy routes are unchanged. Connection-status
changes reset standard stream/state. Device destruction/replacement removes its
selection. Test mode requires an explicitly supplied independent test parser;
there is no assumption that the existing EB90 device protocol is a test protocol.
The caller supplies a fresh/reset test parser when starting a new test session.

Select only while disconnected. Standard/Test/Disabled are exclusive per link.
Use these APIs from the manager/device's existing owner thread; no new receive
thread or communication framework was added.

```cpp
auto& manager = CommunicationManager::instance();
manager.selectProtocol("Ante", CommunicationManager::ProtocolMode::Standard);
// After the existing connection flow opens the selected transport:
QString error;
manager.sendStandardCommand("Ante", {}, {{"order_word", 0x82}}, &error);
connect(&manager, &CommunicationManager::standardFrameReceived, receiver,
    [](const QString& deviceId, const TerminalModemProtocol::Frame& frame) {
        // Consume decoded fields for this explicit source.
    });
```

`sendStandardCommand` builds and then uses the existing `sendFrame -> write` path.
A valid `84` generates `85` for recognized fields via the same path. A local write
is not device execution success. Old EB90 frames are refused on a standard-selected
link. No polling, automatic port opening or startup command is introduced.

For optional startup binding, add a section to the existing working-directory
`config.ini` (the checked-in file is left unchanged):

```ini
[TerminalModem]
DeviceId=Ante
Transport=serial
Mode=standard
```

Serial IDs currently registered by MainWindow: `VF`, `LEO`, `Navi`, `Power`, `Ante`,
`Wave`; choose the actual controlled link rather than inferring it from the name.
For TCP use `Transport=tcp` and a new distinct ID, e.g. `DeviceId=TerminalTCP`.
MainWindow creates/registers the existing `Tcp` class for that ID without connecting.
Its existing `portConnect({host, port})` API/configuration dialog can be connected by
the caller; no new Ethernet UI or guessed endpoint is added. There is no existing
test codec/mode selector in the inspected tree, so configuration enables standard
only; explicit Test selection is available through the API.

This change exposes parsed frames/state and leaves the current fixed UI and
`DeviceData/DisplaySnapshot/ReceivePlaceholder` display boundary unchanged. No
automatic mapping from KA RF to IF frequency or from TOD to the independent
navigation device is made; those field/source mappings still need confirmation.

## Compatibility decisions requiring real samples/specification

The supplied source emits inconsistent lengths. Default `SourceCompatible` accepts
canonical lengths plus exactly these observed differences, only after checksum and
field structure validation: `83/84` omit the command byte (length smaller by 1);
`87` omits ten TLV-header bytes (smaller by 10, only for all five known factory
fields). Accepted frames mark `source_length_compatibility`. Set
`LengthPolicy::Strict` to require canonical lengths. Outgoing frames always use
canonical length; no arbitrary length mismatch or checksum fallback is accepted.

Still unconfirmed: formal length definition, temperature signedness, switch/status
bit positions on the firmware target, UTC seconds' epoch, C0's device semantics,
the 47 keyword collision, physical field limits and exact display mappings.
The supplied full-query serializer reports only beam 0 despite four-slot storage.
These are not expanded into invented telemetry or hardware behavior.

## Offline validation

`tests/terminal_modem/terminal_modem_tests.pro` builds QtTest tests with Qt5 Core,
Network and SerialPort. They cover fixed byte vectors, registered commands,
split/concatenated frames, escaping including length/checksum, field widths/scales,
malformed/truncated frames, bounds, unknown keys, source-length compatibility,
connection isolation, actual SerialPort/Tcp receive-signal wiring, mode exclusivity
and in-memory send/85 reply routing. They never open a hardware port/socket.
The existing normalized-display suite remains the UI regression target.

Validated on 2026-11-02: terminal protocol suite 28 passed; normalized-display and
startup binding suite 10 passed; no failures/skips. Built with Qt 5.15.2
msvc2019_64 libraries and the installed MSVC 19.16 qmake/nmake toolchain; UI tests
used the offscreen platform. Qt5 qmake could not read the Chinese workspace path,
so builds used an ASCII temporary source snapshot whose hashes matched the workspace.
Native VS2019/v142 project builds and real device interoperability were not run.
Existing Qt header encoding, offscreen font and legacy auto-slot warnings remain.
