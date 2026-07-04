/*
 * pins.h — GPIO pin assignments for the Forgix T8 board (RP2350 + Trion T8)
 *
 * Matches the "RP2350 <-> Trion T8 configuration interface" table in the
 * repo root readme.md, and the original Adiuvo forge_fpga_loader firmware
 * (see /BitStream_Loader/firmware/pico/include/board_config.h upstream).
 */

#pragma once

// ── FPGA configuration bus (native RP2350 hw SPI0 pins) ──────────────────
#define PIN_FPGA_CS      1   // SPI0 CSn  -> T8 G3  (GPIOL_01_SS)
#define PIN_FPGA_CLK     2   // SPI0 SCK  -> T8 F3  (GPIOL_02_CCK)
#define PIN_FPGA_MOSI    3   // SPI0 TX   -> T8 F2  (GPIOL_04_CDI0)

// ── FPGA control / status ─────────────────────────────────────────────────
#define PIN_FPGA_nRESET  4   // CRESET, active LOW
#define PIN_FPGA_DONE    5   // CDONE, HIGH when configured
#define PIN_FPGA_nSTATUS 6   // STATUS (GPIOL_21_STATUS)

// ── Oscillator enable (Y2, clocks the T8) ─────────────────────────────────
#define PIN_FPGA_OSC_EN  19  // drive HIGH before/around configuration

// ── Post-configuration UART bridge (same physical pins as CLK/MOSI) ──────
// GPIO2/GPIO3 are switched from GPIO_FUNC_SPI to GPIO_FUNC_UART_AUX once the
// FPGA reports DONE (see fpga_ctrl.c). On the RP2350, UART0 TX/RX reach these
// pads ONLY through the UART_AUX function (11); the plain UART function (2) is
// UART0 CTS/RTS here, which would leave TX undriven.
#define PIN_FPGA_UART_TX PIN_FPGA_CLK   // GPIO2, UART0 TX  (via UART_AUX)
#define PIN_FPGA_UART_RX PIN_FPGA_MOSI  // GPIO3, UART0 RX  (via UART_AUX)
#define FPGA_UART_INSTANCE uart0
#define FPGA_UART_BAUD_HZ  115200
