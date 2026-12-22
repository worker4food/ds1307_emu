#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "esp_event.h"
#include "esp_err.h"

#include "cli.h"
#include "wifi_sntp.h"
#include "ds1307_emu.h"

static TaskHandle_t main_task_handle = NULL;

static void on_time_synced(void) {
    if (main_task_handle != NULL) {
        xTaskNotifyGive(main_task_handle);
    }
}

void app_main(void) {
    main_task_handle = xTaskGetCurrentTaskHandle();

    // 1. Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // 2. Create the default system event loop
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    // 3. Start the serial CLI so the user can configure Wi-Fi immediately
    cli_start();

    // 4. Start Wi-Fi & SNTP and pass the notification callback
    wifi_sntp_init(on_time_synced);

    // 5. Block here until SNTP syncs (CLI and Wi-Fi continue running in background tasks)
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    // 6. Now safe to launch the DS1307 I2C slave
    ds1307_emu_init();
}
