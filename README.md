# BRUNOsys – WiiWaker

WiiWaker provides wireless power control for the original Nintendo Wii
using an ESP32 with Bluetooth Classic. It operates through the Wii Remote
Bluetooth interface and requires no modification of the console, USB
connection to the Wii or external switching hardware.

## Features

- Power On, Standby and Wake + A to dismiss the health screen.
- Automatic Bluetooth-based console power-state monitoring.
- Local web interface with pairing, remote controls and network settings.
- HTTP API, MQTT and automatic Home Assistant discovery.
- Persistent Bluetooth pairing and network configuration.
- Browser-based installation and firmware updates.

## Hardware requirements

- Original ESP32-WROOM-32 or ESP32-WROVER, at least 4 MB flash. ESP32-C3, S2,
  S3, C6 and other devices without Bluetooth Classic are not supported.
- Original Nintendo Wii connected to mains power. Wii U is not supported.
- Independent power supply for the ESP32.
- Local Wi-Fi network for MQTT and Home Assistant integration.

## Installation

Use the GitHub release downloads or the project's browser-based firmware
installer. The factory image is intended for first-time installation; an
app-only update preserves settings with the compatible partition layout.

To build from source, activate ESP-IDF 6.1.1. Arduino-ESP32 4.0.0 and
ESP-MQTT 1.1.0 are provided as pinned components.

```bash
./build.sh
./flash.sh --port /dev/cu.usbserial-XXXX --monitor
```

The port can be omitted if exactly one supported USB serial port is detected.
Use `./build.sh --reset-config` to regenerate incompatible SDK settings.
Erasing the flash removes all saved configuration and pairing data.

## Setup

1. Join the **WiiWaker** Wi-Fi access point (password: `wiipower`).
   Open the captive portal or http://192.168.4.1/.
2. Switch on the Wii.
3. Select **Pairing & reset → Start pairing** and press the red SYNC button
   on the Wii within 45 seconds. Wait for the pairing confirmation.
4. Under **Network & MQTT**, select Station mode and configure your Wi-Fi
   network. After the ESP32 restarts, open http://wiiwaker.local/ or its DHCP address.

The setup access point is available independently of Bluetooth. In station
mode the access point is disabled; if Wi-Fi connection fails, the setup
access point returns after 30 seconds.

## Console controls

| Control | Function |
| --- | --- |
| Wake + A | Wake the Wii and dismiss the health screen |
| Standby | Put the running Wii into standby |
| Power On | Wake the Wii without pressing A |
| Press A | Send an A press to the running Wii |

The wake-to-A delay is adjustable under **Unlock settings** (1–30 seconds,
default 5 seconds). The selected delay applies to requests from the current
web page; MQTT uses the default value.

Use Power On and Wake + A from standby, and Standby or Press A while the Wii
is on. Command acceptance and console power state are reported separately.

**Remove pairing** clears saved registration without affecting network settings.
**Factory reset** resets all local settings.

## Power state monitoring

WiiWaker infers console power from short Bluetooth ACL connections without
opening HID channels. The monitor runs independently of HTTP and MQTT
requests and does not send power commands.

| State | Meaning |
| --- | --- |
| `on` | L2CAP Echo Response received and connection closed normally |
| `off` | Two consecutive clean connections with no echo response or host signaling |
| `unknown` | Connection failed, result ambiguous, or state awaiting confirmation |

The state is checked every 30 seconds and after pairing or a control action.
A tentative standby result is checked again after one second. A user command
received during a background check is queued and runs after normal cleanup.

**Connection details → Probe power state** provides a manual diagnostic.
Power state is inferred from Bluetooth response behavior, not direct console
telemetry; console firmware and standby mode can affect the result.

## HTTP API

| HTTP request | Function |
| --- | --- |
| GET /status or /power/status | Device and console status |
| POST /power | Power On |
| POST /power/toggle | Alias for Power On |
| POST /power/off | Standby |
| POST /power/wake-a | Wake + A; optional `delay` in milliseconds (1000–30000, default 5000) |
| POST /press-a | Press A |
| POST /power/probe | Manual power-state diagnostic |
| POST /pair | Open permanent SYNC pairing |
| POST /repair | Remove local pairing; requires `confirm=yes` |
| POST /factory-reset | Reset local settings; requires `confirm=yes` |

## MQTT and Home Assistant

Enable MQTT and optionally **Home Assistant discovery** under **Network & MQTT**.
The device-specific base topic is `wiiwaker/wiiwaker_<bluetooth-mac>`.

| Topic suffix | Payload or content |
| --- | --- |
| /command | One of the commands below (non-retained only) |
| /result | Command acceptance or rejection |
| /status | Bluetooth and console power status JSON |
| /availability | online / offline |

Home Assistant discovers the following buttons, together with a separate
**Console power** sensor.

| Button | MQTT command |
| --- | --- |
| Power On | power |
| Standby | power_off |
| Wake + A | wake_a |
| Press A | press_a |

The console power sensor uses the `consolePower` field of the status payload.

## Network security

WiiWaker is designed for a trusted local network. HTTP and MQTT are
unencrypted, the local portal is unauthenticated, and the setup access point
uses a documented password. Do not expose the device directly to the internet.
Wi-Fi and MQTT credentials and Bluetooth pairing are stored in the ESP32's
local non-volatile storage. Pair only with trusted devices.

## Development and license

See [Development](docs/DEVELOPMENT.md) and [Build and release](docs/RELEASING.md).

GPL-3.0-only. Original project concept and development: Benedikt Hübschen
(BRUNOsys). See [LICENSE](LICENSE), [NOTICE](NOTICE) and
[third-party notices](THIRD_PARTY_NOTICES.txt).

Independent project. Not affiliated with or endorsed by Nintendo.
Wii is a trademark of Nintendo.
