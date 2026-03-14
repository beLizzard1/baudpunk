#include "tusb.h"

#include <string.h>

#include "baudpunk_usb_mode.h"
#include "esp_attr.h"
#include "esp_log.h"

static const char *TAG = "baudpunk_desc";

enum {
    UAC2_ENTITY_CLOCK               = 0x04,
    UAC2_ENTITY_SPK_INPUT_TERMINAL  = 0x01,
    UAC2_ENTITY_SPK_FEATURE_UNIT    = 0x02,
    UAC2_ENTITY_SPK_OUTPUT_TERMINAL = 0x03,
    UAC2_ENTITY_MIC_INPUT_TERMINAL  = 0x11,
    UAC2_ENTITY_MIC_OUTPUT_TERMINAL = 0x13,
};

enum {
    ITF_NUM_NET_CONTROL = 0,
    ITF_NUM_NET_DATA,
    ITF_NUM_AUDIO_CONTROL,
    ITF_NUM_AUDIO_STREAMING_SPK,
    ITF_NUM_AUDIO_STREAMING_MIC,
    ITF_NUM_TOTAL
};

enum {
    STRID_LANGID = 0,
    STRID_MANUFACTURER,
    STRID_PRODUCT,
    STRID_SERIAL,
    STRID_INTERFACE,
    STRID_MAC,
    STRID_AUDIO,
};

enum {
    EPNUM_NET_NOTIF = 0x81,
    EPNUM_NET_OUT   = 0x02,
    EPNUM_NET_IN    = 0x82,
    EPNUM_AUDIO_OUT = 0x04,
    EPNUM_AUDIO_IN  = 0x84,
};

#define USB_PID_BASE  0x4024
#define USB_PID_AUDIO 0x4034
#define BAUDPUNK_AUDIO_HEADSET_MONO_DESC_LEN (TUD_AUDIO_DESC_IAD_LEN + TUD_AUDIO_DESC_STD_AC_LEN + TUD_AUDIO_DESC_CS_AC_LEN + \
                                              TUD_AUDIO_DESC_CLK_SRC_LEN + TUD_AUDIO_DESC_INPUT_TERM_LEN + \
                                              TUD_AUDIO_DESC_FEATURE_UNIT_ONE_CHANNEL_LEN + TUD_AUDIO_DESC_OUTPUT_TERM_LEN + \
                                              TUD_AUDIO_DESC_INPUT_TERM_LEN + TUD_AUDIO_DESC_OUTPUT_TERM_LEN + \
                                              TUD_AUDIO_DESC_STD_AS_INT_LEN + TUD_AUDIO_DESC_STD_AS_INT_LEN + \
                                              TUD_AUDIO_DESC_CS_AS_INT_LEN + TUD_AUDIO_DESC_TYPE_I_FORMAT_LEN + \
                                              TUD_AUDIO_DESC_STD_AS_ISO_EP_LEN + TUD_AUDIO_DESC_CS_AS_ISO_EP_LEN + \
                                              TUD_AUDIO_DESC_STD_AS_INT_LEN + TUD_AUDIO_DESC_STD_AS_INT_LEN + \
                                              TUD_AUDIO_DESC_CS_AS_INT_LEN + TUD_AUDIO_DESC_TYPE_I_FORMAT_LEN + \
                                              TUD_AUDIO_DESC_STD_AS_ISO_EP_LEN + TUD_AUDIO_DESC_CS_AS_ISO_EP_LEN)
