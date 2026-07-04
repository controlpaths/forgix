# RP2350 firmware

## `src/` — MSC drag-and-drop loader + CDC UART bridge (this repo)

Custom firmware, built from [`src/`](src) via [`scripts/build_fw.sh`](../scripts/build_fw.sh):

- Enumerates as a **`FORGIX_T8`** USB Mass Storage drive containing a single
  `FIRMWARE.HEX` file. Drag-and-drop (overwrite) an Efinity SPI-passive
  bitstream (`.hex`) onto it to program the Trion T8 — no host script
  required. The file is streamed straight to SPI as it's written, so there's
  no practical size limit tied to RP2350 RAM. While loading, the CDC serial
  port (below) prints progress; it goes quiet once the load finishes.
- Once the FPGA reports `DONE`, GPIO2/GPIO3 (previously SPI `CLK`/`MOSI`)
  switch to hardware **UART0**, the `FORGIX_T8` drive disappears/unmounts
  (reported "medium not present" over SCSI — the CDC connection itself is
  never interrupted), and the CDC port becomes a **raw passthrough bridge**
  to the FPGA's UART (GPIO2 = UART0 TX, GPIO3 = UART0 RX). Open it with any
  serial terminal to send/receive data to/from FPGA-side gateware that
  implements a matching UART (8-N-1 at `FPGA_UART_BAUD_HZ`, 115200 by default).

  > **RP2350 UART_AUX gotcha.** GPIO2/GPIO3 only expose UART0 TX/RX through the
  > RP2350 **`UART_AUX` function (11)**, not the plain `UART` function (2) —
  > on these pads function 2 is UART0 **CTS/RTS**. So the bridge selects
  > `GPIO_FUNC_UART_AUX` in [`fpga_ctrl.c`](src/fpga_ctrl.c); using
  > `GPIO_FUNC_UART` leaves TX undriven and the FPGA's `rx` line stuck idle
  > high (nothing is received on either side). This was verified on the bench
  > with a scope on the raw line and a UART echo round-trip.
- Once loaded, the drive stays gone until the board is reset, re-flashed, or
  sent the magic reprogram sequence over the CDC bridge — see
  [Reprogramming without a reset](#reprogramming-without-a-reset) below.

Build (requires `PICO_SDK_PATH` set to a pico-sdk >= 2.0.0 checkout with
RP2350 support):

```bash
export PICO_SDK_PATH=/path/to/pico-sdk
scripts/build_fw.sh
```

Produces `rp2350_fw/forgix_t8_fw.uf2`. Flash by holding BOOTSEL while
plugging in the board, then copying the `.uf2` onto the `RPI-RP2` drive that
appears (or see the CDC-based method below once this firmware is already
running).

The SPI programming sequence (`OSC_EN` → `CS_N`/`CRESET_N` setup → SPI init →
reset pulse → stream bitstream → trailing clocks → poll `DONE` → release
`CS_N`) is ported from Adiuvo's original firmware (see below) — same pins,
same timings, same SPI mode (3, `CPOL=1`/`CPHA=1`, 8 MHz default).

## Reprogramming without a reset

[`fpga_loader/reset_and_load.py`](../fpga_loader/reset_and_load.py) resets
either half of the board over the CDC port and can load a new file in the
same step — no physical reset, no BOOTSEL button/pad access needed:

```bash
cd fpga_loader
python -m pip install -r requirements.txt      # pyserial

python reset_and_load.py                                     # reset the FPGA, drive comes back
python reset_and_load.py ../examples/blink_led/output/blink_led.hex          # reset the FPGA + load it
python reset_and_load.py ../examples/blink_led/output/blink_led.hex --port /dev/ttyACM0
python reset_and_load.py --target rp2350                     # reset the RP2350 to BOOTSEL
python reset_and_load.py --target rp2350 ../rp2350_fw/forgix_t8_fw.uf2  # + reflash it
python reset_and_load.py --list                               # list serial ports
```

- `--target fpga` (default): while the CDC port is bridging the FPGA's UART
  (drive gone, board already programmed once), it sends the 10-byte magic
  sequence **`FORGIXBOOT`** as plain data over that same CDC connection. The
  firmware resets the Trion T8 and brings the `FORGIX_T8` drive back. This
  is handled in [`uart_bridge.c`](src/uart_bridge.c): the host→FPGA byte
  stream is scanned for the sequence (matched bytes are held back and only
  forwarded to the FPGA UART if they turn out *not* to complete the
  pattern, so normal traffic is unaffected). If a file is given, it's
  copied onto the drive as `FIRMWARE.HEX`.
- `--target rp2350`: resets the RP2350 itself into its ROM BOOTSEL
  bootloader using the 1200 bps touch (see
  [Resetting to BOOTSEL from the CDC port](#resetting-to-bootsel-from-the-cdc-port)
  below for how that works) and waits for the resulting `RP2350` drive. If a
  file is given (a `.uf2`), it's copied onto that drive to reflash the
  RP2350.

The script auto-detects the port by the Raspberry Pi USB VID (`0x2E8A`) and
polls for the target volume across Linux (`/media/$USER`,
`/run/media/$USER`, `/proc/mounts`), macOS (`/Volumes`) and Windows (drive
letters matched by volume label).

## Resetting to BOOTSEL from the CDC port

This firmware doesn't use `pico_stdio_usb`, so it has no vendor "reset"
interface for tools like `picotool reboot` (those only work against firmware
built with `pico_stdio_usb` enabled).
Instead it implements the classic **"1200 bps touch"** convention used by
Arduino bootloaders: set the CDC port's baud rate to 1200 and close it, and
the board jumps straight to the ROM BOOTSEL bootloader — no physical BOOTSEL
button/pad access needed. `reset_and_load.py --target rp2350` (above) does
exactly this; the manual equivalents are:

```bash
# Linux/macOS — one-liner, no Python deps
stty -F /dev/ttyACM0 1200   # macOS: stty -f /dev/cu.usbmodemXXXX 1200

# or with pyserial, if the port is already in use by something else
python3 -c "import serial,time; s=serial.Serial('/dev/ttyACM0', 1200); time.sleep(0.3); s.close()"
```

```powershell
# Windows (PowerShell) — open and close the port at 1200 baud
$p = new-Object System.IO.Ports.SerialPort COM7,1200; $p.Open(); Start-Sleep -m 300; $p.Close()
```

A moment later the `FORGIX_T8`/CDC device disappears and an `RPI-RP2` mass
storage drive appears instead — copy a freshly built `forgix_t8_fw.uf2` onto
it to reflash (see [Build](#src--msc-drag-and-drop-loader--cdc-uart-bridge-this-repo)
above). If nothing happens, the port may not exist yet (board still
enumerating) or already be in BOOTSEL — check with `lsusb` (look for
`2e8a:1001` = firmware running, `2e8a:000f` = already in BOOTSEL).