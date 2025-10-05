/* Minimal TinyUSB CDC ACM echo example for baudpunk
 * - Initializes TinyUSB
 * - Runs tud_task in a background FreeRTOS task
 * - Echoes any received CDC bytes back to the host
 */

#include "sdkconfig.h"
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tusb.h"

static void tinyusb_task(void *arg)
{
    (void) arg;
    while (1) {
        tud_task(); // tinyusb device task
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

// Called when data are available on CDC interface
void tud_cdc_rx_cb(uint8_t itf)
{
    (void) itf;
    // read into local buffer and echo back
    uint8_t buf[64];
    while (tud_cdc_available()) {
        int r = tud_cdc_read(buf, sizeof(buf));
        if (r > 0) {
            // wait until line is ready and write
            tud_cdc_write(buf, r);
            tud_cdc_write_flush();
        }
    }
}

// Initialize TinyUSB stack and start the background task. Call this from your app_main.
void tinyusb_cdc_init(void)
{
    // Initialize TinyUSB stack
    tusb_init();

    // Create a task for tinyusb background processing
    xTaskCreatePinnedToCore(tinyusb_task, "tinyusb_task", 4096, NULL, tskIDLE_PRIORITY + 5, NULL, tskNO_AFFINITY);
}
