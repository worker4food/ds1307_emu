#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Callback function type invoked when SNTP time synchronization succeeds.
 */
typedef void (*time_synced_cb_t)(void);

/**
 * @brief Initialize Wi-Fi station mode and configure SNTP synchronization.
 *        Requires NVS and the default ESP event loop to be initialized first.
 *
 * @param on_sync_cb Optional callback invoked when time is synchronized (can be NULL).
 */
void wifi_sntp_init(time_synced_cb_t on_sync_cb);

/**
 * @brief Save new Wi-Fi credentials to NVS and trigger a connection attempt.
 *
 * @param ssid     Null-terminated Wi-Fi SSID string.
 * @param password Null-terminated Wi-Fi password string (pass NULL or "" for open networks).
 */
void wifi_sntp_set_credentials(const char *ssid, const char *password);

/**
 * @brief Check if system time has been synchronized via SNTP at least once.
 *
 * @return true if synchronized, false otherwise.
 */
bool wifi_sntp_is_synced(void);

#ifdef __cplusplus
}
#endif
