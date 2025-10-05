#pragma once

/* Provide mapping for ESP_EARLY_LOGI used by vendored TinyUSB sources
 * to ESP_LOGI provided by esp-idf. This header will be forced-included
 * for all compilation units via the project's CMake to avoid modifying
 * upstream sources.
 */

#include "esp_log.h"

#ifndef ESP_EARLY_LOGI
#define ESP_EARLY_LOGI(...) ESP_LOGI(__VA_ARGS__)
#endif
