/*
 * hex_parser.h — streaming decoder for Efinity plain-hex and Intel HEX
 * bitstream files.
 *
 * Designed to be fed arbitrary-sized byte chunks (as they arrive from MSC
 * sector writes, which do not align with ASCII line/byte boundaries) and to
 * emit decoded binary bytes as soon as they're available, without ever
 * buffering the whole file.
 *
 * Two formats are recognised, mirroring fpga_loader/load_fpga.py:
 *   - "Plain hex": whitespace-separated (or one-per-line) ASCII hex byte
 *     pairs, no ':' prefix. This is what Efinity actually emits (see
 *     fpga_loader/plasm_led.hex — one "XX" byte per line).
 *   - Intel HEX: ':'-prefixed records. Only contiguous, in-order type-00
 *     data records are supported in this streaming decoder (extended
 *     segment/linear address records — types 02/04 — are accepted for
 *     checksum purposes but their address value is not applied, since doing
 *     so correctly would require buffering the whole file to handle
 *     gaps/reordering). This matches the expected shape of a single
 *     contiguous configuration bitstream.
 *
 * The format is auto-detected from the first non-whitespace character of
 * the file (':' => Intel HEX, hex digit => plain hex).
 */

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define HEX_PARSER_MAX_LINE 64  /* longest Intel HEX record we accept */

typedef void (*hex_emit_fn)(const uint8_t *data, size_t len, void *user);

typedef struct {
    bool mode_detected;
    bool intel_hex_mode;

    /* Plain-hex mode: odd-nibble carry across chunk boundaries. */
    bool    have_pending_nibble;
    uint8_t pending_nibble;

    /* Intel HEX mode: partial line buffer. */
    char   line_buf[HEX_PARSER_MAX_LINE];
    size_t line_len;
    bool   eof_seen;
} hex_parser_t;

/* Reset all state — call before starting a new file transfer. */
void hex_parser_init(hex_parser_t *p);

/* Feed the next chunk of raw file bytes. Calls emit(data, len, user) zero or
 * more times with decoded binary bytes, in order, as soon as they're ready.
 */
void hex_parser_feed(hex_parser_t *p, const uint8_t *chunk, size_t len,
                     hex_emit_fn emit, void *user);
