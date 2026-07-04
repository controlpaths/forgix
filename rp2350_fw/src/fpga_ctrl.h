/*
 * fpga_ctrl.h — Trion T8 passive-SPI configuration + UART handoff
 *
 * Sequencing ported from Adiuvo's original forge_fpga_loader firmware
 * (fpga_config.c): OSC_EN -> CS/CRESET setup -> SPI init -> reset pulse ->
 * stream bitstream -> trailing clocks -> poll DONE -> release CS.
 * Once configured, the same CLK/MOSI pins are handed off to a hardware
 * UART0 bridge (see uart_bridge.h) for application data.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Default SPI clock for FPGA configuration (Hz). Matches the original
// firmware and fpga_loader/load_fpga.py's default.
#define FPGA_CTRL_DEFAULT_SPI_HZ   8000000u

// Trailing zero clock bytes sent after the bitstream (lets the Trion T8
// finish internal startup once all config bits are shifted in).
#define FPGA_CTRL_EXTRA_CLOCK_BYTES 32u

// Timings (ms), matching the original firmware's board_config.h defaults.
#define FPGA_CTRL_OSC_STARTUP_MS    1u
#define FPGA_CTRL_RESET_LOW_MS      2u
#define FPGA_CTRL_RESET_RELEASE_MS  5u
#define FPGA_CTRL_DONE_TIMEOUT_MS   500u

// Bit0 = DONE, bit1 = STATUS, for fpga_ctrl_pin_state().
#define FPGA_CTRL_PIN_DONE   (1u << 0)
#define FPGA_CTRL_PIN_STATUS (1u << 1)

/* One-time GPIO/peripheral bring-up. Leaves the FPGA held in reset (CRESET
 * LOW is NOT asserted here — fpga_ctrl_begin_program() does that); OSC_EN is
 * driven high immediately since the fabric needs a running clock whenever it
 * is configured. Call once at startup, before tusb_init(). */
void fpga_ctrl_init(void);

/* Begin a configuration cycle: tears down the UART bridge if it was active,
 * re-claims GPIO2/GPIO3 as SPI0, and runs the OSC_EN / CS_N / CRESET_N /
 * spi_init sequence. Safe to call again to restart a session (e.g. a new
 * file dropped on the MSC drive). */
void fpga_ctrl_begin_program(uint32_t spi_hz);

/* Stream bitstream bytes to the FPGA over SPI0 (chunked internally). */
void fpga_ctrl_stream(const uint8_t *data, size_t len);

/* Finish a configuration cycle: sends FPGA_CTRL_EXTRA_CLOCK_BYTES trailing
 * zero bytes, polls CDONE (pumping tud_task() while waiting) up to
 * FPGA_CTRL_DONE_TIMEOUT_MS, then deasserts CS_N. Returns true if DONE went
 * high. On success, also switches GPIO2/GPIO3 to the UART0 bridge. */
bool fpga_ctrl_end_program(void);

/* Abort an in-progress configuration (e.g. host disconnected mid-write):
 * deasserts CS_N and pulses CRESET_N low/high again, leaving the FPGA in a
 * clean unconfigured state. Does not start the UART bridge. */
void fpga_ctrl_abort(void);

/* Bit0 = DONE, bit1 = STATUS (see FPGA_CTRL_PIN_* above). */
uint32_t fpga_ctrl_pin_state(void);

/* True once fpga_ctrl_end_program() has switched to UART bridge mode. */
bool fpga_ctrl_uart_bridge_active(void);
