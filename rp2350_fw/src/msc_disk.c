/*
 * msc_disk.c — see msc_disk.h.
 *
 * On-disk layout (FAT12, 512 B sectors):
 *   LBA 0        boot sector
 *   LBA 1..12    FAT (1 FAT, 12 sectors)
 *   LBA 13       root directory (16 entries: volume label only — the drive
 *                starts empty, any filename dropped here works, see below)
 *   LBA 14..     "data" region (4084 clusters x 4 sectors x 512 B ~= 8 MiB)
 *
 * LBAs 0..13 ("meta") are backed by a small mutable RAM buffer so the host's
 * own bookkeeping writes (FAT updates, new directory entries, file size)
 * round-trip normally and don't confuse the OS's filesystem driver.
 *
 * LBAs >= 14 ("data") are NOT stored. Instead, tud_msc_write10_cb() streams
 * each incoming chunk through hex_parser_feed() straight into
 * fpga_ctrl_stream(), so a FPGA bitstream of any supported size can be
 * programmed without ever holding it in RAM. Reads from the data region
 * return zero-filled placeholder content (write-only workflow).
 *
 * The trigger for "start a new programming session" is purely LBA-based
 * (first write into the data region while idle) — the firmware never reads
 * back directory entries or matches on a filename, so the file dropped onto
 * the drive can be named anything (there's no required "FIRMWARE.HEX").
 *
 * Caveat: this assumes the host writes the file's data region with strictly
 * increasing, contiguous LBAs (true for a normal single-file drag-and-drop
 * copy on Windows/macOS/Linux). Out-of-order or repeated writes to the data
 * region are detected (LBA != next expected) and dropped rather than fed to
 * the parser, to avoid corrupting the stream.
 */

#include "msc_disk.h"
#include "hex_parser.h"
#include "fpga_ctrl.h"

#include "tusb.h"
#include "pico/time.h"

#include <string.h>

#define DISK_BLOCK_SIZE       512u
#define META_SECTOR_COUNT     14u   /* boot(1) + FAT(12) + root dir(1) */
#define DATA_REGION_START_LBA META_SECTOR_COUNT
#define DATA_REGION_CLUSTERS  4084u /* max representable in FAT12 */
#define SECTORS_PER_CLUSTER   4u
#define DATA_REGION_SECTORS   (DATA_REGION_CLUSTERS * SECTORS_PER_CLUSTER)
#define TOTAL_SECTORS         (META_SECTOR_COUNT + DATA_REGION_SECTORS)

#define FAT_SECTOR_COUNT      12u
#define ROOT_ENTRY_COUNT      16u

#define IDLE_FINALIZE_MS      400u

static uint8_t meta[META_SECTOR_COUNT][DISK_BLOCK_SIZE];

enum { MSC_IDLE = 0, MSC_PROGRAMMING = 1 };

static volatile int      _state = MSC_IDLE;
static uint32_t          _next_expected_lba;
static hex_parser_t      _hex_ctx;
static absolute_time_t   _last_activity;

/* ── Disk image construction ──────────────────────────────────────────── */

static void _build_boot_sector(uint8_t *b) {
    memset(b, 0, DISK_BLOCK_SIZE);

    b[0] = 0xEB; b[1] = 0x3C; b[2] = 0x90;                 /* jmp boot */
    memcpy(&b[3], "MSDOS5.0", 8);                          /* OEM name */
    b[11] = 0x00; b[12] = 0x02;                            /* 512 B/sector */
    b[13] = SECTORS_PER_CLUSTER;                           /* sec/cluster */
    b[14] = 0x01; b[15] = 0x00;                            /* reserved sectors = 1 */
    b[16] = 0x01;                                          /* 1 FAT */
    b[17] = (uint8_t)(ROOT_ENTRY_COUNT & 0xFF);
    b[18] = (uint8_t)(ROOT_ENTRY_COUNT >> 8);
    b[19] = (uint8_t)(TOTAL_SECTORS & 0xFF);               /* TotSec16 */
    b[20] = (uint8_t)((TOTAL_SECTORS >> 8) & 0xFF);
    b[21] = 0xF8;                                          /* media: fixed disk */
    b[22] = (uint8_t)(FAT_SECTOR_COUNT & 0xFF);            /* FATSz16 */
    b[23] = (uint8_t)(FAT_SECTOR_COUNT >> 8);
    b[24] = 0x20; b[25] = 0x00;                            /* sec/track (dummy) */
    b[26] = 0x40; b[27] = 0x00;                            /* heads (dummy) */
    /* bytes 28-35: hidden sectors / TotSec32 = 0 */
    b[36] = 0x80;                                          /* drive number */
    b[37] = 0x00;                                          /* reserved */
    b[38] = 0x29;                                          /* boot signature */
    b[39] = 0x46; b[40] = 0x54; b[41] = 0x38; b[42] = 0x00; /* volume id "FT8\0" */
    memcpy(&b[43], "FORGIX_T8  ", 11);                     /* volume label */
    memcpy(&b[54], "FAT12   ", 8);                         /* filesystem type */
    b[510] = 0x55; b[511] = 0xAA;                          /* signature */
}

