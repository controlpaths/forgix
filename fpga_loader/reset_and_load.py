#!/usr/bin/env python3
"""Reset the Forgix board back to a programmable state, and optionally load
a new bitstream/firmware in one step.

Two independent targets, chosen with --target:

  fpga (default)
    While the RP2350 is bridging the FPGA's UART (i.e. after a bitstream has
    already been loaded once), the FORGIX_T8 drive is gone. Sending the
    10-byte magic sequence "FORGIXBOOT" as plain data over the CDC port
    makes the firmware reset the Trion T8 and bring the drive back (see
    rp2350_fw/src/uart_bridge.c). If a file is given, it's copied onto the
    drive as FIRMWARE.HEX to reprogram the FPGA.

  rp2350
    Resets the RP2350 itself into its ROM BOOTSEL bootloader, using the
    classic "1200 bps touch" convention (as used by Arduino bootloaders):
    setting the CDC port's line coding to 1200 baud and closing it, no data
    bytes involved (see tud_cdc_line_coding_cb() in rp2350_fw/src/main.c).
    The RP2350 firmware itself never sees "1200" as data, only as the
    requested baud rate of a USB SET_LINE_CODING request. If a file is
    given, it's copied onto the resulting RPI-RP2/RP2350 drive to reflash
    the RP2350 (typically rp2350_fw/forgix_t8_fw.uf2).

Usage:
    python reset_and_load.py                                  # reset the FPGA, don't load
    python reset_and_load.py bitstream.hex                     # reset the FPGA + load it
    python reset_and_load.py bitstream.hex --port /dev/ttyACM0
    python reset_and_load.py --target rp2350                   # reset the RP2350 to BOOTSEL
    python reset_and_load.py --target rp2350 ../rp2350_fw/forgix_t8_fw.uf2  # + reflash it
    python reset_and_load.py --list                            # list serial ports
"""
from __future__ import annotations

import argparse
import shutil
import sys
import time
from pathlib import Path

try:
    import serial
    from serial.tools import list_ports
except ImportError:  # pragma: no cover
    sys.exit("pyserial is not installed. Run: python -m pip install pyserial")

FPGA_RESET_MAGIC = b"FORGIXBOOT"
FPGA_VOLUME_LABEL = "FORGIX_T8"
FPGA_FIRMWARE_NAME = "FIRMWARE.HEX"

# Bootrom BOOTSEL drive label observed on this board (RP2350).
BOOTSEL_VOLUME_LABEL = "RP2350"
BOOTSEL_TOUCH_BAUD = 1200

# Raspberry Pi USB vendor ID, used to auto-detect the RP2350 CDC port.
RPI_VID = 0x2E8A


def find_ports() -> list:
    return list(list_ports.comports())


def autodetect_port() -> str:
    candidates = [p for p in find_ports() if p.vid == RPI_VID]
    if len(candidates) == 1:
        return candidates[0].device
    if not candidates:
        raise SystemExit(
            "no Raspberry Pi USB CDC port found; specify one with --port "
            "(use --list to see available ports)")
    ports = ", ".join(p.device for p in candidates)
    raise SystemExit(f"multiple RP2350 ports found ({ports}); pick one with --port")


# --- Reset actions -----------------------------------------------------------
def send_fpga_reset(port: str, baud: int = 115200) -> None:
    """Write the magic byte sequence that resets the Trion T8 and brings the
    FORGIX_T8 drive back. The baud rate here is just the CDC's nominal data
    rate — the reset is triggered by the bytes themselves, not by 1200 bps
    (that trick is only for --target rp2350, see send_rp2350_bootsel_touch)."""
    with serial.Serial(port, baud, timeout=1.0, write_timeout=1.0) as ser:
        ser.write(FPGA_RESET_MAGIC)
        ser.flush()
    print(f"Sent FPGA reset sequence on {port}.")


def send_rp2350_bootsel_touch(port: str) -> None:
    """The classic "1200 bps touch": open the port with the line coding set
    to 1200 baud and close it. No data is sent — the RP2350 firmware acts on
    the SET_LINE_CODING request itself (see tud_cdc_line_coding_cb())."""
    ser = serial.Serial()
    ser.port = port
    ser.baudrate = BOOTSEL_TOUCH_BAUD
    ser.open()
    time.sleep(0.3)
    ser.close()
    print(f"Sent 1200 bps BOOTSEL touch on {port}.")


