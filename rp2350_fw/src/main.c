/*
 * main.c — Forgix T8 RP2350 firmware entry point.
 *
 * Composite USB device:
 *  - MSC "FORGIX_T8" drive: drop a FIRMWARE.HEX bitstream to program the
 *    Trion T8 over SPI (see msc_disk.c / fpga_ctrl.c).
 *  - CDC serial: once the FPGA is configured, a raw passthrough bridge to
 *    its UART0 (see uart_bridge.c).
 *
 * Reset to BOOTSEL: this firmware does not use pico_stdio_usb, so it has no
 * vendor reset interface for picotool/reset_to_bootsel.py-style tools.
 * Instead it implements the classic "1200 bps touch" convention (as used by
 * Arduino bootloaders): set the CDC port's baud rate to 1200 and close it
 * (e.g. `stty -F /dev/ttyACM0 1200` or opening+closing a pyserial port at
 * 1200 baud) to jump to the ROM bootloader. See tud_cdc_line_coding_cb().
 */

#include "tusb.h"
#include "pico/stdlib.h"
#include "pico/bootrom.h"

#include "fpga_ctrl.h"
#include "msc_disk.h"
#include "uart_bridge.h"

static volatile bool _bootsel_requested = false;

void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const *p_line_coding) {
    (void)itf;
    if (p_line_coding->bit_rate == 1200) {
        /* Do NOT reset here: this callback runs inside tud_task(), before
         * the control transfer's STATUS stage completes. Resetting
         * immediately can leave the host's SET_LINE_CODING request hanging
         * and wedge the USB port. Just flag it; main() resets from the
         * main loop a few iterations later, once tud_task() has had a
         * chance to finish acking the request normally. */
        _bootsel_requested = true;
    }
}

int main(void) {
    fpga_ctrl_init();
    msc_disk_init();

    tusb_init();

    absolute_time_t bootsel_at = nil_time;

    while (true) {
        tud_task();
        msc_disk_task();
        if (fpga_ctrl_uart_bridge_active()) {
            uart_bridge_task();
        }

        if (_bootsel_requested && is_nil_time(bootsel_at)) {
            bootsel_at = make_timeout_time_ms(100);
        }
        if (!is_nil_time(bootsel_at) && time_reached(bootsel_at)) {
            reset_usb_boot(0, 0);
        }
    }
}
