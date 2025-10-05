#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "tusb.h"

static const char *TAG = "baudpunk_rewrite";

void app_main(void)
{
    ESP_LOGI(TAG, "Starting baudpunk rewrite example");

    // Minimal TinyUSB device init. You must vendor upstream TinyUSB into
    // components/tinyusb and ensure include paths are configured.
    tusb_init(NULL, NULL);

    while (1) {
        tud_task();
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}
