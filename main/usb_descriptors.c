/* Minimal USB descriptors for TinyUSB CDC device
 * Provides tud_descriptor_device_cb, tud_descriptor_configuration_cb,
 * and tud_descriptor_string_cb required by the TinyUSB core.
 *
 * NOTE: we keep all changes inside application code. This file deliberately
 * uses an explicit packed device descriptor byte array to avoid any
 * potential struct packing mismatch with the vendored tinyusb headers.
 */

#include "tusb.h"
#include <string.h>
#include <stdio.h>

// ---------------------------------------------------------------------------
// Device descriptor (explicit bytes, little-endian as on the wire)
// ---------------------------------------------------------------------------
// USB Device Descriptor is 18 bytes long
static uint8_t const desc_device[] = {
    18,                    // bLength
    TUSB_DESC_DEVICE,      // bDescriptorType
    0x00, 0x02,            // bcdUSB 2.00
    0x00,                  // bDeviceClass (0 = per-interface)
    0x00,                  // bDeviceSubClass
    0x00,                  // bDeviceProtocol
    CFG_TUD_ENDPOINT0_SIZE,// bMaxPacketSize0
    0xFE, 0xCA,            // idVendor 0xCAFE (little endian)
    0x00, 0x40,            // idProduct 0x4000
    0x00, 0x01,            // bcdDevice 1.00
    0x01,                  // iManufacturer
    0x02,                  // iProduct
    0x03,                  // iSerialNumber
    0x01                   // bNumConfigurations
};

uint8_t const* tud_descriptor_device_cb(void)
{
    return desc_device;
}

// ---------------------------------------------------------------------------
// Configuration descriptor (CDC only)
// Keep this identical to common tinyusb examples
// ---------------------------------------------------------------------------
enum {
    ITF_NUM_CDC = 0,
    ITF_NUM_CDC_DATA,
    ITF_NUM_TOTAL
};

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)

uint8_t const desc_configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),
    TUD_CDC_DESCRIPTOR(ITF_NUM_CDC, 4, 0x81, 8, 0x02, 0x82, 64)
};

uint8_t const* tud_descriptor_configuration_cb(uint8_t index)
{
    (void) index;
    return desc_configuration;
}

// ---------------------------------------------------------------------------
// String descriptors
// ---------------------------------------------------------------------------
static char const* string_desc_arr[] = {
    (const char*)0x0409, // 0: supported language (English US)
    "TinyUSB",          // 1: Manufacturer
    "baudpunk CDC",     // 2: Product
    "bp-0001",          // 3: Serial - provide a non-empty string
    "CDC Interface"     // 4: CDC interface string
};

static uint16_t _desc_str[32];

uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void) langid;

    if (index == 0) {
        _desc_str[1] = 0x0409; // English (United States)
        _desc_str[0] = (TUSB_DESC_STRING << 8) | (2*1 + 2);
        return _desc_str;
    }

    if (index >= (sizeof(string_desc_arr)/sizeof(string_desc_arr[0]))) return NULL;

    const char* str = string_desc_arr[index];
    size_t chr_count = strlen(str);
    if (chr_count > (sizeof(_desc_str)/sizeof(_desc_str[0]) - 1)) chr_count = sizeof(_desc_str)/sizeof(_desc_str[0]) - 1;

    for (size_t i = 0; i < chr_count; i++) {
        _desc_str[1 + i] = (uint16_t) str[i];
    }

    _desc_str[0] = (TUSB_DESC_STRING << 8) | (uint16_t)(2*chr_count + 2);
    return _desc_str;
}
