#include "usb_descriptors.h"
#include "tusb.h"

#include "esp_log.h"
#include <stdio.h>
#include <stdarg.h>

// Types are declared in usb_descriptors.h (avoid duplicate typedefs here)

// USB https://eater.net/downloads/usb_20.pdf
// NCM: https://www.usb.org/document-library/cdc-subclass-specification-ethernet-emulation-model-devices-10
// Audio: https://www.usb.org/sites/default/files/audio10.pdf

// Strings
const char* string_desc_arr[] = {
    (const char[]){ 0x09, 0x08 }, // LangID: English (United Kingdom)
    "baudpunk",
    "baudpunk USB Audio + CDC-NCM",
    "123456",
    "CDC-NCM Interface",
    "Audio Speaker",
    "Audio Microphone"
};

// Device Descriptor
const usb_device_descriptor_ref_t ref_device_desc = {
    .bLength = 18, // Size of this descriptor in bytes
    .bDescriptorType = 0x01, // Constant DEVICE Descriptor Type
    .bcdUSB = 0x0200, // USB Specification Release Number in Binary-Coded Decimal (i.e., 2.10 is 210H). This field identifies the release of the USB Specification with which the device and its descriptors are compliant.
    .bDeviceClass = 0x00, // If this field is reset to zero, each interface within a configuration specifies its own class information and the various interfaces operate independently.
    .bDeviceSubClass = 0x00, // If the bDeviceClass field is reset to zero, this field must also be reset to zero.
    .bDeviceProtocol = 0x01, 
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x303A, // https://docs.espressif.com/projects/esp-iot-solution/en/latest/usb/usb_overview/usb_vid_pid.html  "If your product operates in USB Device mode, and you plan to use Espressif’s VID (0x303A) and develop a USB standard device based on the TinyUSB protocol stack, you do not need to apply for a PID. You can use the default PID provided by TinyUSB."
    .idProduct = 0x8189, // ESP32S3_DEV 
    .bcdDevice = 0x0100,
    .iManufacturer = 0x01, // string index for manufacturer product name "baudpunk"
    .iProduct = 0x02, // string index for product "baudpunk USB Audio + CDC-NCM"
    .iSerialNumber = 0x03, // string index for serial number "123456"
    .bNumConfigurations = 0x03 // Number of configurations 
};

// Combined Configuration Descriptors Array
static const usb_configuration_descriptor_ref_t usb_config_descs[] = {
    {
        .bLength = 9,
        .bDescriptorType = 0x02,
        .wTotalLength = 0x00,
        .bNumInterfaces = 0x02,
        .bConfigurationValue = 0x01,
        .iConfiguration = 0x04, // "CDC-NCM Interface"
        .bmAttributes = 0x80,
        .bMaxPower = 0xFA
    },
    {
        .bLength = 9,
        .bDescriptorType = 0x02,
        .wTotalLength = 0x00,
        .bNumInterfaces = 0x02,
        .bConfigurationValue = 0x03,
        .iConfiguration = 0x06, // "Audio Speaker"
        .bmAttributes = 0x80,
        .bMaxPower = 0xFA
    },
    {
        .bLength = 9,
        .bDescriptorType = 0x02,
        .wTotalLength = 0x00,
        .bNumInterfaces = 0x02,
        .bConfigurationValue = 0x02,
        .iConfiguration = 0x05, // "Audio Microphone"
        .bmAttributes = 0x80,
        .bMaxPower = 0xFA
    }
};

// Example endpoint descriptors for each configuration
static const usb_endpoint_descriptor_ref_t ncm_endpoints[] = {
    { .bLength = 7, .bDescriptorType = 0x05, .bEndpointAddress = 0x81, .bmAttributes = 0x02, .wMaxPacketSize = 64, .bInterval = 1 }, // IN endpoint
    { .bLength = 7, .bDescriptorType = 0x05, .bEndpointAddress = 0x01, .bmAttributes = 0x02, .wMaxPacketSize = 64, .bInterval = 1 }  // OUT endpoint
};