#define BAUDPUNK_AUDIO_HEADSET_MONO_DESCRIPTOR(_stridx, _epout, _epin) \
    TUD_AUDIO_DESC_IAD(ITF_NUM_AUDIO_CONTROL, 3, 0), \
    TUD_AUDIO_DESC_STD_AC(ITF_NUM_AUDIO_CONTROL, 0x00, _stridx), \
    TUD_AUDIO_DESC_CS_AC(0x0200, AUDIO_FUNC_HEADSET, TUD_AUDIO_DESC_CLK_SRC_LEN + TUD_AUDIO_DESC_INPUT_TERM_LEN + TUD_AUDIO_DESC_FEATURE_UNIT_ONE_CHANNEL_LEN + \
                         TUD_AUDIO_DESC_OUTPUT_TERM_LEN + TUD_AUDIO_DESC_INPUT_TERM_LEN + TUD_AUDIO_DESC_OUTPUT_TERM_LEN, AUDIO_CS_AS_INTERFACE_CTRL_LATENCY_POS), \
    TUD_AUDIO_DESC_CLK_SRC(UAC2_ENTITY_CLOCK, AUDIO_CLOCK_SOURCE_ATT_INT_FIX_CLK, (AUDIO_CTRL_R << AUDIO_CLOCK_SOURCE_CTRL_CLK_FRQ_POS), 0x00, 0x00), \
    TUD_AUDIO_DESC_INPUT_TERM(UAC2_ENTITY_SPK_INPUT_TERMINAL, AUDIO_TERM_TYPE_USB_STREAMING, 0x00, UAC2_ENTITY_CLOCK, CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_RX, \
                              AUDIO_CHANNEL_CONFIG_NON_PREDEFINED, 0x00, 0, 0x00), \
    TUD_AUDIO_DESC_FEATURE_UNIT_ONE_CHANNEL(UAC2_ENTITY_SPK_FEATURE_UNIT, UAC2_ENTITY_SPK_INPUT_TERMINAL, \
                                            (AUDIO_CTRL_RW << AUDIO_FEATURE_UNIT_CTRL_MUTE_POS) | (AUDIO_CTRL_RW << AUDIO_FEATURE_UNIT_CTRL_VOLUME_POS), \
                                            (AUDIO_CTRL_RW << AUDIO_FEATURE_UNIT_CTRL_MUTE_POS) | (AUDIO_CTRL_RW << AUDIO_FEATURE_UNIT_CTRL_VOLUME_POS), 0x00), \
    TUD_AUDIO_DESC_OUTPUT_TERM(UAC2_ENTITY_SPK_OUTPUT_TERMINAL, AUDIO_TERM_TYPE_OUT_HEADPHONES, 0x00, UAC2_ENTITY_SPK_FEATURE_UNIT, UAC2_ENTITY_CLOCK, 0x0000, 0x00), \
    TUD_AUDIO_DESC_INPUT_TERM(UAC2_ENTITY_MIC_INPUT_TERMINAL, AUDIO_TERM_TYPE_IN_GENERIC_MIC, 0x00, UAC2_ENTITY_CLOCK, CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX, \
                              AUDIO_CHANNEL_CONFIG_NON_PREDEFINED, 0x00, 0, 0x00), \
    TUD_AUDIO_DESC_OUTPUT_TERM(UAC2_ENTITY_MIC_OUTPUT_TERMINAL, AUDIO_TERM_TYPE_USB_STREAMING, 0x00, UAC2_ENTITY_MIC_INPUT_TERMINAL, UAC2_ENTITY_CLOCK, 0x0000, 0x00), \
    TUD_AUDIO_DESC_STD_AS_INT(ITF_NUM_AUDIO_STREAMING_SPK, 0x00, 0x00, 0x00), \
    TUD_AUDIO_DESC_STD_AS_INT(ITF_NUM_AUDIO_STREAMING_SPK, 0x01, 0x01, 0x00), \
    TUD_AUDIO_DESC_CS_AS_INT(UAC2_ENTITY_SPK_INPUT_TERMINAL, AUDIO_CTRL_NONE, AUDIO_FORMAT_TYPE_I, AUDIO_DATA_FORMAT_TYPE_I_PCM, CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_RX, \
                             AUDIO_CHANNEL_CONFIG_NON_PREDEFINED, 0x00), \
    TUD_AUDIO_DESC_TYPE_I_FORMAT(CFG_TUD_AUDIO_FUNC_1_N_BYTES_PER_SAMPLE_RX, CFG_TUD_AUDIO_FUNC_1_RESOLUTION_RX), \
    TUD_AUDIO_DESC_STD_AS_ISO_EP(_epout, (uint8_t) (TUSB_XFER_ISOCHRONOUS | TUSB_ISO_EP_ATT_ADAPTIVE | TUSB_ISO_EP_ATT_DATA), CFG_TUD_AUDIO_FUNC_1_EP_OUT_SZ_MAX, 0x01), \
    TUD_AUDIO_DESC_CS_AS_ISO_EP(AUDIO_CS_AS_ISO_DATA_EP_ATT_NON_MAX_PACKETS_OK, AUDIO_CTRL_NONE, AUDIO_CS_AS_ISO_DATA_EP_LOCK_DELAY_UNIT_MILLISEC, 0x0001), \
    TUD_AUDIO_DESC_STD_AS_INT(ITF_NUM_AUDIO_STREAMING_MIC, 0x00, 0x00, 0x00), \
    TUD_AUDIO_DESC_STD_AS_INT(ITF_NUM_AUDIO_STREAMING_MIC, 0x01, 0x01, 0x00), \
    TUD_AUDIO_DESC_CS_AS_INT(UAC2_ENTITY_MIC_OUTPUT_TERMINAL, AUDIO_CTRL_NONE, AUDIO_FORMAT_TYPE_I, AUDIO_DATA_FORMAT_TYPE_I_PCM, CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX, \
                             AUDIO_CHANNEL_CONFIG_NON_PREDEFINED, 0x00), \
    TUD_AUDIO_DESC_TYPE_I_FORMAT(CFG_TUD_AUDIO_FUNC_1_N_BYTES_PER_SAMPLE_TX, CFG_TUD_AUDIO_FUNC_1_RESOLUTION_TX), \
    TUD_AUDIO_DESC_STD_AS_ISO_EP(_epin, (uint8_t) (TUSB_XFER_ISOCHRONOUS | TUSB_ISO_EP_ATT_ASYNCHRONOUS | TUSB_ISO_EP_ATT_DATA), CFG_TUD_AUDIO_FUNC_1_EP_IN_SZ_MAX, 0x01), \
    TUD_AUDIO_DESC_CS_AS_ISO_EP(AUDIO_CS_AS_ISO_DATA_EP_ATT_NON_MAX_PACKETS_OK, AUDIO_CTRL_NONE, AUDIO_CS_AS_ISO_DATA_EP_LOCK_DELAY_UNIT_UNDEFINED, 0x0000)

