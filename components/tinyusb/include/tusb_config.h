/* Minimal tusb_config.h for vendored upstream TinyUSB
 * Adjust as needed for your project. This file ensures TinyUSB sees
 * a configuration when built as a component.
 */

#ifndef _TUSB_CONFIG_H_
#define _TUSB_CONFIG_H_

// Target MCU port for TinyUSB (ESP32-S3)
#define CFG_TUSB_MCU OPT_MCU_ESP32S3

// Use FreeRTOS as the OS integration layer
#define CFG_TUSB_OS   OPT_OS_FREERTOS

// Root hub port 0 configuration: device mode, full speed
#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)

// Debug level (0: none, 1: error, 2: warning, 3: info, 4: debug)
#define CFG_TUSB_DEBUG 4

// Enable device class drivers you plan to use. Start with CDC. Disable
// Audio for now to keep the initial test simple; re-enable when the
// audio descriptor and buffer-size macros are configured.
#define CFG_TUD_CDC    1
#define CFG_TUD_AUDIO  0

// Enable overall device stack
#define CFG_TUD_ENABLED 1

// CDC endpoint buffer sizes (tune to your needs)
#define CFG_TUD_CDC_EP_BUFSIZE 64
#define CFG_TUD_CDC_RX_BUFSIZE 64
// TX FIFO buffer size for CDC (used by cdc_device.c)
#define CFG_TUD_CDC_TX_BUFSIZE 64

// Audio defaults (small buffers to start)
#define CFG_TUD_AUDIO_EP_BUFSIZE 192

// Optional: place TinyUSB memory in a specific section (uncomment if needed)
// #define CFG_TUSB_MEM_SECTION __attribute__((section(".tusb_mem")))

#endif /* _TUSB_CONFIG_H_ */
