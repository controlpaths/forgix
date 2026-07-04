/*
 * uart_bridge.h — raw passthrough between the USB CDC port and the FPGA's
 * UART0 (GPIO2 TX / GPIO3 RX), active once the Trion T8 is configured.
 *
 * No framing: bytes written by the host over CDC go straight to UART TX,
 * and bytes received on UART RX go straight to the host over CDC.
 */

#pragma once

/* Initializes hardware UART0 on PIN_FPGA_UART_TX/RX at FPGA_UART_BAUD_HZ.
 * Call only after the pins have been switched to GPIO_FUNC_UART (see
 * fpga_ctrl_end_program()). */
void uart_bridge_init(void);

/* Releases the UART peripheral. Call before switching the pins back to SPI
 * for a new programming session. */
void uart_bridge_deinit(void);

/* Pumps data in both directions. Call every main-loop iteration while the
 * bridge is active (fpga_ctrl_uart_bridge_active() == true). */
void uart_bridge_task(void);
