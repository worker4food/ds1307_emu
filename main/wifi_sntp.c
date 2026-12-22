#include "wifi_sntp.h"

#include <string.h>
#include <sys/time.h>
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"

static const char *TAG = "WIFI_SNTP";

// --- Private Module State ---
static volatile bool time_synced = false;
static bool sntp_started = false;
static time_synced_cb_t user_sync_cb = NULL;

static void time_sync_notification_cb(struct timeval *tv) {
    ESP_LOGI(TAG, "SNTP time synchronized!");
    time_synced = true;

    if (user_sync_cb != NULL) {
        user_sync_cb();
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data) {
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        wifi_config_t saved_cfg;
        esp_wifi_get_config(WIFI_IF_STA, &saved_cfg);
        if (strlen((char *)saved_cfg.sta.ssid) > 0) {
            ESP_LOGI(TAG, "Connecting to saved Wi-Fi: %s", saved_cfg.sta.ssid);
            esp_wifi_connect();
        } else {
            ESP_LOGW(TAG, "No Wi-Fi configured. Type: wifi \"YourSSID\" \"YourPassword\"");
        }
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_config_t saved_cfg;
        esp_wifi_get_config(WIFI_IF_STA, &saved_cfg);
        if (strlen((char *)saved_cfg.sta.ssid) > 0) {
            ESP_LOGW(TAG, "Wi-Fi disconnected, retrying...");
            esp_wifi_connect();
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ESP_LOGI(TAG, "Got IP, syncing SNTP...");
        if (!sntp_started) {
            esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
            config.sync_cb = time_sync_notification_cb;
            esp_netif_sntp_init(&config);
            sntp_started = true;
        }
    }
}

void wifi_sntp_init(time_synced_cb_t on_sync_cb) {
    user_sync_cb = on_sync_cb;

    ESP_ERROR_CHECK(esp_netif_init());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_FLASH));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
}

void wifi_sntp_set_credentials(const char *ssid, const char *password) {
    if (ssid == NULL) {
        return;
    }

    wifi_config_t wifi_config = {0};
    strncpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    if (password != NULL) {
        strncpy((char *)wifi_config.sta.password, password, sizeof(wifi_config.sta.password) - 1);
    }

    esp_wifi_disconnect();
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    esp_wifi_connect();
}

bool wifi_sntp_is_synced(void) {
    return time_synced;
}
