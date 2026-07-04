# uart_mcu_fpga — RGB LED colour from UART commands

Efinity example for the **Forgix** board: the RP2350 bridges the host USB CDC
port to the FPGA's UART0, and the FPGA sets the on-board RGB LED (D1) colour
from single-character commands sent over that link. Built from the command
line (no GUI).

| Byte | Action        |
|:----:|:--------------|
| `R`  | LED red       |
| `G`  | LED green     |
| `B`  | LED blue      |
| `N`  | LED off       |

Any other byte is ignored and the current colour is held. At power-up the LED
starts off (Trion flip-flops configure to 0).

## Design

- **Top module**: [`rtl/uart_mcu_fpga.v`](rtl/uart_mcu_fpga.v) — instantiates
  the UART receiver, decodes each received byte and latches the RGB register.
- **UART receiver**: [`rtl/uart_rx.v`](rtl/uart_rx.v) — the reusable
  `uart_rx` module (8-N-1, data/valid/ready handshake) from
  `RTL_Modules/uart_rx`. `clks_per_bit = 278` (32 MHz / 115200 baud).
  `data_out_ready` is tied high so every byte is consumed as it arrives.
- **No reset**: the Trion powers up with all flip-flops at 0, so the LED
  starts off. `uart_rx`'s `aresetn` is tied high; its double-flop
  synchronizer settles to the idle-high line within two clocks (no false
  start bit, because the edge detector's previous-value register also powers
  up to 0).
- **Clock**: 32 MHz oscillator `Y2` on ball `B4` (`GPIOL_20 / PLLIN`).

## Pinout

| Signal    | Ball | Trion resource   | Notes                                        |
|:----------|:----:|:-----------------|:---------------------------------------------|
| `aclk`    | B4   | `GPIOL_20_PLLIN` | 32 MHz oscillator Y2                          |
| `uart_rx` | F3   | `GPIOL_02_CCK`   | RP2350 UART0 TX (GPIO2), 115200-8-N-1         |
| `led_r_n` | E1   | `GPIOL_10`       | RGB red, active-low                           |
| `led_g_n` | F1   | `GPIOL_06`       | RGB green, active-low                         |
| `led_b_n` | G1   | `GPIOL_05`       | RGB blue, active-low                          |

The UART line reuses the SPI configuration pin `F3` (`GPIOL_02_CCK`): once the
FPGA reports `DONE`, the RP2350 firmware switches its `GPIO2` from SPI `CLK`
to **UART0 TX** and streams the CDC port straight to it (see
[`rp2350_fw/readme.md`](../../rp2350_fw/readme.md)). This example only
receives, so the FPGA's UART TX pin (`F2`) is not used.

LEDs are **active-low** (common anode): drive `0` to light a channel.

## Build (headless)

From the repo root:

```bash
scripts/build.sh examples/uart_mcu_fpga
```

Runs `gen_peri.py` (ISF → `uart_mcu_fpga.peri.xml`) then `efx_run … -f compile`
(synthesis → interface → place & route → bitstream). Reports and the
programming `.hex` are written to `output/` (created by the build; not tracked
in git). See [`scripts/`](../../scripts) for details.

## Program the board

Using the drag-and-drop firmware in [`rp2350_fw/`](../../rp2350_fw): copy the
`.hex` onto the `FORGIX_T8` drive, or reset + load in one step:

```bash
# board fresh / drive present:
cp output/uart_mcu_fpga.hex /media/$USER/FORGIX_T8/FIRMWARE.HEX
# or, if a bitstream is already running (drive gone, CDC in bridge mode):
python ../../fpga_loader/reset_and_load.py output/uart_mcu_fpga.hex
```

Once loaded, the `FORGIX_T8` drive disappears and the CDC port becomes the
UART bridge to the FPGA. Open it with any serial terminal at **115200 baud**
and send a character to change the LED:

```bash
# Linux example (adjust the port); -echo optional
python3 -c "import serial; serial.Serial('/dev/ttyACM0',115200).write(b'R')"   # red
python3 -c "import serial; serial.Serial('/dev/ttyACM0',115200).write(b'G')"   # green
python3 -c "import serial; serial.Serial('/dev/ttyACM0',115200).write(b'B')"   # blue
python3 -c "import serial; serial.Serial('/dev/ttyACM0',115200).write(b'N')"   # off
```

Or, from an interactive terminal (`screen /dev/ttyACM0 115200`, `minicom`,
etc.), just type `R`, `G`, `B` or `N`.
