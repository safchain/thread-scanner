# Connecting the ESP32-C6 DevKitC-1 to a phone over USB

The DevKitC-1's USB-C port (female) is wired to the chip's USB-Serial/JTAG
controller, which our firmware uses as a USB CDC ACM **device** carrying the
JSONL stream. The phone is the USB **host**. Both sides are female, so you
need a **USB-C male-to-male** link:

- off the shelf: a "USB-C male to USB-C male" data/OTG cable, or
- a USB-C **female-to-female coupler** joining two ordinary USB-C cables, or
- hand-made: two USB-C male plugs/breakouts wired as below.

## Wiring schema (hand-made male-to-male, USB 2.0 only)

Wire **by signal name** between the two plugs; physically this means crossing
the rows of a USB-C plug: plug #1 A-row pin `n` → plug #2 B-row pin `n`
(e.g. A6→B6, A5→B5). Both rows carry the same signals at the same index.

```
 USB-C PLUG #1  (into the PHONE)                USB-C PLUG #2  (into the DevKitC-1)
 phone = HOST: sources VBUS 5 V, Rp on its CC   devkit = DEVICE: 5.1 kOhm Rd on CC is
                                                already on the devkit PCB (do not add one)

   A1  GND   ───────────────┐   ┌────────────  B1  GND
   A12 GND   ───────────────┼───┼────────────  B12 GND
   A4  VBUS  ───────────────┼───┼────────────  B4  VBUS  ┐ 5 V from the phone
   A9  VBUS  ───────────────┘   └────────────  B9  VBUS  ┘ powers the devkit
   A5  CC1   ───────────────────────  B5  CC2           plug/unplug + role detect
   A6  D+    ────────┐        ┌──────  B6  D+           ┐ USB 2.0 data pair,
   A7  D-    ────────┴────────┴──────  B7  D-           ┘ keep twisted, short run
   shell SHIELD ────────────────────  shell SHIELD

   NOT connected (fine for USB 2.0 full-speed 12 Mbps):
   A2 A3 A8 A10 A11 / B2 B3 B8 B10 B11  (USB3 SS pairs + SBU) and VCONN
```

### Minimal signal set

| Signal | Plug pins (both rows) | Notes |
|---|---|---|
| GND | A1, A12, B1, B12 | |
| VBUS 5 V | A4, A9, B4, B9 | phone (host) powers the devkit |
| CC | A5 (CC1), B5 (CC2) | pass one through; devkit has the Rd pull-down onboard |
| D+ / D- | A6/B6, A7/B7 | twisted pair |
| Shield | shell | connect shell to shell |

### Full USB-C pin reference (plug, mating face)

| Pin | Signal | Pin | Signal |
|---|---|---|---|
| A1 | GND | B1 | GND |
| A2 | SSTX1+ | B2 | SSTX2+ |
| A3 | SSTX1- | B3 | SSTX2- |
| A4 | VBUS | B4 | VBUS |
| A5 | CC1 | B5 | CC2 |
| A6 | D+ (USB2) | B6 | D+ (USB2) |
| A7 | D- (USB2) | B7 | D- (USB2) |
| A8 | SBU1 | B8 | SBU2 |
| A9 | VBUS | B9 | VBUS |
| A10 | SSRX2- | B10 | SSRX2- |
| A11 | SSRX2+ | B11 | SSRX2+ |
| A12 | GND | B12 | GND |

## Practical notes

- **Power:** in host mode the phone puts 5 V on VBUS and the devkit boots from
  it. If you power the devkit from another source instead, **leave VBUS
  unwired** in a custom cable so two 5 V rails are never paralleled.
- The devkit's CC pins already have the 5.1 kOhm device pull-downs on the PCB;
  the cable only passes CC through.
- Keep the cable short (< 1 m) and D+/D- as a twisted pair.
- The port is also used for flashing (`idf.py -p /dev/ttyACM0 flash` on a PC);
  that is unaffected.

## On the phone

Android has no `minicom`; use an app with USB CDC ACM host support, e.g.
**Serial USB Terminal** (Kai Morich). The devkit enumerates as a CDC device
with VID:PID `303A:1001` (Espressif USB-Serial/JTAG). Open it at 115200 baud
(nominal on USB CDC) and you will see one JSONL line every 5 s, e.g.:

```json
{"type":"scan","uptime_ms":10234,"thread":[{"pan_id":"0x1a2b","ext_pan_id":"dead00beef00cafe","coordinator":"9a:8b:7c:6d:5e:4f:30:21","band":"2.4GHz","channel":15,"rssi":-47,"lqi":212}],"wifi":[{"ssid":"HomeNet","bssid":"aa:bb:cc:dd:ee:ff","band":"2.4GHz","channel":6,"rssi":-58,"auth":"wpa2_psk"}]}
```

The app can log the stream to a file on the phone; `contrib/read_stream.py
--stdin --pretty` can re-process such a capture on a PC.
