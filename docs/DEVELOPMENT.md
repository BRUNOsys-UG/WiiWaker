# Development

The original ESP32 controller runs in VHCI controller-only mode. WiiWaker
implements a small Bluetooth Classic host for one console, with explicit HCI
commands, L2CAP signaling, SDP and the minimal HID reports required for SYNC.
The SDP/HID records are constructed from documented protocol IDs and lengths.
The controller interface is designed for power control rather than gameplay.

- `wii_protocol.h`: packet and SDP encoders, HID status/acknowledgement.
- `wii_radio.h`: HCI state machine, link key handling and bounded transport.
- `WiiWaker.ino`: ESP32 VHCI, NVS, HTTP and Wi-Fi adapters.
- `network_service.h` / `network_config.h`: Wi-Fi, MQTT and Home Assistant discovery.
- `portal_ui.h`: standalone mobile-first web portal.

The controller owns the local Bluetooth address; no Nintendo MAC is cloned.
Pairing accepts only a console-class Classic device during the explicit
window. The Wii's binary address is used as the six-byte permanent-pairing
PIN. A link key and HID activity must both be observed before storing a bond.
Ordinary pairing closes with reason 0x13, never the power reason.

A Power request reconnects to the saved host, supplies its saved key when
requested and issues one HCI disconnect with reason 0x15 after ACL connection.
No automatic retry of the Power operation is made. Local HCI disconnect
completion is not state feedback from the console. Power Off reuses the A
reconnection path with the saved link key. It requires successful authentication,
both HID channels configured in both directions, a host HID output report and
drained ACL frames. After a one-second dwell it disconnects using reason 0x15
without pressing A. A failed handshake closes normally with reason 0x13;
if reason 0x15 is rejected, the engine attempts a normal disconnect. There
is no automatic second power request. The power monitor never issues a power disconnect.

## Power-state diagnostic

The ProbeConnect / ProbeLink / ProbeCancel / ProbeClosing states manage
manual and scheduled ACL-only probes.
The L2CAP echo response window is three seconds after ACL connection.
A request/response identifier must match. A valid peer signaling message
sets `hostSignal`; incoming channel requests are explicitly rejected.
Normal disconnect reason 0x13 is used on every probe cleanup path. No
HID authentication is initiated, although a previously saved link key can
be supplied if the controller asks for it. No pairing is initiated and no
NVS settings are changed.

The classifier requires a clean ACL connection, HCI status 0x00 and local
Disconnect Complete 0x16. A matching Echo Response yields `on`; two
consecutive clean silent probes with no host signaling and confirmed local
ACL packet delivery yield `off`. Everything else yields `unknown` and
resets standby confirmation. The second standby sample follows after one
second; established states are checked every 30 seconds. State is cleared
when a power/A operation is accepted or transport fails. It is not persisted.
The monitor schedules its first probe and post-action probe after two seconds
of idle; only the main loop, not HTTP polling, invokes it. Commands queued
while an automatic probe is active are dispatched once after cleanup, before
any new automatic probe. An uncertain cleanup never dispatches that command.
GET status remains passive.

## Regression tests

```bash
bash tests/run.sh
python3 tests/test-release.py
python3 tests/test-promotion.py
node --check web/installer.js
```

The host-side suite exercises the Bluetooth protocol, networking, state monitoring,
the portal and release packaging.
Optional installer test: install Python Playwright and Chromium, then run
`python3 tests/test-web-installer.py`.

## Hardware regression tests

- Build with pinned SDK and flash an original ESP32.
- Watch initialization, then pair with Wii red SYNC. Verify actual console
  pairing / assignment and persisted bond.
- Restart ESP32, verify no spontaneous power operation.
- With mains connected and Wii in red or orange standby, press Power once.
  Observe LED and video output. Verify Wake + A dismisses the health screen.
- With the console on, press Power Off and check the LED and video output.
  Verify that the temporary controller disappears and all controller slots
  are available. Also verify that Press A still disconnects with reason 0x13.
- Verify ordinary pairing / removal never changes Wii power state.
- Confirm automatic on/off recognition, both standby modes and transitions
  using a real power button. Test with four paired Wiimotes connected and
  check that no HID session or power transition is caused by polling.
- Send Wake + A and Power Off during a background probe and verify that
  each queued operation executes once after cleanup.
- Verify failure on unreachable console, no repeated power commands, Wi-Fi
  AP/STA/fallback and MQTT behavior. Test factory reset and re-pair.

Limitations: no gameplay, IR/motion peripherals, extensions, speaker,
or direct console power telemetry (state is inferred). Only the original Wii is targeted.
