#ifndef BAUDPUNK_USB_MODE_H
#define BAUDPUNK_USB_MODE_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    BAUDPUNK_USB_MODE_BASE = 0,
    BAUDPUNK_USB_MODE_AUDIO = 1,
} baudpunk_usb_mode_t;

baudpunk_usb_mode_t baudpunk_usb_mode_get(void);
bool baudpunk_usb_audio_mode_enabled(void);
void baudpunk_usb_mode_set(baudpunk_usb_mode_t mode);

#endif
