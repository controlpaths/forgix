# blink_led — Trion T8 RGB LED (red) blink

Minimal Efinity example for the **Forgix** board: it blinks the **red** channel
of the on-board RGB LED (D1) at ~1 Hz. Built entirely from the command line
(no Efinity GUI), using the executables under `~/Applications/efinity/2026.1`.

## Design

- **Top module**: [`rtl/blink_led.v`](rtl/blink_led.v) — a free-running counter
  whose MSB drives the red LED; green and blue are held off. No reset (Trion
  flip-flops power up to 0 after configuration).
- **Clock**: 32 MHz oscillator `Y2` on ball `B4` (`GPIOL_20 / PLLIN`). The
  oscillator is gated by the RP2350 (`OSC_EN`), which the loader firmware
  enables around configuration.

## Pinout

| Signal    | Ball | Trion resource   | Net (schematic) |
|:----------|:----:|:-----------------|:----------------|
| `aclk`    | B4   | `GPIOL_20_PLLIN` | 32 MHz osc Y2   |
| `led_r_n` | E1   | `GPIOL_10`       | RGB red   (`R`) |
| `led_g_n` | F1   | `GPIOL_06`       | RGB green (`G`) |
| `led_b_n` | G1   | `GPIOL_05`       | RGB blue  (`B`) |

LEDs are **active-low** (common anode): drive `0` to light a channel.

> **Red pin note.** Adiuvo's reference `plasm_led` design maps `led_r_n` to
> `G1`, but the board schematic shows net `R` on **E1** (in series with the
> 680 Ω resistor `R7`, the classic red-channel value), with `B` on `G1`. This
> example follows the schematic, so `led_r_n → E1`. If your board lights blue
> instead of red, swap the `led_r_n`/`led_b_n` balls in
> [`blink_led_io.isf`](blink_led_io.isf) and rebuild.

## Build (headless)

The build is driven by the shared script in [`scripts/`](../../scripts), which
takes the project directory as its argument. From the repo root:

```bash
scripts/build.sh examples/blink_led
```

It sources the Efinity environment and runs the full command-line flow:

1. `gen_peri.py` generates `blink_led.peri.xml` from `blink_led_io.isf`
   (pin assignments), via the Efinity Python API.
2. `efx_run … -f compile` runs **synthesis → interface → place & route →
   bitstream** (`efx_map`, `efx_pnr`, `efx_pgm`).
3. The design **reports** and the programming **`.hex`** are copied into
   `output/` (created by the build; not tracked in git).

The project name is taken from the directory name, so the folder must contain
`blink_led.xml`, `blink_led_io.isf`, `rtl/`, and (optionally) `blink_led.sdc`.
Override the Efinity location with `EFINITY_HOME` if it is not at
`~/Applications/efinity/2026.1`.

## Outputs (`output/`)

| File | Contents |
|:-----|:---------|
| `blink_led.hex`         | Bitstream for the RP2350 loader (SPI active x1) |
| `blink_led.map.rpt`     | Synthesis / resource usage |
| `blink_led.res.csv`     | Resource summary (FFs, LUTs, …) |
| `blink_led.timing.rpt`  | Static timing (post-route) |
| `blink_led.pt_timing.rpt` | Post-route timing (detailed) |
| `blink_led.place.rpt` / `blink_led.route.rpt` | Placement / routing |
| `blink_led.pinout.rpt` / `blink_led.pinout.csv` | Final pin assignment |
| `blink_led.interface.csv` | Interface (I/O) configuration |

## Program the board

Copy the `.hex` onto the `FORGIX_T8` drive exposed by the drag-and-drop
firmware, or reset + load in one step (see
[`rp2350_fw/readme.md`](../../rp2350_fw/readme.md)):

```bash
cp output/blink_led.hex /media/$USER/FORGIX_T8/FIRMWARE.HEX
# or, if a bitstream is already running (drive gone, CDC in bridge mode):
python ../../fpga_loader/reset_and_load.py output/blink_led.hex
```

Once loaded, the red LED blinks.
