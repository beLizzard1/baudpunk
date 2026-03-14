/* TinyUSB device configuration for the baudpunk ESP32-S3 composite gadget. */

#ifndef _TUSB_CONFIG_H_
#define _TUSB_CONFIG_H_

// Target MCU port for TinyUSB (ESP32-S3)
#define CFG_TUSB_MCU OPT_MCU_ESP32S3

// Use FreeRTOS as the OS integration layer
#define CFG_TUSB_OS   OPT_OS_FREERTOS

// Root hub port 0 configuration: device mode, full speed
#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)

// Debug level (0: none, 1: error, 2: warning, 3: info, 4: debug)
// Keep this at 0 for runtime stability on the USB/NCM data path.
#define CFG_TUSB_DEBUG 0

// Enable overall device stack
#define CFG_TUD_ENABLED 1

// Endpoint zero is shared by every configuration.
#define CFG_TUD_ENDPOINT0_SIZE 64

// Active device classes for the current prototype.
#define CFG_TUD_CDC        0
#define CFG_TUD_HID        0
#define CFG_TUD_AUDIO      1
#define CFG_TUD_ECM_RNDIS  0
#define CFG_TUD_NCM        1

// Audio transport for the modem path. Use 8 kHz telephony profile to match
// G.711/u-law SIP call paths commonly used by dial-up gateways.
#define CFG_TUD_AUDIO_FUNC_1_SAMPLE_RATE            8000
#define CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX          1
#define CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_RX          1
#define CFG_TUD_AUDIO_FUNC_1_N_BYTES_PER_SAMPLE_TX  2
#define CFG_TUD_AUDIO_FUNC_1_N_BYTES_PER_SAMPLE_RX  2
#define CFG_TUD_AUDIO_FUNC_1_RESOLUTION_TX          16
#define CFG_TUD_AUDIO_FUNC_1_RESOLUTION_RX          16
#define CFG_TUD_AUDIO_FUNC_1_CTRL_BUF_SZ            64
#define CFG_TUD_AUDIO_ENABLE_EP_IN                  1
#define CFG_TUD_AUDIO_ENABLE_EP_OUT                 1
#define CFG_TUD_AUDIO_ENABLE_FEEDBACK_EP            0
#define CFG_TUD_AUDIO_FUNC_1_DESC_LEN               (TUD_AUDIO_DESC_IAD_LEN + TUD_AUDIO_DESC_STD_AC_LEN + TUD_AUDIO_DESC_CS_AC_LEN + \
                                                     TUD_AUDIO_DESC_CLK_SRC_LEN + TUD_AUDIO_DESC_INPUT_TERM_LEN + \
                                                     TUD_AUDIO_DESC_FEATURE_UNIT_ONE_CHANNEL_LEN + TUD_AUDIO_DESC_OUTPUT_TERM_LEN + \
                                                     TUD_AUDIO_DESC_INPUT_TERM_LEN + TUD_AUDIO_DESC_OUTPUT_TERM_LEN + \
                                                     TUD_AUDIO_DESC_STD_AS_INT_LEN + TUD_AUDIO_DESC_STD_AS_INT_LEN + \
                                                     TUD_AUDIO_DESC_CS_AS_INT_LEN + TUD_AUDIO_DESC_TYPE_I_FORMAT_LEN + \
                                                     TUD_AUDIO_DESC_STD_AS_ISO_EP_LEN + TUD_AUDIO_DESC_CS_AS_ISO_EP_LEN + \
                                                     TUD_AUDIO_DESC_STD_AS_INT_LEN + TUD_AUDIO_DESC_STD_AS_INT_LEN + \
                                                     TUD_AUDIO_DESC_CS_AS_INT_LEN + TUD_AUDIO_DESC_TYPE_I_FORMAT_LEN + \
                                                     TUD_AUDIO_DESC_STD_AS_ISO_EP_LEN + TUD_AUDIO_DESC_CS_AS_ISO_EP_LEN)
#define CFG_TUD_AUDIO_FUNC_1_EP_IN_SZ_MAX           TUD_AUDIO_EP_SIZE(CFG_TUD_AUDIO_FUNC_1_SAMPLE_RATE, CFG_TUD_AUDIO_FUNC_1_N_BYTES_PER_SAMPLE_TX, CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX)
#define CFG_TUD_AUDIO_FUNC_1_EP_OUT_SZ_MAX          TUD_AUDIO_EP_SIZE(CFG_TUD_AUDIO_FUNC_1_SAMPLE_RATE, CFG_TUD_AUDIO_FUNC_1_N_BYTES_PER_SAMPLE_RX, CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_RX)
#define CFG_TUD_AUDIO_FUNC_1_EP_IN_SW_BUF_SZ        (4 * CFG_TUD_AUDIO_FUNC_1_EP_IN_SZ_MAX)
#define CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ       (4 * CFG_TUD_AUDIO_FUNC_1_EP_OUT_SZ_MAX)

// NCM transport tuning. Keep the management link intentionally small and
// conservative while the packet path is still under development.
#define CFG_TUD_NET_MTU                       576
#define CFG_TUD_NCM_IN_NTB_MAX_SIZE           768
#define CFG_TUD_NCM_OUT_NTB_MAX_SIZE          768
#define CFG_TUD_NCM_IN_NTB_N                  1
#define CFG_TUD_NCM_OUT_NTB_N                 1
#define CFG_TUD_NCM_IN_MAX_DATAGRAMS_PER_NTB  1
#define CFG_TUD_NCM_OUT_MAX_DATAGRAMS_PER_NTB 1

// Present the network link as disconnected until firmware policy brings it up.
#define CFG_TUD_NCM_DEFAULT_LINK_UP  0

// Optional: place TinyUSB memory in a specific section (uncomment if needed)
// #define CFG_TUSB_MEM_SECTION __attribute__((section(".tusb_mem")))

#endif /* _TUSB_CONFIG_H_ */