#define ITF_NUM_BASE_TOTAL  ITF_NUM_AUDIO_CONTROL
#define CONFIG_TOTAL_LEN_BASE  (TUD_CONFIG_DESC_LEN + TUD_CDC_NCM_DESC_LEN)
#define CONFIG_TOTAL_LEN_AUDIO (CONFIG_TOTAL_LEN_BASE + BAUDPUNK_AUDIO_HEADSET_MONO_DESC_LEN)
#define BOS_TOTAL_LEN (TUD_BOS_DESC_LEN + TUD_BOS_MICROSOFT_OS_DESC_LEN)
#define MS_OS_20_DESC_LEN 0xB2

RTC_DATA_ATTR static uint32_t s_usb_mode = BAUDPUNK_USB_MODE_BASE;

baudpunk_usb_mode_t baudpunk_usb_mode_get(void)
{
    if (s_usb_mode > BAUDPUNK_USB_MODE_AUDIO) {
        s_usb_mode = BAUDPUNK_USB_MODE_BASE;
    }

    return (baudpunk_usb_mode_t) s_usb_mode;
}

bool baudpunk_usb_audio_mode_enabled(void)
{
    return baudpunk_usb_mode_get() == BAUDPUNK_USB_MODE_AUDIO;
}

void baudpunk_usb_mode_set(baudpunk_usb_mode_t mode)
{
    s_usb_mode = (mode == BAUDPUNK_USB_MODE_AUDIO) ? BAUDPUNK_USB_MODE_AUDIO : BAUDPUNK_USB_MODE_BASE;
}

static tusb_desc_device_t const desc_device_base = {
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0201,
    .bDeviceClass       = TUSB_CLASS_MISC,
    .bDeviceSubClass    = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol    = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = 0xCafe,
    .idProduct          = USB_PID_BASE,
    .bcdDevice          = 0x0100,
    .iManufacturer      = STRID_MANUFACTURER,
    .iProduct           = STRID_PRODUCT,
    .iSerialNumber      = STRID_SERIAL,
    .bNumConfigurations = 0x01
};

