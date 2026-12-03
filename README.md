# Hevea Probe

ESP32-C6 signal power detector. The board passively scans for **Thread
(IEEE 802.15.4)** networks and **WiFi** access points, and streams the results
as **JSONL (one JSON object per line)** over its USB port. Any serial terminal
can consume the stream, e.g.:

```bash
minicom -D /dev/ttyACM0 -b 115200
```

Built with the Espressif stack: ESP-IDF v5.5.x, target `esp32c6`
(ESP32-C6-DevKitC-1). No Arduino, no external components.

## What it does

Every **5 seconds** the firmware emits one JSON line containing both radios:

```json
{"type":"scan","uptime_ms":10234,"thread":[{"pan_id":"0x1a2b","ext_pan_id":"dead00beef00cafe","coordinator":"9a:8b:7c:6d:5e:4f:30:21","band":"2.4GHz","channel":15,"rssi":-47,"lqi":212}],"wifi":[{"ssid":"HomeNet","bssid":"aa:bb:cc:dd:ee:ff","band":"2.4GHz","channel":6,"rssi":-58,"auth":"wpa2_psk"}]}
```

| Field | Meaning |
|---|---|
| `type` | `"scan"` for scan lines; also `"boot"` once at startup and `"ble"` status events (`event`: `advertising`, `connected`, `disconnected`, `init_failed`, `adv_start_failed`) |
| `uptime_ms` | device uptime in milliseconds |
| `thread[]` | one entry per detected Thread network (see below) |
| `wifi[]` | one entry per detected WiFi AP |

Thread network entry:

| Field | Meaning |
|---|---|
| `pan_id` | IEEE 802.15.4 PAN ID, e.g. `"0x1a2b"` |
| `ext_pan_id` | Thread Extended PAN ID, 16 hex chars (from the beacon payload) |
| `coordinator` | extended address of the network coordinator (beacon source), colon-separated |
| `band` | always `"2.4GHz"` (IEEE 802.15.4 lives in the 2.4 GHz band) |
| `channel` | 802.15.4 channel (11–26) |
| `rssi` | received signal power of the beacon, dBm |
| `lqi` | link quality indicator of the beacon |

WiFi entry: `ssid`, `bssid` (colon-separated), `band` (`"2.4GHz"` on the C6 —
the chip has no 5 GHz radio; derived from the channel, so `"5GHz"` would appear
on a dual-band chip), `channel`, `rssi` (dBm), `auth`
(`open`, `wep`, `wpa_psk`, `wpa2_psk`, `wpa_wpa2_psk`, `wpa3_psk`,
`wpa2_wpa3_psk`, `enterprise`, `wapi_psk`, `owe`, `wpa3_ent_192`, `unknown`).
WiFi APs without an SSID (hidden networks) are not emitted. Two entries with the
same SSID but different BSSIDs are different radios of the same AP (e.g. two
2.4 GHz channels, or a mesh node) — on the C6 both are always 2.4 GHz.

## Design notes

- **Passive detector, never joins.** The Thread side runs the OpenThread stack
  with only the link layer enabled (`otLinkSetEnabled`) and performs
  `otLinkActiveScan` on channels 11–26. MAC-layer beacon requests are sent to
  elicit beacons (this is how every scanner, including `ot-cli scan`, works);
  the device never attaches, joins, or commissions. The Thread network name is
  only readable after joining, so networks are identified by
  PAN ID + Extended PAN ID + coordinator address instead.
- **WiFi** runs in STA mode and only scans (`esp_wifi_scan_start`), never
  connects.
- The ESP32-C6 has a single 2.4 GHz radio shared by WiFi and 802.15.4. The two
  scans run sequentially each cycle and RF time is arbitrated by software
  coexistence (`CONFIG_ESP_COEX_SW_COEXIST_ENABLE=y`), so both scans work
  simultaneously with the usual coexistence trade-offs.
- **USB**: on the C6 the onboard USB port is the USB-Serial/JTAG CDC. The app
  installs the `usb_serial_jtag` driver on it and writes the JSONL stream there,
  so a single USB cable gives `/dev/ttyACM0` with pure JSONL. Console logs go
  to UART0 instead (see `sdkconfig.defaults`), so the stream stays clean.
