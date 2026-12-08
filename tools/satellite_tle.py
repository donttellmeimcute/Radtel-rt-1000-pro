#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Install a selected set of local TLEs and FM downlinks on an open RT-1000 Pro."""

import argparse
from pathlib import Path
import struct

from cps_link import CpsLink, sum8


def checked_id(line, number):
    if (len(line) != 69 or not line.isascii() or not line.startswith(f"{number} ")
            or not line[2:7].isdigit() or not line[-1].isdigit()):
        raise ValueError(f"invalid TLE line {number}")
    checksum = sum(int(char) if char.isdigit() else char == "-" for char in line[:-1])
    if checksum % 10 != int(line[-1]):
        raise ValueError(f"invalid checksum for TLE line {number}")
    return int(line[2:7])


def downlink(value):
    try:
        catalog_id, hz = map(int, value.split("=", maxsplit=1))
    except ValueError as exc:
        raise argparse.ArgumentTypeError("use NORAD_ID=FREQUENCY_HZ") from exc
    if not 0 < catalog_id <= 99999 or not 18_000_000 <= hz < 1_300_000_000:
        raise argparse.ArgumentTypeError("invalid NORAD ID or downlink frequency")
    return catalog_id, hz


def build_payload(tle, profiles):
    if not 1 <= len(profiles) <= 6:
        raise ValueError("select between one and six downlinks")
    frequencies = dict(profiles)
    if len(frequencies) != len(profiles):
        raise ValueError("duplicate downlink ID")
    lines = [line for line in tle.splitlines() if line.strip()]
    records = {}
    cursor = 0
    while cursor < len(lines):
        if lines[cursor].startswith("1 "):
            name = ""
        else:
            name = lines[cursor].removeprefix("0 ").strip()
            cursor += 1
        if cursor + 1 >= len(lines):
            raise ValueError("incomplete TLE pair")
        first, second = lines[cursor:cursor + 2]
        catalog_id = checked_id(first, 1)
        if checked_id(second, 2) != catalog_id:
            raise ValueError("TLE catalog IDs do not match")
        if catalog_id in frequencies:
            if catalog_id in records:
                raise ValueError(f"duplicate TLE for {catalog_id}")
            label = name.encode("ascii", "replace")[:15] or str(catalog_id).encode("ascii")
            records[catalog_id] = struct.pack("<II16s70s70s", catalog_id, frequencies[catalog_id],
                                              label, first.encode("ascii"), second.encode("ascii"))
        cursor += 2
    missing = frequencies.keys() - records.keys()
    if missing:
        raise ValueError(f"TLE missing for {', '.join(map(str, sorted(missing)))}")
    return (struct.pack("<B3x", len(records)) + b"".join(records[i] for i in frequencies)).ljust(1024, b"\0")


def install(port, payload):
    link = CpsLink(port)
    try:
        link.enter()
        try:
            capability = b"\xB1SAT"
            link.ser.write(capability + bytes([sum8(capability)]))
            if link.ser.read(4) != b"SAT1":
                raise IOError("the connected radio lacks the RT-1000 Pro satellite catalog protocol")
            link.write_block(0xB0, 0x5301, payload)
        finally:
            link.leave()
    finally:
        link.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True)
    parser.add_argument("--tle", type=Path, required=True)
    parser.add_argument("--downlink", type=downlink, action="append", required=True, metavar="NORAD_ID=HZ")
    args = parser.parse_args()
    try:
        payload = build_payload(args.tle.read_text(encoding="utf-8"), args.downlink)
        install(args.port, payload)
    except (ValueError, OSError) as error:
        parser.exit(1, f"{error}\n")
    print(f"Verified satellite catalog installed ({len(args.downlink)} entries).")


if __name__ == "__main__":
    main()
