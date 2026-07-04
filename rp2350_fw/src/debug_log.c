/*
 * debug_log.c — see debug_log.h.
 *
 * IMPORTANT: this is called from inside TinyUSB class callbacks (e.g.
 * tud_msc_write10_cb), where calling tud_task() re-entrantly is unsafe and
 * unsupported by TinyUSB. This function must therefore never call
 * tud_task() itself — it only ever queues into the CDC TX FIFO (or drops
 * the tail if the FIFO is full) and returns immediately.
 */

#include "debug_log.h"

#include "tusb.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void debug_logf(const char *fmt, ...) {
    if (!tud_cdc_connected()) return;

    char buf[160];
    buf[0] = '[' ; buf[1] = 'd'; buf[2] = 'b'; buf[3] = 'g'; buf[4] = ']'; buf[5] = ' ';

    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf + 6, sizeof(buf) - 8, fmt, ap);
    va_end(ap);

    if (n < 0) return;
    size_t len = 6 + (size_t)n;
    if (len > sizeof(buf) - 2) len = sizeof(buf) - 2;
    buf[len++] = '\r';
    buf[len++] = '\n';

    /* Single best-effort attempt — no retry loop, no tud_task(). Whatever
     * doesn't fit in the FIFO right now is simply dropped. */
    tud_cdc_write(buf, len);
    tud_cdc_write_flush();
}
