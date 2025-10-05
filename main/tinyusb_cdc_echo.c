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
#include "esp_log.h"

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
            ESP_LOGI("tinyusb", "CDC RX %d bytes", r);
            // echo back to host
            tud_cdc_write(buf, r);
            tud_cdc_write_flush();
        }
    }
}

// Called when host sets DTR/RTS - indicates the serial port open/close
void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts)
{
    (void) itf;
    if (dtr) {
        ESP_LOGI("tinyusb", "CDC host opened port (DTR=1)");
    } else {
        ESP_LOGI("tinyusb", "CDC host closed port (DTR=0)");
    }
}

// Count mounts/unmounts from the device perspective (host connects/disconnects)
static int s_mount_count = 0;
static int s_unmount_count = 0;

// Called when USB host has mounted/configured the device (connected)
void tud_mount_cb(void)
{
    s_mount_count++;
    ESP_LOGI("tinyusb", "tud_mount_cb: host mounted (count=%d)", s_mount_count);

    // If CDC is connected, notify the host over the serial interface as well.
    if (tud_cdc_connected()) {
        char msg[64];
        int len = snprintf(msg, sizeof(msg), "USB host mounted: count=%d\r\n", s_mount_count);
        tud_cdc_write((const uint8_t*)msg, (uint32_t)len);
        tud_cdc_write_flush();
    }
}

// Called when USB host has unmounted/disconnected the device
void tud_umount_cb(void)
{
    s_unmount_count++;
    ESP_LOGI("tinyusb", "tud_umount_cb: host unmounted (count=%d)", s_unmount_count);

    // Usually the host-side CDC is no longer connected here, so we log
    // via the device UART. If connected, attempt to write (best-effort).
    if (tud_cdc_connected()) {
        char msg[64];
        int len = snprintf(msg, sizeof(msg), "USB host unmounted: count=%d\r\n", s_unmount_count);
        tud_cdc_write((const uint8_t*)msg, (uint32_t)len);
        tud_cdc_write_flush();
    }
}

// -----------------------------------------------------------------------------
// Host-side callbacks (only used if TinyUSB is running in host role and an HCD
// is present). These are provided so the application is ready when host support
// is enabled. They log over UART and attempt to forward messages over CDC if
// the device-side CDC is available (best-effort).
// -----------------------------------------------------------------------------

static int s_host_mounts = 0;
static int s_host_unmounts = 0;

void tuh_mount_cb(uint8_t dev_addr)
{
    (void) dev_addr;
    s_host_mounts++;
    ESP_LOGI("tinyusb", "tuh_mount_cb: device attached (count=%d)", s_host_mounts);

    // Best-effort: if the device-side CDC is connected, print the event there.
    if (tud_cdc_connected()) {
        char msg[64];
        int len = snprintf(msg, sizeof(msg), "Host: device attached count=%d\r\n", s_host_mounts);
        tud_cdc_write((const uint8_t*)msg, (uint32_t)len);
        tud_cdc_write_flush();
    }
}

void tuh_umount_cb(uint8_t dev_addr)
{
    (void) dev_addr;
    s_host_unmounts++;
    ESP_LOGI("tinyusb", "tuh_umount_cb: device detached (count=%d)", s_host_unmounts);

    if (tud_cdc_connected()) {
        char msg[64];
        int len = snprintf(msg, sizeof(msg), "Host: device detached count=%d\r\n", s_host_unmounts);
        tud_cdc_write((const uint8_t*)msg, (uint32_t)len);
        tud_cdc_write_flush();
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
