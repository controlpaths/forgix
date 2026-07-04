/*
 * msc_disk.h — virtual FAT12 "drag-and-drop" disk. Drop any file (any
 * name) containing an Efinity bitstream onto it to program the Trion T8.
 *
 * Writes into the file's data region are streamed live (never buffered in
 * full) through hex_parser.c into fpga_ctrl_stream(), the same trick the
 * RP2350's own BOOTSEL UF2 drive uses to accept large files without needing
 * to hold them in RAM. See msc_disk.c for the on-disk layout.
 */

#pragma once

/* One-time state init. Call once at startup, after fpga_ctrl_init(). */
void msc_disk_init(void);

/* Call every main-loop iteration: finalizes a programming session (calls
 * fpga_ctrl_end_program()) after a short idle period with no new writes to
 * the file's data region. */
void msc_disk_task(void);

/* Makes the FORGIX_T8 volume report "medium not present" over SCSI, so it
 * disappears/unmounts on the host without touching the CDC connection (a
 * full USB re-enumeration would drop CDC too). Call once, after a
 * bitstream has been loaded successfully. Persists until the next reset. */
void msc_disk_eject(void);

/* Reverses msc_disk_eject(): the FORGIX_T8 volume reports "medium present"
 * again and reappears on the host, empty and ready to accept a new
 * bitstream (any filename). Called by uart_bridge.c when the magic reset
 * sequence is received over the CDC bridge (see uart_bridge.c). Also
 * resets the write state machine, in case it was ever left mid-transfer. */
void msc_disk_rearm(void);