static void _build_fat(uint8_t *fat_sectors /* FAT_SECTOR_COUNT * 512 bytes */) {
    memset(fat_sectors, 0, (size_t)FAT_SECTOR_COUNT * DISK_BLOCK_SIZE);
    /* Entries 0,1 reserved (media descriptor + EOC marker). All other
     * clusters (including cluster 2) start out free — no file is
     * pre-allocated, so the host is free to name/allocate as it pleases. */
    fat_sectors[0] = 0xF8;
    fat_sectors[1] = 0xFF;
    fat_sectors[2] = 0xFF;
}

static void _write_dir_entry(uint8_t *entry, const char *name11, uint8_t attr,
                             uint16_t first_cluster, uint32_t file_size) {
    memcpy(entry, name11, 11);
    entry[11] = attr;
    /* bytes 12-19: reserved/timestamps left at 0 */
    entry[20] = 0; entry[21] = 0;                     /* FstClusHI (unused, FAT12) */
    entry[26] = (uint8_t)(first_cluster & 0xFF);       /* FstClusLO */
    entry[27] = (uint8_t)(first_cluster >> 8);
    entry[28] = (uint8_t)(file_size & 0xFF);           /* FileSize */
    entry[29] = (uint8_t)((file_size >> 8) & 0xFF);
    entry[30] = (uint8_t)((file_size >> 16) & 0xFF);
    entry[31] = (uint8_t)((file_size >> 24) & 0xFF);
}

static void _build_root_dir(uint8_t *root /* 512 bytes */) {
    memset(root, 0, DISK_BLOCK_SIZE);
    _write_dir_entry(&root[0 * 32], "FORGIX_T8  ", 0x08, 0, 0);      /* volume label */
    /* No pre-created file entry: the drive starts empty. Drop a bitstream
     * with any filename onto it — see the trigger note in the file header. */
    /* Remaining entries stay zeroed -> first byte 0x00 marks end-of-directory. */
}

void msc_disk_init(void) {
    _build_boot_sector(meta[0]);
    _build_fat(meta[1]); /* occupies meta[1..12], contiguous in the array */
    _build_root_dir(meta[13]);

    _state = MSC_IDLE;
    _next_expected_lba = DATA_REGION_START_LBA;
    hex_parser_init(&_hex_ctx);
}

/* ── Transfer state machine ──────────────────────────────────────────── */

static volatile bool _eject_requested = false;
static volatile bool _media_present = true;

static void _emit_to_fpga(const uint8_t *data, size_t len, void *user) {
    (void)user;
    fpga_ctrl_stream(data, len);
}

static void _finalize_transfer(void) {
    fpga_ctrl_end_program();
    _state = MSC_IDLE;
    _next_expected_lba = DATA_REGION_START_LBA;
}

void msc_disk_task(void) {
    if (_state != MSC_PROGRAMMING) return;
    if (_eject_requested ||
        absolute_time_diff_us(_last_activity, get_absolute_time())
            > (int64_t)IDLE_FINALIZE_MS * 1000) {
        _eject_requested = false;
        _finalize_transfer();
    }
}

void msc_disk_eject(void) {
    _media_present = false;
}

void msc_disk_rearm(void) {
    _state = MSC_IDLE;
    _eject_requested = false;
    _next_expected_lba = DATA_REGION_START_LBA;
    hex_parser_init(&_hex_ctx);
    _build_fat(meta[1]);      /* reset cluster 2 back to allocated/EOC */
    _build_root_dir(meta[13]); /* FIRMWARE.HEX back to an empty 0-byte file */
    _media_present = true;
}

/* ── TinyUSB MSC callbacks ─────────────────────────────────────────────── */

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor_id[8], uint8_t product_id[16],
                        uint8_t product_rev[4]) {
    (void)lun;
    memcpy(vendor_id, "Forgix  ", 8);
    memcpy(product_id, "T8 FPGA Loader  ", 16);
    memcpy(product_rev, "1.0 ", 4);
}

