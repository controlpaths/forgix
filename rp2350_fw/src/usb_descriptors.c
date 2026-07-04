/*
 * usb_descriptors.c — USB descriptors for the Forgix T8 RP2350 firmware.
 *   Composite device: MSC (FORGIX_T8 drive, FIRMWARE.HEX) + CDC (raw
 *   passthrough serial bridged to the FPGA UART once configured).
 *
 *   The MSC interface itself is always present at the USB descriptor level
 *   (removing it would require a full USB re-enumeration, which would also
 *   drop the CDC connection). Instead, once a bitstream is loaded
 *   successfully, msc_disk.c reports "medium not present" at the SCSI
 *   level (see msc_disk_eject()), which makes the FORGIX_T8 volume
 *   disappear/unmount on the host without disturbing the CDC port.
 */

#include "tusb.h"
#include "pico/unique_id.h"
#include <string.h>

// ── VID / PID ────────────────────────────────────────────────────────────
#define USBD_VID        0x2E8A  // Raspberry Pi
#define USBD_PID        0x1001  // Forgix-T8 (distinct from forge_fpga_loader's 0x000x range)
#define USBD_BCD_DEV    0x0100

// ── Interface numbers ─────────────────────────────────────────────────────
enum {
    ITF_NUM_CDC = 0,
    ITF_NUM_CDC_DATA,
    ITF_NUM_MSC,
    ITF_NUM_TOTAL
};

// ── Endpoint addresses ────────────────────────────────────────────────────
#define EP_CDC_NOTIF    0x81
#define EP_CDC_OUT      0x02
#define EP_CDC_IN       0x82
#define EP_MSC_OUT      0x03
#define EP_MSC_IN       0x83

#define EP_SIZE_FS      64

// ── String indices ────────────────────────────────────────────────────────
enum {
    STR_IDX_LANGID = 0,
    STR_IDX_MANUFACTURER,
    STR_IDX_PRODUCT,
    STR_IDX_SERIAL,
    STR_IDX_CDC_IFACE,
    STR_IDX_MSC_IFACE,
    STR_IDX_COUNT
};

// ── Descriptor lengths ────────────────────────────────────────────────────
#define USBD_DESC_LEN   (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN + TUD_MSC_DESC_LEN)

// ── Device descriptor ─────────────────────────────────────────────────────
static const tusb_desc_device_t desc_device = {
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0200,
    .bDeviceClass       = TUSB_CLASS_MISC,
    .bDeviceSubClass    = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol    = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = USBD_VID,
    .idProduct          = USBD_PID,
    .bcdDevice          = USBD_BCD_DEV,
    .iManufacturer      = STR_IDX_MANUFACTURER,
    .iProduct           = STR_IDX_PRODUCT,
    .iSerialNumber      = STR_IDX_SERIAL,
    .bNumConfigurations = 1,
};

// ── Configuration descriptor ─────────────────────────────────────────────
static const uint8_t desc_configuration[] = {
    TUD_CONFIG_DESCRIPTOR(
        1,              // config number
        ITF_NUM_TOTAL,  // interface count
        0,              // string index
        USBD_DESC_LEN,  // total length
        0x00,           // attributes (bus powered)
        250             // max power (mA)
    ),
    TUD_CDC_DESCRIPTOR(
        ITF_NUM_CDC,
        STR_IDX_CDC_IFACE,
        EP_CDC_NOTIF, 8,
        EP_CDC_OUT, EP_CDC_IN, EP_SIZE_FS
    ),
    TUD_MSC_DESCRIPTOR(
        ITF_NUM_MSC,
        STR_IDX_MSC_IFACE,
        EP_MSC_OUT, EP_MSC_IN, EP_SIZE_FS
    ),
};

// ── String descriptors ────────────────────────────────────────────────────
static char serial_str[PICO_UNIQUE_BOARD_ID_SIZE_BYTES * 2 + 1];

static const char *const string_desc_arr[] = {
    [STR_IDX_MANUFACTURER] = "Adiuvo Engineering",
    [STR_IDX_PRODUCT]      = "Forgix-T8",
    [STR_IDX_SERIAL]       = serial_str,
    [STR_IDX_CDC_IFACE]    = "Forgix-T8 FPGA Serial",
    [STR_IDX_MSC_IFACE]    = "Forgix-T8 Loader",
};

// ── Callbacks ─────────────────────────────────────────────────────────────

const uint8_t *tud_descriptor_device_cb(void) {
    return (const uint8_t *)&desc_device;
}

const uint8_t *tud_descriptor_configuration_cb(uint8_t index) {
    (void)index;
    return desc_configuration;
}

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;

    static uint16_t desc_str[32];

    if (index == STR_IDX_LANGID) {
        desc_str[0] = (TUSB_DESC_STRING << 8) | 4;
        desc_str[1] = 0x0409;   // English (US)
        return desc_str;
    }

    if (index == STR_IDX_SERIAL) {
        pico_get_unique_board_id_string(serial_str, sizeof(serial_str));
    }

    if (index >= STR_IDX_COUNT) return NULL;

    const char *s = string_desc_arr[index];
    size_t len = strlen(s);
    if (len > 31) len = 31;

    desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 + 2 * len));
    for (size_t i = 0; i < len; i++) {
        desc_str[1 + i] = (uint16_t)s[i];
    }

    return desc_str;
}
