/*
 * hex_parser.c — see hex_parser.h.
 */

#include "hex_parser.h"

static inline bool _is_ws(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static inline int _nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

void hex_parser_init(hex_parser_t *p) {
    p->mode_detected = false;
    p->intel_hex_mode = false;
    p->have_pending_nibble = false;
    p->pending_nibble = 0;
    p->line_len = 0;
    p->eof_seen = false;
}

/* Decode one complete Intel HEX record ("line_buf[0..line_len)", no
 * trailing newline) and emit its data bytes if it's a type-00 record with a
 * valid checksum. Malformed/unsupported records are silently skipped —
 * there is no host-side recovery path once bytes are already streamed to
 * the FPGA, so we favour "skip" over "abort" for robustness. */
static void _process_intel_line(hex_parser_t *p, hex_emit_fn emit, void *user) {
    const char *s = p->line_buf;
    size_t n = p->line_len;

    if (n < 11 || s[0] != ':') return; /* too short to be a valid record */

    /* Decode the whole record (byte_count, addr_hi, addr_lo, type, data...,
     * checksum) from hex pairs. */
    size_t hex_chars = n - 1;
    if (hex_chars % 2 != 0) return;
    size_t nbytes = hex_chars / 2;
    if (nbytes < 5) return;

    uint8_t rec[HEX_PARSER_MAX_LINE / 2];
    if (nbytes > sizeof(rec)) return;

    for (size_t i = 0; i < nbytes; i++) {
        int hi = _nibble(s[1 + i * 2]);
        int lo = _nibble(s[1 + i * 2 + 1]);
        if (hi < 0 || lo < 0) return; /* not a hex digit, malformed */
        rec[i] = (uint8_t)((hi << 4) | lo);
    }

    uint8_t byte_count = rec[0];
    uint8_t type = rec[3];
    if ((size_t)(5 + byte_count) != nbytes) return; /* length mismatch */

    uint8_t sum = 0;
    for (size_t i = 0; i < nbytes; i++) sum = (uint8_t)(sum + rec[i]);
    if (sum != 0) return; /* bad checksum */

    if (type == 0x01) {
        p->eof_seen = true;
        return;
    }
    if (type == 0x00 && byte_count > 0) {
        emit(&rec[4], byte_count, user);
    }
    /* Types 0x02/0x04 (extended segment/linear address) and others are
     * accepted (checksum-validated) but not applied — see hex_parser.h. */
}

static void _feed_intel_hex(hex_parser_t *p, const uint8_t *chunk, size_t len,
                            hex_emit_fn emit, void *user) {
    for (size_t i = 0; i < len; i++) {
        char c = (char)chunk[i];
        if (p->eof_seen) continue;

        if (c == '\n' || c == '\r') {
            if (p->line_len > 0) {
                _process_intel_line(p, emit, user);
                p->line_len = 0;
            }
            continue;
        }
        if (p->line_len < HEX_PARSER_MAX_LINE) {
            p->line_buf[p->line_len++] = c;
        }
        /* Lines longer than HEX_PARSER_MAX_LINE are truncated and will fail
         * the checksum check in _process_intel_line — safe, just dropped. */
    }
}

static void _feed_plain_hex(hex_parser_t *p, const uint8_t *chunk, size_t len,
                            hex_emit_fn emit, void *user) {
    uint8_t out[64];
    size_t out_len = 0;

    for (size_t i = 0; i < len; i++) {
        char c = (char)chunk[i];
        if (_is_ws(c)) continue;

        int val = _nibble(c);
        if (val < 0) continue; /* ignore any stray non-hex character */

        if (!p->have_pending_nibble) {
            p->pending_nibble = (uint8_t)val;
            p->have_pending_nibble = true;
        } else {
            uint8_t byte = (uint8_t)((p->pending_nibble << 4) | (uint8_t)val);
            p->have_pending_nibble = false;
            out[out_len++] = byte;
            if (out_len == sizeof(out)) {
                emit(out, out_len, user);
                out_len = 0;
            }
        }
    }
    if (out_len > 0) emit(out, out_len, user);
}

void hex_parser_feed(hex_parser_t *p, const uint8_t *chunk, size_t len,
                     hex_emit_fn emit, void *user) {
    if (!p->mode_detected) {
        size_t i = 0;
        while (i < len && _is_ws((char)chunk[i])) i++;
        if (i == len) return; /* nothing but whitespace so far, keep waiting */

        p->intel_hex_mode = (chunk[i] == ':');
        p->mode_detected = true;
        chunk += i;
        len -= i;
    }

    if (p->intel_hex_mode) {
        _feed_intel_hex(p, chunk, len, emit, user);
    } else {
        _feed_plain_hex(p, chunk, len, emit, user);
    }
}