static const usb_endpoint_descriptor_ref_t speaker_endpoints[] = {
    { .bLength = 7, .bDescriptorType = 0x05, .bEndpointAddress = 0x82, .bmAttributes = 0x01, .wMaxPacketSize = 192, .bInterval = 1 } // Isochronous IN
};

static const usb_endpoint_descriptor_ref_t mic_endpoints[] = {
    { .bLength = 7, .bDescriptorType = 0x05, .bEndpointAddress = 0x03, .bmAttributes = 0x01, .wMaxPacketSize = 192, .bInterval = 1 } // Isochronous OUT
};

// Helper to get number of configurations
#define USB_CONFIG_DESC_COUNT (sizeof(usb_config_descs)/sizeof(usb_config_descs[0]))

// Example: Expose configuration descriptors for TinyUSB device descriptor logic
const usb_configuration_descriptor_ref_t* get_usb_config_desc(uint8_t index) {
    if (index < USB_CONFIG_DESC_COUNT) {
        return &usb_config_descs[index];
    }
    return NULL;
}

// Helper to get endpoint descriptors by configuration index
const usb_endpoint_descriptor_ref_t* get_usb_endpoint_desc(uint8_t config_index, uint8_t* count) {
    switch (config_index) {
        case 0:
            *count = sizeof(ncm_endpoints) / sizeof(ncm_endpoints[0]);
            return ncm_endpoints;
        case 1:
            *count = sizeof(speaker_endpoints) / sizeof(speaker_endpoints[0]);
            return speaker_endpoints;
        case 2:
            *count = sizeof(mic_endpoints) / sizeof(mic_endpoints[0]);
            return mic_endpoints;
        default:
            *count = 0;
            return NULL;
    }
}

// Helper: Convert a configuration descriptor struct to a byte array
void config_desc_struct_to_bytes(const usb_configuration_descriptor_ref_t* cfg, uint8_t* out) {
    out[0] = cfg->bLength;
    out[1] = cfg->bDescriptorType;
    out[2] = (uint8_t)(cfg->wTotalLength & 0xFF);
    out[3] = (uint8_t)((cfg->wTotalLength >> 8) & 0xFF);
    out[4] = cfg->bNumInterfaces;
    out[5] = cfg->bConfigurationValue;
    out[6] = cfg->iConfiguration;
    out[7] = cfg->bmAttributes;
    out[8] = cfg->bMaxPower;
}

// Helper: Convert a device descriptor struct to a byte array
void device_desc_struct_to_bytes(const usb_device_descriptor_ref_t* dev, uint8_t* out) {
    out[0] = dev->bLength;
    out[1] = dev->bDescriptorType;
    out[2] = (uint8_t)(dev->bcdUSB & 0xFF);
    out[3] = (uint8_t)((dev->bcdUSB >> 8) & 0xFF);
    out[4] = dev->bDeviceClass;
    out[5] = dev->bDeviceSubClass;
    out[6] = dev->bDeviceProtocol;
    out[7] = dev->bMaxPacketSize0;
    out[8] = (uint8_t)(dev->idVendor & 0xFF);
    out[9] = (uint8_t)((dev->idVendor >> 8) & 0xFF);
    out[10] = (uint8_t)(dev->idProduct & 0xFF);
    out[11] = (uint8_t)((dev->idProduct >> 8) & 0xFF);
    out[12] = (uint8_t)(dev->bcdDevice & 0xFF);
    out[13] = (uint8_t)((dev->bcdDevice >> 8) & 0xFF);
    out[14] = dev->iManufacturer;
    out[15] = dev->iProduct;
    out[16] = dev->iSerialNumber;
    out[17] = dev->bNumConfigurations;
}

// Helper: Convert an endpoint descriptor struct to a byte array
void endpoint_desc_struct_to_bytes(const usb_endpoint_descriptor_ref_t* ep, uint8_t* out) {
    out[0] = ep->bLength;
    out[1] = ep->bDescriptorType;
    out[2] = ep->bEndpointAddress;
    out[3] = ep->bmAttributes;
    out[4] = (uint8_t)(ep->wMaxPacketSize & 0xFF);
    out[5] = (uint8_t)((ep->wMaxPacketSize >> 8) & 0xFF);
    out[6] = ep->bInterval;
}

