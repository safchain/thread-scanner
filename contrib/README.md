# contrib

Host-side helpers for the thread-scanner firmware.

## read_stream.py — JSONL stream client

Reads the firmware's USB CDC port (default `/dev/ttyACM0`) and prints the
JSONL stream, one JSON object per line.

```bash
pip install pyserial          # only needed for serial reading

python3 contrib/read_stream.py                          # raw JSONL, like `cat /dev/ttyACM0`
python3 contrib/read_stream.py --pretty                 # indented, human-readable
python3 contrib/read_stream.py -p /dev/ttyACM1          # different USB port
python3 contrib/read_stream.py --radio thread           # keep only Thread networks
python3 contrib/read_stream.py --radio wifi             # keep only WiFi APs
python3 contrib/read_stream.py --min-rssi -70           # drop weak signals (both radios)
python3 contrib/read_stream.py --log capture.jsonl      # also save raw lines to a file
python3 contrib/read_stream.py < dump.txt --stdin       # re-process a saved capture
```

The script reconnects automatically if the USB port disappears (re-enumeration,
reset), passes through non-JSON lines (e.g. boot logs) unchanged, drops WiFi
entries without an SSID (hidden networks), and exits cleanly on Ctrl-C. Baud
rate is nominal on USB CDC but accepted for minicom parity (`-b 115200`).

Plain `minicom -D /dev/ttyACM0 -b 115200` or `cat /dev/ttyACM0 | jq .` work too.
