#!/usr/bin/env python3
"""Client for the thread-scanner firmware JSONL stream.

Reads the USB CDC serial port of the ESP32-C6 (or stdin) and prints one JSON
object per line, optionally filtered and pretty-printed.

Examples:
    python3 contrib/read_stream.py                              # /dev/ttyACM0 @ 115200, raw JSONL
    python3 contrib/read_stream.py -p /dev/ttyACM1 --pretty    # indented JSON
    python3 contrib/read_stream.py --radio thread               # only the "thread" array is kept
    python3 contrib/read_stream.py --min-rssi -70               # drop weak signals (both radios)
    python3 contrib/read_stream.py --log capture.jsonl          # also append raw lines to a file
    minicom -D /dev/ttyACM0 -b 115200 > dump.txt                # or just use minicom / cat
    cat dump.txt | python3 contrib/read_stream.py --stdin --pretty

Requires: pip install pyserial   (only when reading from a serial port)
"""

import argparse
import json
import sys
import time

DEFAULT_PORT = "/dev/ttyACM0"
DEFAULT_BAUD = 115200


def parse_args(argv=None):
    p = argparse.ArgumentParser(
        description="Read the thread-scanner JSONL stream from the ESP32-C6 USB CDC port."
    )
    p.add_argument("-p", "--port", default=DEFAULT_PORT,
                   help=f"serial device (default: {DEFAULT_PORT})")
    p.add_argument("-b", "--baud", type=int, default=DEFAULT_BAUD,
                   help=f"baud rate; nominal on USB CDC (default: {DEFAULT_BAUD})")
    p.add_argument("--radio", choices=["all", "thread", "wifi"], default="all",
                   help="keep only one radio's array in each line (default: all)")
    p.add_argument("--min-rssi", type=int, default=None, metavar="DBM",
                   help="drop entries with rssi below this value (both radios)")
    p.add_argument("--pretty", action="store_true",
                   help="indent each JSON object instead of one compact line")
    p.add_argument("--log", metavar="FILE",
                   help="also append the raw received lines to FILE")
    p.add_argument("--stdin", action="store_true",
                   help="read lines from stdin instead of a serial port")
    return p.parse_args(argv)


def filter_obj(obj, radio, min_rssi):
    """Return a copy of a scan object with the filters applied.

    WiFi entries without an SSID (hidden networks) are always dropped.
    """
    out = dict(obj)
    if "wifi" in out:
        out["wifi"] = [e for e in out["wifi"] if e.get("ssid")]
    if radio != "all":
        for key in ("thread", "wifi"):
            if key in out and key != radio:
                out[key] = []
    if min_rssi is not None:
        for key in ("thread", "wifi"):
            if key in out:
                out[key] = [e for e in out[key] if e.get("rssi", -128) >= min_rssi]
    return out


def render(obj, pretty):
    if pretty:
        return json.dumps(obj, indent=2, ensure_ascii=False)
    return json.dumps(obj, separators=(",", ":"), ensure_ascii=False)


def handle_line(raw, args, logf):
    line = raw.strip()
    if not line:
        return
    if logf is not None:
        logf.write(line + "\n")
        logf.flush()
    try:
        obj = json.loads(line)
    except json.JSONDecodeError:
        print(line, flush=True)  # not JSON (e.g. stray boot log): pass through
        return
    obj = filter_obj(obj, args.radio, args.min_rssi)
    print(render(obj, args.pretty), flush=True)


def run_stdin(args, logf):
    for raw in sys.stdin:
        handle_line(raw, args, logf)


def run_serial(args, logf):
    try:
        import serial  # pyserial
    except ImportError:
        sys.exit("pyserial is required for serial reading: pip install pyserial")

    while True:
        try:
            ser = serial.Serial(args.port, args.baud, timeout=1)
        except (serial.SerialException, OSError) as e:
            print(f"[waiting for {args.port}: {e}]", file=sys.stderr, flush=True)
            time.sleep(2)
            continue
        print(f"[connected to {args.port} @ {args.baud} baud]", file=sys.stderr, flush=True)
        try:
            while True:
                raw = ser.readline()
                if raw:
                    handle_line(raw.decode("utf-8", "replace"), args, logf)
        except KeyboardInterrupt:
            print("\n[stopped by user]", file=sys.stderr, flush=True)
            ser.close()
            return
        except (serial.SerialException, OSError) as e:
            print(f"[port lost: {e}; reconnecting]", file=sys.stderr, flush=True)
            try:
                ser.close()
            except Exception:
                pass
            time.sleep(2)


def main(argv=None):
    args = parse_args(argv)
    logf = open(args.log, "a", encoding="utf-8") if args.log else None
    try:
        if args.stdin:
            run_stdin(args, logf)
        else:
            run_serial(args, logf)
    finally:
        if logf is not None:
            logf.close()


if __name__ == "__main__":
    main()
