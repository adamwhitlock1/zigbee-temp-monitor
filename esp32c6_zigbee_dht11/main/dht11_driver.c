#include "dht11_driver.h"

#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

static const char *TAG = "dht11";
static gpio_num_t s_data_gpio = GPIO_NUM_NC;
static portMUX_TYPE s_dht11_spinlock = portMUX_INITIALIZER_UNLOCKED;

static inline void dht11_set_output(void)
{
    gpio_set_direction(s_data_gpio, GPIO_MODE_OUTPUT_OD);
}

static inline void dht11_set_input(void)
{
    gpio_set_direction(s_data_gpio, GPIO_MODE_INPUT);
}

static esp_err_t dht11_wait_for_level(int level, uint32_t timeout_us)
{
    int64_t start = esp_timer_get_time();
    while ((esp_timer_get_time() - start) < timeout_us) {
        if (gpio_get_level(s_data_gpio) == level) {
            return ESP_OK;
        }
    }
    return ESP_ERR_TIMEOUT;
}

esp_err_t dht11_init(const dht11_config_t *config)
{
    ESP_RETURN_ON_FALSE(config, ESP_ERR_INVALID_ARG, TAG, "config is null");
    ESP_RETURN_ON_FALSE(GPIO_IS_VALID_GPIO(config->data_gpio), ESP_ERR_INVALID_ARG, TAG, "invalid gpio");

    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << config->data_gpio,
        .mode = GPIO_MODE_OUTPUT_OD,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&io_conf), TAG, "failed to configure gpio");

    s_data_gpio = config->data_gpio;
    gpio_set_level(s_data_gpio, 1);
    return ESP_OK;
}

esp_err_t dht11_read(float *temperature_c, float *humidity_percent)
{
    ESP_RETURN_ON_FALSE(s_data_gpio != GPIO_NUM_NC, ESP_ERR_INVALID_STATE, TAG, "driver not initialized");
    ESP_RETURN_ON_FALSE(temperature_c && humidity_percent, ESP_ERR_INVALID_ARG, TAG, "output pointers missing");

    dht11_set_output();
    gpio_set_level(s_data_gpio, 0);
    esp_rom_delay_us(18000);
    gpio_set_level(s_data_gpio, 1);
    esp_rom_delay_us(30);
    dht11_set_input();

    ESP_RETURN_ON_ERROR(dht11_wait_for_level(0, 250), TAG, "timeout waiting for sensor response (low)");
    ESP_RETURN_ON_ERROR(dht11_wait_for_level(1, 250), TAG, "timeout waiting for sensor response (high)");
    ESP_RETURN_ON_ERROR(dht11_wait_for_level(0, 250), TAG, "timeout waiting for first start bit");

    uint8_t data[5] = {0};
    portENTER_CRITICAL(&s_dht11_spinlock);
    for (int bit = 0; bit < 40; bit++) {
        esp_err_t err = dht11_wait_for_level(1, 150);
        if (err != ESP_OK) {
            portEXIT_CRITICAL(&s_dht11_spinlock);
            ESP_RETURN_ON_ERROR(err, TAG, "timeout waiting for bit high");
        }
        int64_t start = esp_timer_get_time();
        err = dht11_wait_for_level(0, 200);
        if (err != ESP_OK) {
            portEXIT_CRITICAL(&s_dht11_spinlock);
            ESP_RETURN_ON_ERROR(err, TAG, "timeout waiting for bit low");
        }
        int64_t pulse = esp_timer_get_time() - start;
        data[bit / 8] <<= 1;
        if (pulse > 45) {
            data[bit / 8] |= 0x01;
        }
    }
    portEXIT_CRITICAL(&s_dht11_spinlock);

    dht11_set_output();
    gpio_set_level(s_data_gpio, 1);

    uint8_t checksum = data[0] + data[1] + data[2] + data[3];
    if (checksum != data[4]) {
        ESP_LOGW(TAG, "checksum mismatch %u != %u", checksum, data[4]);
        return ESP_ERR_INVALID_CRC;
    }

    float humidity = (float)data[0] + (float)data[1] * 0.1f;
    bool negative = data[2] & 0x80;
    float temperature = (float)(data[2] & 0x7F) + (float)data[3] * 0.1f;
    if (negative) {
        temperature = -temperature;
    }

    *temperature_c = temperature;
    *humidity_percent = humidity;
    return ESP_OK;
}
