#include "ds1307_emu.h"

#include <time.h>
#include <sys/time.h>
#include "driver/i2c_slave.h"
#include "esp_log.h"
#include "esp_attr.h"

static const char *TAG = "DS1307_EMU";

// --- I2C Hardware Configuration ---
#define I2C_SLAVE_PORT          I2C_NUM_0
#define I2C_SLAVE_SDA_IO        GPIO_NUM_8
#define I2C_SLAVE_SCL_IO        GPIO_NUM_9
#define I2C_TX_BUF_SIZE         32
#define I2C_RX_BUF_SIZE         32

// --- DS1307 Register Map & Bitmasks ---
#define DS1307_I2C_ADDR         0x68
#define DS1307_ADDR_MASK        0x3F    // 6-bit address space (0x00..0x3F)

#define DS1307_REG_SECONDS      0x00
#define DS1307_REG_MINUTES      0x01
#define DS1307_REG_HOURS        0x02
#define DS1307_REG_DAY          0x03
#define DS1307_REG_DATE         0x04
#define DS1307_REG_MONTH        0x05
#define DS1307_REG_YEAR         0x06
#define DS1307_DATETIME_LEN     7       // Registers 0x00..0x06

#define DS1307_SEC_CH_MASK      0x7F    // Bit 7 = 0 (Clock Halt disabled)
#define DS1307_HOUR_24H_MASK    0x3F    // Bit 6 = 0 (24-hour mode)
#define DS1307_DEFAULT_BYTE     0x00

#define MIN_VALID_EPOCH         1704067200

// --- Private Module State ---
static volatile uint8_t reg_ptr = DS1307_REG_SECONDS;
static i2c_slave_dev_handle_t slave_handle = NULL;

static inline uint8_t dec_to_bcd(uint8_t val) {
    return ((val / 10) << 4) | (val % 10);
}

// --- ISR-Safe UTC Unix Timestamp to struct tm Converter ---
static IRAM_ATTR void unix_to_utc_tm(time_t t, struct tm *tm_out) {
    int64_t days = t / 86400;
    int32_t rem = t % 86400;
    if (rem < 0) {
        rem += 86400;
        days--;
    }

    tm_out->tm_hour = rem / 3600;
    rem %= 3600;
    tm_out->tm_min = rem / 60;
    tm_out->tm_sec = rem % 60;

    // Jan 1, 1970 was Thursday (tm_wday = 4)
    int wday = (days + 4) % 7;
    if (wday < 0) wday += 7;
    tm_out->tm_wday = wday;

    // Howard Hinnant's civil-from-days algorithm
    days += 719468;
    int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    uint32_t doe = (uint32_t)(days - era * 146097);
    uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int64_t y = (int64_t)yoe + era * 400;
    uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    uint32_t mp = (5 * doy + 2) / 153;
    uint32_t d = doy - (153 * mp + 2) / 5 + 1;
    uint32_t m = mp < 10 ? mp + 3 : mp - 9;
    y += (m <= 2);

    tm_out->tm_year = (int)(y - 1900);
    tm_out->tm_mon = (int)(m - 1);
    tm_out->tm_mday = (int)d;
}

// --- Read-Only DS1307 Datetime Register Mapper (0x00..0x06) ---
static IRAM_ATTR uint8_t get_ds1307_byte(uint8_t addr, const struct tm *t) {
    switch (addr) {
        case DS1307_REG_SECONDS: return dec_to_bcd(t->tm_sec) & DS1307_SEC_CH_MASK;
        case DS1307_REG_MINUTES: return dec_to_bcd(t->tm_min);
        case DS1307_REG_HOURS:   return dec_to_bcd(t->tm_hour) & DS1307_HOUR_24H_MASK;
        case DS1307_REG_DAY:     return dec_to_bcd(t->tm_wday + 1);            // 1..7
        case DS1307_REG_DATE:    return dec_to_bcd(t->tm_mday);                // 1..31
        case DS1307_REG_MONTH:   return dec_to_bcd(t->tm_mon + 1);             // 1..12
        case DS1307_REG_YEAR:    return dec_to_bcd((t->tm_year + 1900) % 100); // 00..99
        default:                 return DS1307_DEFAULT_BYTE;
    }
}

static IRAM_ATTR bool i2c_slave_request_cb(i2c_slave_dev_handle_t channel, const i2c_slave_request_event_data_t *edata, void *user_data) {
    time_t now;
    struct tm timeinfo;
    time(&now);
    unix_to_utc_tm(now, &timeinfo);

    uint8_t tx_buf[DS1307_DATETIME_LEN];
    uint8_t ptr = reg_ptr;
    for (int i = 0; i < DS1307_DATETIME_LEN; i++) {
        tx_buf[i] = get_ds1307_byte((ptr + i) & DS1307_ADDR_MASK, &timeinfo);
    }

    uint32_t written = 0;
    i2c_slave_write(channel, tx_buf, DS1307_DATETIME_LEN, &written, 0);
    reg_ptr = DS1307_REG_SECONDS;
    return false;
}

static IRAM_ATTR bool i2c_slave_recv_cb(i2c_slave_dev_handle_t channel, const i2c_slave_rx_done_event_data_t *edata, void *user_data) {
    if (edata->length > 0 && edata->buffer != NULL) {
        reg_ptr = edata->buffer[0] & DS1307_ADDR_MASK;
    }
    return false;
}

void ds1307_emu_init(void) {
    if (slave_handle != NULL) {
        return;
    }

    time_t now;
    time(&now);
    if (now < MIN_VALID_EPOCH) {
        ESP_LOGW(TAG, "Cannot start DS1307 I2C slave: system clock is not set");
        return;
    }

    i2c_slave_config_t slv_conf = {
        .i2c_port = I2C_SLAVE_PORT,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .scl_io_num = I2C_SLAVE_SCL_IO,
        .sda_io_num = I2C_SLAVE_SDA_IO,
        .slave_addr = DS1307_I2C_ADDR,
        .addr_bit_len = I2C_ADDR_BIT_LEN_7,
        .send_buf_depth = I2C_TX_BUF_SIZE,
        .receive_buf_depth = I2C_RX_BUF_SIZE,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_slave_device(&slv_conf, &slave_handle));

    i2c_slave_event_callbacks_t cbs = {
        .on_request = i2c_slave_request_cb,
        .on_receive = i2c_slave_recv_cb,
    };
    ESP_ERROR_CHECK(i2c_slave_register_event_callbacks(slave_handle, &cbs, NULL));
    ESP_LOGI(TAG, "Read-only DS1307 active on 0x%02X (SDA=%d, SCL=%d)",
             DS1307_I2C_ADDR, I2C_SLAVE_SDA_IO, I2C_SLAVE_SCL_IO);
}

bool ds1307_emu_is_active(void) {
    return slave_handle != NULL;
}