static tusb_desc_device_t const desc_device_audio = {
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0201,
    .bDeviceClass       = TUSB_CLASS_MISC,
    .bDeviceSubClass    = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol    = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = 0xCafe,
    .idProduct          = USB_PID_AUDIO,
    .bcdDevice          = 0x0100,
    .iManufacturer      = STRID_MANUFACTURER,
    .iProduct           = STRID_PRODUCT,
    .iSerialNumber      = STRID_SERIAL,
    .bNumConfigurations = 0x01
};

uint8_t const *tud_descriptor_device_cb(void)
{
    bool const audio_mode = baudpunk_usb_audio_mode_enabled();
    ESP_LOGI(TAG, "device descriptor requested mode=%s", audio_mode ? "audio" : "base");
    return (uint8_t const *) (audio_mode ? &desc_device_audio : &desc_device_base);
}

static uint8_t const desc_configuration_base[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_BASE_TOTAL, 0, CONFIG_TOTAL_LEN_BASE, 0x80, 100),
    TUD_CDC_NCM_DESCRIPTOR(
        ITF_NUM_NET_CONTROL,
        STRID_INTERFACE,
        STRID_MAC,
        EPNUM_NET_NOTIF,
        64,
        EPNUM_NET_OUT,
        EPNUM_NET_IN,
        CFG_TUD_NET_ENDPOINT_SIZE,
        CFG_TUD_NET_MTU
    )
};

static uint8_t const desc_configuration_audio[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN_AUDIO, 0x80, 100),
    TUD_CDC_NCM_DESCRIPTOR(
        ITF_NUM_NET_CONTROL,
        STRID_INTERFACE,
        STRID_MAC,
        EPNUM_NET_NOTIF,
        64,
        EPNUM_NET_OUT,
        EPNUM_NET_IN,
        CFG_TUD_NET_ENDPOINT_SIZE,
        CFG_TUD_NET_MTU
    ),
    BAUDPUNK_AUDIO_HEADSET_MONO_DESCRIPTOR(STRID_AUDIO, EPNUM_AUDIO_OUT, EPNUM_AUDIO_IN)
};

uint8_t const *tud_descriptor_configuration_cb(uint8_t index)
{
    bool const audio_mode = baudpunk_usb_audio_mode_enabled();

    ESP_LOGI(TAG, "configuration descriptor requested: index=%u mode=%s", index, audio_mode ? "audio" : "base");
    if (index != 0) {
        return NULL;
    }

    return audio_mode ? desc_configuration_audio : desc_configuration_base;
}

uint8_t const desc_bos[] = {
    TUD_BOS_DESCRIPTOR(BOS_TOTAL_LEN, 1),
    TUD_BOS_MS_OS_20_DESCRIPTOR(MS_OS_20_DESC_LEN, 1)
};

uint8_t const *tud_descriptor_bos_cb(void)
{
    ESP_LOGI(TAG, "BOS descriptor requested");
    return desc_bos;
}

uint8_t const desc_ms_os_20[] = {
    U16_TO_U8S_LE(0x000A), U16_TO_U8S_LE(MS_OS_20_SET_HEADER_DESCRIPTOR), U32_TO_U8S_LE(0x06030000), U16_TO_U8S_LE(MS_OS_20_DESC_LEN),
    U16_TO_U8S_LE(0x0008), U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_CONFIGURATION), 0, 0, U16_TO_U8S_LE(MS_OS_20_DESC_LEN - 0x0A),
    U16_TO_U8S_LE(0x0008), U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_FUNCTION), ITF_NUM_NET_CONTROL, 0, U16_TO_U8S_LE(MS_OS_20_DESC_LEN - 0x0A - 0x08),
    U16_TO_U8S_LE(0x0014), U16_TO_U8S_LE(MS_OS_20_FEATURE_COMPATBLE_ID), 'W', 'I', 'N', 'N', 'C', 'M', 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    U16_TO_U8S_LE(MS_OS_20_DESC_LEN - 0x0A - 0x08 - 0x08 - 0x14), U16_TO_U8S_LE(MS_OS_20_FEATURE_REG_PROPERTY),
    U16_TO_U8S_LE(0x0007), U16_TO_U8S_LE(0x002A),
    'D', 0x00, 'e', 0x00, 'v', 0x00, 'i', 0x00, 'c', 0x00, 'e', 0x00, 'I', 0x00, 'n', 0x00, 't', 0x00, 'e', 0x00,
    'r', 0x00, 'f', 0x00, 'a', 0x00, 'c', 0x00, 'e', 0x00, 'G', 0x00, 'U', 0x00, 'I', 0x00, 'D', 0x00, 's', 0x00, 0x00, 0x00,
    U16_TO_U8S_LE(0x0050),
    '{', 0x00, '1', 0x00, '2', 0x00, '3', 0x00, '4', 0x00, '5', 0x00, '6', 0x00, '7', 0x00, '8', 0x00, '-', 0x00,
    '0', 0x00, 'D', 0x00, '0', 0x00, '8', 0x00, '-', 0x00, '4', 0x00, '3', 0x00, 'F', 0x00, 'D', 0x00, '-', 0x00,
    '8', 0x00, 'B', 0x00, '3', 0x00, 'E', 0x00, '-', 0x00, '1', 0x00, '2', 0x00, '7', 0x00, 'C', 0x00, 'A', 0x00,
    '8', 0x00, 'A', 0x00, 'F', 0x00, 'F', 0x00, 'F', 0x00, '9', 0x00, 'D', 0x00, '}', 0x00, 0x00, 0x00, 0x00, 0x00
};

