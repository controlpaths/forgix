/*
 * tusb_config.h — TinyUSB config for the Forgix T8 RP2350 firmware.
 *   Composite device: MSC (drag-and-drop FIRMWARE.HEX loader) + CDC (raw
 *   UART bridge to the FPGA once configured).
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// ── Common ────────────────────────────────────────────────────────────────
#define CFG_TUSB_RHPORT0_MODE    (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)
#define CFG_TUSB_OS              OPT_OS_PICO
#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN       __attribute__((aligned(4)))

// ── Device ────────────────────────────────────────────────────────────────
#define CFG_TUD_ENABLED          1
#define CFG_TUD_ENDPOINT0_SIZE   64

// Class drivers — CDC + MSC only
#define CFG_TUD_CDC              1
#define CFG_TUD_MSC              1
#define CFG_TUD_HID              0
#define CFG_TUD_MIDI             0
#define CFG_TUD_VENDOR           0

// CDC FIFO sizes (bytes) — raw passthrough, keep generous so bursts don't
// stall the UART bridge task.
#define CFG_TUD_CDC_RX_BUFSIZE   256
#define CFG_TUD_CDC_TX_BUFSIZE   256
#define CFG_TUD_CDC_EP_BUFSIZE   64

// MSC — one LUN, 512 B blocks matching the virtual FAT12 disk in msc_disk.c
#define CFG_TUD_MSC_EP_BUFSIZE   512

#ifdef __cplusplus
}
#endif