# --- Volume discovery -------------------------------------------------------
def find_volume(label: str, timeout: float = 5.0, poll_interval: float = 0.25) -> Path | None:
    """Poll for a volume with the given label to (re)appear, return its
    mount path."""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        vol = _find_volume_once(label)
        if vol is not None:
            return vol
        time.sleep(poll_interval)
    return None


def _find_volume_once(label: str) -> Path | None:
    if sys.platform == "win32":
        return _find_volume_windows(label)
    if sys.platform == "darwin":
        candidate = Path("/Volumes") / label
        return candidate if candidate.is_dir() else None
    return _find_volume_linux(label)


def _find_volume_linux(label: str) -> Path | None:
    import getpass

    user = getpass.getuser()
    for root in (f"/media/{user}", f"/run/media/{user}", "/media", "/mnt"):
        candidate = Path(root) / label
        if candidate.is_dir():
            return candidate

    try:
        with open("/proc/mounts", "r", encoding="utf-8", errors="replace") as f:
            for line in f:
                fields = line.split()
                if len(fields) < 2:
                    continue
                mount_point = fields[1]
                if Path(mount_point).name == label:
                    return Path(mount_point)
    except OSError:
        pass
    return None


def _find_volume_windows(label: str) -> Path | None:
    import ctypes

    kernel32 = ctypes.windll.kernel32  # type: ignore[attr-defined]
    bitmask = kernel32.GetLogicalDrives()
    for i in range(26):
        if not (bitmask & (1 << i)):
            continue
        letter = f"{chr(ord('A') + i)}:\\"
        vol_name_buf = ctypes.create_unicode_buffer(261)
        ok = kernel32.GetVolumeInformationW(
            ctypes.c_wchar_p(letter), vol_name_buf, ctypes.sizeof(vol_name_buf),
            None, None, None, None, 0)
        if ok and vol_name_buf.value.upper() == label.upper():
            return Path(letter)
    return None


def copy_to_volume(src: Path, volume: Path, dest_name: str | None = None) -> None:
    dest = volume / (dest_name or src.name)
    shutil.copyfile(src, dest)
    print(f"Copied {src.name} ({src.stat().st_size} bytes) -> {dest}")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Reset the Forgix board (FPGA or RP2350) to a programmable "
                    "state, optionally loading a new file in the same step.")
    parser.add_argument("file", nargs="?",
                        help="File to load after reset: a bitstream .hex for "
                             "--target fpga, or a firmware .uf2 for --target rp2350")
    parser.add_argument("--target", choices=("fpga", "rp2350"), default="fpga",
                        help="What to reset: the Trion T8 FPGA (default) or the "
                             "RP2350 itself (BOOTSEL, to reflash the RP2350 firmware)")
    parser.add_argument("--port", "-p",
                        help="Serial port (e.g. /dev/ttyACM0 or COM7). Auto-detected if omitted.")
    parser.add_argument("--baud", type=int, default=115200,
                        help="CDC baud rate used for --target fpga (ignored for --target "
                             "rp2350, which always uses the 1200 bps touch)")
    parser.add_argument("--timeout", type=float, default=8.0,
                        help="Seconds to wait for the drive to (re)appear")
    parser.add_argument("--list", action="store_true", help="List serial ports and exit")
    args = parser.parse_args(argv)

    if args.list:
        ports = find_ports()
        if not ports:
            print("No serial ports found.")
        for p in ports:
            vid = f"{p.vid:04x}" if p.vid is not None else "----"
            pid = f"{p.pid:04x}" if p.pid is not None else "----"
            print(f"{p.device}\t[{vid}:{pid}]\t{p.description}")
        return 0

    file = Path(args.file) if args.file else None
    if file is not None and not file.is_file():
        print(f"File not found: {file}", file=sys.stderr)
        return 2

    try:
        port = args.port or autodetect_port()

        if args.target == "fpga":
            send_fpga_reset(port, args.baud)
            label, dest_name = FPGA_VOLUME_LABEL, FPGA_FIRMWARE_NAME
        else:
            send_rp2350_bootsel_touch(port)
            label, dest_name = BOOTSEL_VOLUME_LABEL, None

        print(f"Waiting up to {args.timeout:.0f}s for the {label} drive...")
        volume = find_volume(label, timeout=args.timeout)
        if volume is None:
            print("Timed out waiting for the drive to reappear.", file=sys.stderr)
            return 1
        print(f"Drive ready: {volume}")

        if file is not None:
            copy_to_volume(file, volume, dest_name)
        return 0
    except Exception as exc:
        print(f"\nError: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())

