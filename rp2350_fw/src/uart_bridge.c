/*
 * uart_bridge.c — see uart_bridge.h.
 *
 * Also watches the host->FPGA byte stream for a 10-character magic reset
 * sequence ("FORGIXBOOT"). Seeing it resets the Trion T8 and brings the
 * FORGIX_T8 drive back (see uart_bridge_task()), so the board can be
 * reprogrammed without a physical reset — see fpga_loader/reset_and_load.py.
 */

#include "uart_bridge.h"
#include "pins.h"
#include "fpga_ctrl.h"
#include "msc_disk.h"
#include "debug_log.h"

#include "hardware/uart.h"
#include "tusb.h"

#include <stdbool.h>
#include <stddef.h>

#define UART_BRIDGE_CHUNK 64u

/* Magic reset sequence in the host->FPGA stream. Bytes are forwarded to the
 * FPGA as they arrive — including those matching a growing prefix of the
 * sequence — and only the byte that *completes* the full sequence is withheld
 * and triggers the reset. Nothing is ever buffered, so a lone prefix byte
 * (e.g. a trailing 'F') always reaches the FPGA immediately. */
#define UART_BRIDGE_MAGIC     "FORGIXBOOT"
#define UART_BRIDGE_MAGIC_LEN (sizeof(UART_BRIDGE_MAGIC) - 1u)

static size_t _magic_match = 0;

void uart_bridge_init(void) {
    uart_init(FPGA_UART_INSTANCE, FPGA_UART_BAUD_HZ);
    uart_set_hw_flow(FPGA_UART_INSTANCE, false, false);
    uart_set_format(FPGA_UART_INSTANCE, 8, 1, UART_PARITY_NONE);
    uart_set_fifo_enabled(FPGA_UART_INSTANCE, true);
    _magic_match = 0;
}

void uart_bridge_deinit(void) {
    uart_deinit(FPGA_UART_INSTANCE);
}

static void _reset_for_reprogram(void) {
    debug_logf("Magic reset sequence received -> resetting FPGA, drive re-enabled");
    fpga_ctrl_abort();  /* resets the T8, tears down this UART bridge */
    msc_disk_rearm();   /* FORGIX_T8 reappears, ready for a new FIRMWARE.HEX */
}

/* Feeds one host->FPGA byte through the magic-sequence matcher. Every byte is
 * forwarded to the FPGA UART as it arrives; only the byte that *completes*
 * "FORGIXBOOT" is swallowed (not forwarded) and triggers the reset. Returns
 * true in that single case (caller must stop touching the UART immediately,
 * since uart_bridge_deinit() was just called). */
static bool _feed_magic_matcher(uint8_t b) {
    if (b == (uint8_t)UART_BRIDGE_MAGIC[_magic_match]) {
        _magic_match++;
        if (_magic_match == UART_BRIDGE_MAGIC_LEN) {
            _magic_match = 0;
            _reset_for_reprogram();
            return true; /* swallow the completing byte, don't forward it */
        }
    } else {
        /* Mismatch: restart the match, but this byte may itself be a fresh
         * start-of-sequence. */
        _magic_match = (b == (uint8_t)UART_BRIDGE_MAGIC[0]) ? 1u : 0u;
    }

    uart_write_blocking(FPGA_UART_INSTANCE, &b, 1);
    return false;
}

void uart_bridge_task(void) {
    /* Host -> FPGA (through the magic-sequence matcher) */
    if (tud_cdc_available()) {
        uint8_t buf[UART_BRIDGE_CHUNK];
        uint32_t n = tud_cdc_read(buf, sizeof(buf));
        for (uint32_t i = 0; i < n; i++) {
            if (_feed_magic_matcher(buf[i])) {
                return; /* UART just got deinitialized — stop here */
            }
        }
    }

    /* FPGA -> Host */
    uint8_t buf[UART_BRIDGE_CHUNK];
    uint32_t n = 0;
    while (n < sizeof(buf) && uart_is_readable(FPGA_UART_INSTANCE)) {
        buf[n++] = uart_getc(FPGA_UART_INSTANCE);
    }
    if (n > 0) {
        tud_cdc_write(buf, n);
        tud_cdc_write_flush();
    }
}