TU_VERIFY_STATIC(sizeof(desc_ms_os_20) == MS_OS_20_DESC_LEN, "MS OS 2.0 descriptor size mismatch");

bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request)
{
    if (stage != CONTROL_STAGE_SETUP) {
        return true;
    }

    if (request->bmRequestType_bit.type == TUSB_REQ_TYPE_VENDOR &&
        request->bRequest == 1 &&
        request->wIndex == 7) {
        uint16_t total_len = 0;

        memcpy(&total_len, desc_ms_os_20 + 8, sizeof(total_len));
        ESP_LOGI(TAG, "Microsoft OS 2.0 descriptor requested");
        return tud_control_xfer(rhport, request, (void *) (uintptr_t) desc_ms_os_20, total_len);
    }

    ESP_LOGW(TAG, "unsupported vendor control request bReq=0x%02x wIndex=0x%04x", request->bRequest, request->wIndex);
    return false;
}

extern uint8_t tud_network_mac_address[6];

static uint16_t s_desc_str[32];

static char const *descriptor_string_for_index(uint8_t index)
{
    switch (index) {
    case STRID_MANUFACTURER:
        return "baudpunk";
    case STRID_PRODUCT:
        return baudpunk_usb_audio_mode_enabled() ? "baudpunk NCM+Audio probe" : "baudpunk NCM probe";
    case STRID_SERIAL:
        return "bp-0001";
    case STRID_INTERFACE:
        return "baudpunk Network";
    case STRID_AUDIO:
        return "baudpunk Audio";
    default:
        return NULL;
    }
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    size_t chr_count = 0;

    ESP_LOGI(TAG, "string descriptor requested: index=%u langid=0x%04x", index, langid);

    if (index == STRID_LANGID) {
        s_desc_str[1] = 0x0409;
        s_desc_str[0] = (TUSB_DESC_STRING << 8) | 4;
        return s_desc_str;
    }

    if (index == STRID_MAC) {
        for (size_t i = 0; i < sizeof(tud_network_mac_address); i++) {
            s_desc_str[1 + chr_count++] = "0123456789ABCDEF"[(tud_network_mac_address[i] >> 4) & 0x0F];
            s_desc_str[1 + chr_count++] = "0123456789ABCDEF"[tud_network_mac_address[i] & 0x0F];
        }

        s_desc_str[0] = (TUSB_DESC_STRING << 8) | (uint16_t) (2 * chr_count + 2);
        return s_desc_str;
    }

    char const *str = descriptor_string_for_index(index);

    if (str == NULL) {
        return NULL;
    }

    chr_count = strlen(str);
    if (chr_count > TU_ARRAY_SIZE(s_desc_str) - 1) {
        chr_count = TU_ARRAY_SIZE(s_desc_str) - 1;
    }

    for (size_t i = 0; i < chr_count; i++) {
        s_desc_str[1 + i] = (uint8_t) str[i];
    }

    s_desc_str[0] = (TUSB_DESC_STRING << 8) | (uint16_t) (2 * chr_count + 2);
    return s_desc_str;
}
