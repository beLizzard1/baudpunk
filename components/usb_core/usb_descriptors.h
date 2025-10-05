#pragma once

#include "tusb.h"
#include "tusb_config.h"
#include "baudpunk_config.h"
#include <string.h>


// Language ID: English (United Kingdom)
#define USB_LANGID_EN_GB  0x0809

// Endpoint numbers (address | direction)
#define EPNUM_CDC_NOTIF    0x81
#define EPNUM_CDC_IN       0x82
#define EPNUM_CDC_OUT      0x02

#define EPNUM_AUDIO_SPK    0x03
#define EPNUM_AUDIO_MIC    0x83

// Interface numbers
enum {
  ITF_NUM_CDC_NCM_COMM = 0,
  ITF_NUM_CDC_NCM_DATA,
  ITF_NUM_AUDIO_CONTROL,
  ITF_NUM_AUDIO_STREAMING_SPK,
  ITF_NUM_AUDIO_STREAMING_MIC,
  ITF_NUM_TOTAL
};

// String descriptor indexes
enum {
  STRID_LANGID = 0,
  STRID_MANUFACTURER,
  STRID_PRODUCT,
  STRID_SERIAL,
  STRID_CDC,
  STRID_AUDIO_SPK,
  STRID_AUDIO_MIC,
  STRID_MAC_ADDRESS  // Optional, if needed for CDC-NCM
};

// Configuration descriptor total length (update manually if changed)
#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + \
                          TUD_CDC_NCM_DESC_LEN + \
                          TUD_AUDIO_HEADSET_STEREO_DESC_LEN + \
                          101) // Estimated size of TUD_AUDIO_MIC_DESCRIPTOR

// Remove macro-based device/config descriptors, use your custom structs instead

// Device descriptor (custom struct, not TinyUSB macro)
typedef struct {
    uint8_t  bLength;
    uint8_t  bDescriptorType;
    uint16_t bcdUSB;
    uint8_t  bDeviceClass;
    uint8_t  bDeviceSubClass;
    uint8_t  bDeviceProtocol;
    uint8_t  bMaxPacketSize0;
    uint16_t idVendor;
    uint16_t idProduct;
    uint16_t bcdDevice;
    uint8_t  iManufacturer;
    uint8_t  iProduct;
    uint8_t  iSerialNumber;
    uint8_t  bNumConfigurations;
} usb_device_descriptor_ref_t;

// Configuration descriptor (custom struct)
typedef struct {
    uint8_t  bLength;
    uint8_t  bDescriptorType;
    uint16_t wTotalLength;
    uint8_t  bNumInterfaces;
    uint8_t  bConfigurationValue;
    uint8_t  iConfiguration;
    uint8_t  bmAttributes;
    uint8_t  bMaxPower;
} usb_configuration_descriptor_ref_t;

// Endpoint descriptor (custom struct)
typedef struct {
    uint8_t  bLength;
    uint8_t  bDescriptorType;
    uint8_t  bEndpointAddress;
    uint8_t  bmAttributes;
    uint16_t wMaxPacketSize;
    uint8_t  bInterval;
} usb_endpoint_descriptor_ref_t;

// String descriptors
extern const char* string_desc_arr[];

// Expose your descriptors and accessors
extern const usb_device_descriptor_ref_t ref_device_desc;
const usb_configuration_descriptor_ref_t* get_usb_config_desc(uint8_t index);
const usb_endpoint_descriptor_ref_t* get_usb_endpoint_desc(uint8_t config_index, uint8_t* count);

// Descriptor callbacks for TinyUSB
uint8_t const* tud_descriptor_device_cb(void);
uint8_t const* tud_descriptor_configuration_cb(uint8_t index);
uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t langid);