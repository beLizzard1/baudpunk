/* Minimal tusb_config.h for vendored upstream TinyUSB
 * Adjust as needed for your project. This file ensures TinyUSB sees
 * a configuration when built as a component.
 */

#ifndef _TUSB_CONFIG_H_
#define _TUSB_CONFIG_H_

#define CFG_TUSB_MCU OPT_MCU_NONE

// Use small heap size defaults; tune as needed
#define CFG_TUSB_OS   OPT_OS_FREERTOS
#define CFG_TUSB_DEBUG 0

// Enable classes you need; start with CDC and Audio as example
#define CFG_TUD_CDC    1
#define CFG_TUD_AUDIO  1

#endif /* _TUSB_CONFIG_H_ */
