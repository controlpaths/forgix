/*
 * debug_log.h — lightweight printf-style debug logging over the CDC port.
 *
 * Non-blocking: writes are best-effort (dropped if the host isn't reading
 * fast enough or hasn't opened the port), so this never stalls the main
 * loop. Useful for bring-up/troubleshooting since the firmware has no
 * other status channel (no LEDs, no stdio).
 *
 * NOTE: once the FPGA configures successfully, uart_bridge_task() also
 * writes raw FPGA UART bytes to this same CDC port. Debug lines below are
 * newline-terminated and prefixed with "[dbg] " so they can still be told
 * apart from raw passthrough data if both are interleaved.
 */

#pragma once

/* printf-style logging over CDC. Safe to call at any time (checks
 * tud_cdc_connected() internally and never blocks). */
void debug_logf(const char *fmt, ...);