// Example usage: dynamically create config descriptor byte array for index
void get_config_desc_bytes(uint8_t index, uint8_t* out) {
    const usb_configuration_descriptor_ref_t* cfg = get_usb_config_desc(index);
    if (cfg) {
        config_desc_struct_to_bytes(cfg, out);
    }
}

// Example usage: dynamically create device descriptor byte array
void get_device_desc_bytes(uint8_t* out) {
    device_desc_struct_to_bytes(&ref_device_desc, out);
}

// Example usage: dynamically create endpoint descriptor byte array for a given endpoint
void get_endpoint_desc_bytes(const usb_endpoint_descriptor_ref_t* ep, uint8_t* out) {
    endpoint_desc_struct_to_bytes(ep, out);
}

static const char *TAG_USB_DESC = "usb_desc";

// --- TinyUSB Descriptor Callbacks ---

// Device descriptor callback
uint8_t const* tud_descriptor_device_cb(void) {
    ESP_LOGI(TAG_USB_DESC, "tud_descriptor_device_cb called");
    return (uint8_t const*)&ref_device_desc;
}

// Configuration descriptor callback
uint8_t const* tud_descriptor_configuration_cb(uint8_t index) {
    ESP_LOGI(TAG_USB_DESC, "tud_descriptor_configuration_cb called (index=%u)", index);
    const usb_configuration_descriptor_ref_t* cfg = get_usb_config_desc(index);
    if (cfg == NULL) {
        ESP_LOGE(TAG_USB_DESC, "No configuration descriptor for index %u", index);
        return NULL;
    }
    // Build and return a minimal, static CDC-only configuration descriptor blob.
    // This is a pragmatic fallback so hosts (eg. Windows) can complete enumeration.
    // We create a small full-speed configuration descriptor that exposes a single
    // CDC ACM port (notification + data IN/OUT). This keeps the device simple while
    // allowing the TinyUSB stack to be "ready" on the host side.

    // Local interface enum for the CDC-only configuration
    enum {
      ITF_NUM_CDC_LOCAL = 0,
      ITF_NUM_CDC_DATA,
      ITF_NUM_TOTAL_LOCAL
    };

    // Total length for this configuration (config + CDC descriptors)
#ifndef CONFIG_TOTAL_LEN_CDC_ONLY
#define CONFIG_TOTAL_LEN_CDC_ONLY (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)
#endif

    static uint8_t desc_fs_configuration[] = {
        // Config number, interface count, string index, total length, attribute, power in mA
        TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL_LOCAL, 0, CONFIG_TOTAL_LEN_CDC_ONLY, 0x00, 100),

        // CDC descriptor: (itf_comm, itf_data, ep_notif, ep_notif_size, epout, epin, epsize)
        TUD_CDC_DESCRIPTOR(ITF_NUM_CDC_LOCAL, STRID_CDC, EPNUM_CDC_NOTIF, 8, EPNUM_CDC_OUT, EPNUM_CDC_IN, 64),
    };

    (void) cfg; // keep original accessor usage, but return the static blob for now

    return (uint8_t const*)desc_fs_configuration;
}

// String descriptor callback
uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    ESP_LOGI(TAG_USB_DESC, "tud_descriptor_string_cb called (index=%u, langid=0x%04x)", index, langid);
    static uint16_t desc_str[32];
    uint8_t chr_count;

    if (index == 0) {
        // LangID string (English - United Kingdom)
        desc_str[0] = (0x03 << 8) | 0x04;
        desc_str[1] = 0x0809;
        return desc_str;
    }

    if (index >= (sizeof(string_desc_arr)/sizeof(string_desc_arr[0]))) return NULL;

    const char* str = string_desc_arr[index];
    for (chr_count = 0; chr_count < 31 && str[chr_count]; chr_count++) {
        desc_str[1 + chr_count] = str[chr_count];
    }
    desc_str[0] = (uint16_t)((chr_count + 1) * 2) | (0x03 << 8);
    return desc_str;
}