# pb_led — RGB blink, red by default, blue while the button is pressed

Efinity example for the **Forgix** board: the on-board RGB LED (D1) blinks
**red** at ~1 Hz by default, and blinks **blue** while the user push-button
(SW1) is held down. Green is always off. Built from the command line (no GUI).

## Design

- **Top module**: [`rtl/pb_led.v`](rtl/pb_led.v) — a free-running counter
  blinks one channel; the (synchronized) button selects red vs blue. No reset.
- **Button**: SW1 is **active-low** (pressed = 0). An internal **weak pull-up**
  is enabled on the pin, so it reads `1` when released. The input goes through
  a 2-flop synchronizer.
- **Clock**: 32 MHz oscillator `Y2` on ball `B4` (`GPIOL_20 / PLLIN`).

## Pinout

| Signal    | Ball | Trion resource   | Notes                                  |
|:----------|:----:|:-----------------|:---------------------------------------|
| `aclk`    | B4   | `GPIOL_20_PLLIN` | 32 MHz oscillator Y2                    |
| `pb_n`    | G5   | `GPIOR_34`       | Push-button SW1, active-low + pull-up   |
| `led_r_n` | E1   | `GPIOL_10`       | RGB red, active-low (default blink)     |
| `led_g_n` | F1   | `GPIOL_06`       | RGB green, active-low (off)             |
| `led_b_n` | G1   | `GPIOL_05`       | RGB blue, active-low (blink while held) |

LEDs are **active-low** (common anode): drive `0` to light a channel.

> **Colour note.** The red (`E1`) / blue (`G1`) mapping follows the board
> schematic. Adiuvo's reference design swaps them (`led_r_n → G1`). If the
> default blink looks blue and the button turns it red, the mapping is the
> reference one — swap `led_r_n`/`led_b_n` in
> [`pb_led_io.isf`](pb_led_io.isf) and rebuild.

## Build (headless)

From the repo root:

```bash
scripts/build.sh examples/pb_led
```

Runs `gen_peri.py` (ISF → `pb_led.peri.xml`) then `efx_run … -f compile`
(synthesis → interface → place & route → bitstream). Reports and the
programming `.hex` are written to `output/` (created by the build; not tracked
in git). See [`scripts/`](../../scripts) for details.

## Program the board

Copy the `.hex` onto the `FORGIX_T8` drive exposed by the drag-and-drop
firmware, or reset + load in one step:

```bash
cp output/pb_led.hex /media/$USER/FORGIX_T8/FIRMWARE.HEX
# or, if a bitstream is already running (drive gone, CDC in bridge mode):
python ../../fpga_loader/reset_and_load.py output/pb_led.hex
```

Once loaded, the LED blinks red, and turns blue while you hold SW1.