bool tud_msc_test_unit_ready_cb(uint8_t lun) {
    if (!_media_present) {
        /* SCSI: NOT READY / MEDIUM NOT PRESENT — makes the host treat this
         * exactly like an empty card-reader slot and unmount the volume,
         * without any USB-level disconnect (which would also drop CDC). */
        tud_msc_set_sense(lun, SCSI_SENSE_NOT_READY, 0x3A, 0x00);
        return false;
    }
    return true;
}

void tud_msc_capacity_cb(uint8_t lun, uint32_t *block_count, uint16_t *block_size) {
    (void)lun;
    *block_count = _media_present ? TOTAL_SECTORS : 0;
    *block_size = DISK_BLOCK_SIZE;
}

bool tud_msc_start_stop_cb(uint8_t lun, uint8_t power_condition, bool start, bool load_eject) {
    (void)lun; (void)power_condition; (void)start;
    /* Do NOT finalize here directly: this is a TinyUSB class callback
     * context, and fpga_ctrl_end_program() pumps tud_task() while polling
     * DONE, which is unsafe/unsupported re-entrantly. Just flag it; the
     * main loop's msc_disk_task() picks it up on the next iteration. */
    if (load_eject && _state == MSC_PROGRAMMING) {
        _eject_requested = true;
    }
    return true;
}

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset,
                          void *buffer, uint32_t bufsize) {
    (void)lun;
    if (lba < META_SECTOR_COUNT) {
        const uint8_t *src = meta[lba];
        uint32_t avail = (offset < DISK_BLOCK_SIZE) ? (DISK_BLOCK_SIZE - offset) : 0;
        uint32_t n = bufsize < avail ? bufsize : avail;
        if (n > 0) memcpy(buffer, src + offset, n);
        if (n < bufsize) memset((uint8_t *)buffer + n, 0, bufsize - n);
    } else {
        memset(buffer, 0, bufsize); /* data region: write-only, no readback */
    }
    return (int32_t)bufsize;
}

/* Required by TinyUSB's MSC class driver even when unused: handles any SCSI
 * command not covered by the read10/write10/inquiry/capacity callbacks
 * above (e.g. MODE SENSE, PREVENT/ALLOW MEDIUM REMOVAL). None are needed
 * for this write-mostly virtual disk, so just report "illegal request". */
int32_t tud_msc_scsi_cb(uint8_t lun, const uint8_t scsi_cmd[16], void *buffer, uint16_t bufsize) {
    (void)lun; (void)scsi_cmd; (void)buffer; (void)bufsize;
    tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00);
    return -1;
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset,
                           uint8_t *buffer, uint32_t bufsize) {
    (void)lun;

    if (lba < META_SECTOR_COUNT) {
        uint32_t avail = (offset < DISK_BLOCK_SIZE) ? (DISK_BLOCK_SIZE - offset) : 0;
        uint32_t n = bufsize < avail ? bufsize : avail;
        if (n > 0) memcpy(meta[lba] + offset, buffer, n);
        return (int32_t)bufsize;
    }

    /* Data region. Any write here while idle starts a new programming
     * session, using that write's LBA as the starting point — do NOT
     * assume the OS always (re)uses cluster 2 / LBA 14: on overwrite it
     * may free the old cluster first and allocate a different one, so
     * requiring an exact match on DATA_REGION_START_LBA would silently
     * miss the whole transfer (metadata still updates fine, but nothing
     * ever reaches the parser/SPI — this was an actual bug found during
     * bring-up). */
    if (lba >= DATA_REGION_START_LBA && _state != MSC_PROGRAMMING) {
        fpga_ctrl_begin_program(FPGA_CTRL_DEFAULT_SPI_HZ);
        hex_parser_init(&_hex_ctx);
        _state = MSC_PROGRAMMING;
        _next_expected_lba = lba;
    }

    if (_state == MSC_PROGRAMMING) {
        if (lba == _next_expected_lba) {
            hex_parser_feed(&_hex_ctx, buffer, bufsize, _emit_to_fpga, NULL);
            _next_expected_lba += (bufsize + DISK_BLOCK_SIZE - 1) / DISK_BLOCK_SIZE;
            _last_activity = get_absolute_time();
        }
        /* Out-of-order/duplicate LBA (e.g. a verification re-read/write, or
         * metadata flush landing inside the data range) is dropped rather
         * than fed to the parser — see file header caveat. */
    }

    return (int32_t)bufsize;
}