- **Scan on demand**: the device scans only while a client is attached — a USB
  host on the CDC port (`/dev/ttyACM0`) or a connected BLE client. When idle it
  polls every 500 ms and emits nothing but the `boot` line; the first scan runs
  immediately when a client connects, then one line every 5 s. WiFi, Thread and
  BLE coexist on the C6's single 2.4 GHz radio, so scanning continues while a
  BLE client is connected.
- **BLE**: the device also advertises as `Hevea Probe` and exposes a Nordic
  UART Service (`6E400001-B5A3-F393-E0A9-E50E24DCCA9E`). Each JSONL line is sent
  as notifications on the TX characteristic (`6E400003-...`), chunked to the
  negotiated MTU (local MTU 517 requested). RX (`6E400002-...`) accepts writes
  and ignores them. Reading the TX characteristic returns the last line. Works
  with phone apps such as Serial Bluetooth Terminal — no cable needed. The link
  is unencrypted; use it on trusted networks only. See `docs/phone-connection.md`.

## Layout

```
CMakeLists.txt          project boilerplate
sdkconfig.defaults      esp32c6 defaults (console on UART0, OpenThread, coexistence)
partitions.csv          3 MB factory app partition
main/app_main.c         init + 5 s scanner task
main/usb_jsonl.c        JSONL writer on the USB-Serial/JTAG CDC port
main/ble_uart.c         BLE Nordic UART Service (NUS) streaming the same JSONL lines
main/wifi_scan.c        WiFi active scan
main/thread_scan.c      OpenThread active scan (channels 11-26)
main/report.c           cJSON line builder
contrib/read_stream.py  Python client that reads the USB port and prints/filters the JSONL stream
docs/phone-connection.md  wiring/options to connect a phone (USB cable or BLE)
```

## Build, flash, read

```bash
# once: install ESP-IDF v5.5.x for esp32c6
git clone --recursive --branch release/v5.5 --depth 1 https://github.com/espressif/esp-idf.git ~/esp/esp-idf
~/esp/esp-idf/install.sh esp32c6
. ~/esp/esp-idf/export.sh

cd thread-scanner
idf.py set-target esp32c6   # picks up sdkconfig.defaults
idf.py build
idf.py -p /dev/ttyACM0 flash   # USB-Serial/JTAG port still handles download mode

# IMPORTANT: sdkconfig.defaults only applies when sdkconfig is (re)created.
# After every `git pull` that may change sdkconfig.defaults, regenerate:
#   rm -f sdkconfig && idf.py set-target esp32c6 && idf.py build
# (Otherwise you get errors like "esp_bt.h: No such file or directory" when
#  CONFIG_BT_ENABLED was added, or a stale partition table.)

# consume the stream (baud is nominal on USB CDC)
minicom -D /dev/ttyACM0 -b 115200
# or: cat /dev/ttyACM0 | jq .
# or the bundled Python client (pip install -r contrib/requirements.txt):
python3 contrib/read_stream.py --pretty --min-rssi -70
```

Boot logs are on UART0 (pin header, 115200 8N1), e.g. with a USB-UART adapter:
`idf.py -p /dev/ttyUSB0 monitor`.

Notes:

- `sdkconfig.defaults` sets the flash size in the image header to 4 MB, which
  boots on both N4 (4 MB) and N8 (8 MB) DevKitC-1 modules (the bootloader only
  rejects when detected flash is *smaller* than the header). Set
  `CONFIG_ESPTOOLPY_FLASHSIZE="8MB"` only if you want the upper half of an N8.
- The app uses the custom `partitions.csv` with a 3 MB `factory` partition, so
  the ~1.1 MB binary fits with room to spare (also valid on 4 MB flash).
- Scanning starts as soon as a client connects (USB host or BLE); while no
  client is attached, no scan lines are emitted. While active, one line per 5 s.
- If no Thread network answers on a channel it simply doesn't appear in
  `thread[]`; the same for WiFi.
