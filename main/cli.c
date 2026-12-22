#include "cli.h"

#include <stdio.h>
#include <time.h>
#include "esp_console.h"
#include "esp_err.h"

#include "wifi_sntp.h"
#include "ds1307_emu.h"

static int cmd_wifi_set(int argc, char **argv) {
    if (argc < 2 || argc > 3) {
        printf("Usage: wifi <ssid> [password]\n(Use quotes if SSID/password has spaces)\n");
        return 1;
    }

    const char *ssid = argv[1];
    const char *password = (argc == 3) ? argv[2] : NULL;

    printf("Saving Wi-Fi '%s' to NVS and connecting...\n", ssid);
    wifi_sntp_set_credentials(ssid, password);
    return 0;
}

static int cmd_status(int argc, char **argv) {
    time_t now;
    struct tm timeinfo;
    char strftime_buf[64];

    time(&now);
    gmtime_r(&now, &timeinfo);
    strftime(strftime_buf, sizeof(strftime_buf), "%Y-%m-%d %H:%M:%S UTC", &timeinfo);

    printf("Time Synced : %s\n", wifi_sntp_is_synced() ? "YES" : "NO");
    printf("DS1307 I2C  : %s\n", ds1307_emu_is_active() ? "ACTIVE (0x68, RO)" : "OFFLINE (waiting for sync)");
    printf("UTC Time    : %s\n", strftime_buf);
    return 0;
}

void cli_start(void) {
    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "ds1307> ";

#if defined(CONFIG_ESP_CONSOLE_UART_DEFAULT) || defined(CONFIG_ESP_CONSOLE_UART_CUSTOM)
    esp_console_dev_uart_config_t hw_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_new_repl_uart(&hw_config, &repl_config, &repl));
#elif defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG)
    esp_console_dev_usb_serial_jtag_config_t hw_config = ESP_CONSOLE_DEV_USB_SERIAL_JTAG_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_new_repl_usb_serial_jtag(&hw_config, &repl_config, &repl));
#endif

    const esp_console_cmd_t wifi_cmd = {
        .command = "wifi",
        .help = "Set Wi-Fi credentials: wifi <ssid> [password]",
        .func = &cmd_wifi_set,
    };
    const esp_console_cmd_t status_cmd = {
        .command = "status",
        .help = "Show SNTP sync, I2C state, and current time",
        .func = &cmd_status,
    };

    ESP_ERROR_CHECK(esp_console_cmd_register(&wifi_cmd));
    ESP_ERROR_CHECK(esp_console_cmd_register(&status_cmd));
    ESP_ERROR_CHECK(esp_console_start_repl(repl));
}
