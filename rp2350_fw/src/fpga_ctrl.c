/*
 * fpga_ctrl.c — Trion T8 passive-SPI configuration + UART handoff
 * See fpga_ctrl.h for the sequencing summary and provenance.
 */

#include "fpga_ctrl.h"
#include "pins.h"
#include "uart_bridge.h"
#include "debug_log.h"
#include "msc_disk.h"

#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "pico/time.h"

#include "tusb.h"

static bool _uart_bridge_active = false;
static uint32_t _stream_bytes_total = 0;
static uint32_t _stream_bytes_logged = 0;

static void _configure_output(uint pin, bool initial_value) {
    gpio_init(pin);
    gpio_put(pin, initial_value);
    gpio_set_dir(pin, GPIO_OUT);
}

static void _configure_input(uint pin) {
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
}

static void _claim_spi_pins(void) {
    gpio_set_function(PIN_FPGA_CLK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_FPGA_MOSI, GPIO_FUNC_SPI);
}

void fpga_ctrl_init(void) {
    _configure_output(PIN_FPGA_OSC_EN, true);
    _configure_output(PIN_FPGA_CS, true);
    _configure_output(PIN_FPGA_nRESET, false); /* hold FPGA in reset until first program */
    _configure_input(PIN_FPGA_DONE);
    _configure_input(PIN_FPGA_nSTATUS);
    _uart_bridge_active = false;
}

void fpga_ctrl_begin_program(uint32_t spi_hz) {
    if (_uart_bridge_active) {
        uart_bridge_deinit();
        _uart_bridge_active = false;
    }

    const uint32_t hz = (spi_hz == 0u) ? FPGA_CTRL_DEFAULT_SPI_HZ : spi_hz;
    debug_logf("Programming Trion T8...");
    _stream_bytes_total = 0;
    _stream_bytes_logged = 0;

    /* OSC_EN stays driven from fpga_ctrl_init(); re-assert defensively. */
    gpio_put(PIN_FPGA_OSC_EN, true);
    sleep_ms(FPGA_CTRL_OSC_STARTUP_MS);

    _configure_output(PIN_FPGA_CS, true);
    _configure_output(PIN_FPGA_nRESET, true);
    _configure_input(PIN_FPGA_DONE);
    _configure_input(PIN_FPGA_nSTATUS);

    spi_init(spi0, hz);
    spi_set_format(spi0, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    _claim_spi_pins();

    gpio_put(PIN_FPGA_CS, false);
    gpio_put(PIN_FPGA_nRESET, false);
    sleep_ms(FPGA_CTRL_RESET_LOW_MS);
    gpio_put(PIN_FPGA_nRESET, true);
    sleep_ms(FPGA_CTRL_RESET_RELEASE_MS);
}

void fpga_ctrl_stream(const uint8_t *data, size_t len) {
    /* Called from tud_msc_write10_cb() — a TinyUSB class callback context.
     * Do NOT call tud_task() here: TinyUSB does not support re-entrant
     * tud_task() calls from within a class driver callback. Chunks handed
     * to us from the MSC write path are always small (well under 65535 B),
     * so a single blocking SPI write is fast enough not to need pumping. */
    size_t offset = 0;
    while (offset < len) {
        size_t remaining = len - offset;
        size_t chunk = remaining > 65535u ? 65535u : remaining;
        spi_write_blocking(spi0, data + offset, chunk);
        offset += chunk;
    }
    _stream_bytes_total += (uint32_t)len;
    if (_stream_bytes_total - _stream_bytes_logged >= 32768u) {
        _stream_bytes_logged = _stream_bytes_total;
        debug_logf("Programming: %lu bytes sent", (unsigned long)_stream_bytes_total);
    }
}

bool fpga_ctrl_end_program(void) {
    /* Only ever called from the main loop (msc_disk_task()'s idle-timeout
     * path) — never from a TinyUSB callback — so pumping tud_task() while
     * polling DONE below, and the blocking USB detach/reconnect further
     * down, are both safe here. */
    static const uint8_t zeros[FPGA_CTRL_EXTRA_CLOCK_BYTES] = {0};
    spi_write_blocking(spi0, zeros, sizeof(zeros));

    bool done_high = false;
    absolute_time_t deadline = make_timeout_time_ms(FPGA_CTRL_DONE_TIMEOUT_MS);
    while (!time_reached(deadline)) {
        if (gpio_get(PIN_FPGA_DONE)) {
            done_high = true;
            break;
        }
        tud_task();
    }

    gpio_put(PIN_FPGA_CS, true);

    if (done_high) {
        debug_logf("FPGA configured OK (%lu bytes)", (unsigned long)_stream_bytes_total);
        /* GPIO2/GPIO3 expose UART0 TX/RX only via the RP2350 UART_AUX
         * function (11); the plain UART function (2) is CTS/RTS on these
         * pins, which would leave TX undriven (FPGA rx line stuck idle). */
        gpio_set_function(PIN_FPGA_UART_TX, GPIO_FUNC_UART_AUX);
        gpio_set_function(PIN_FPGA_UART_RX, GPIO_FUNC_UART_AUX);
        uart_bridge_init();
        _uart_bridge_active = true;
        msc_disk_eject(); /* drive disappears; CDC becomes the raw FPGA bridge */
    } else {
        debug_logf("FPGA configuration FAILED (DONE timeout)");
    }

    return done_high;
}

void fpga_ctrl_abort(void) {
    if (_uart_bridge_active) {
        uart_bridge_deinit();
        _uart_bridge_active = false;
    }
    gpio_put(PIN_FPGA_CS, true);
    gpio_put(PIN_FPGA_nRESET, false);
    sleep_ms(FPGA_CTRL_RESET_LOW_MS);
    gpio_put(PIN_FPGA_nRESET, true);
}

uint32_t fpga_ctrl_pin_state(void) {
    uint32_t state = 0;
    if (gpio_get(PIN_FPGA_DONE))    state |= FPGA_CTRL_PIN_DONE;
    if (gpio_get(PIN_FPGA_nSTATUS)) state |= FPGA_CTRL_PIN_STATUS;
    return state;
}

bool fpga_ctrl_uart_bridge_active(void) {
    return _uart_bridge_active;
}
