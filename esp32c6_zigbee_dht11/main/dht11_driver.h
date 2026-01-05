#pragma once

#include "driver/gpio.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    gpio_num_t data_gpio;
} dht11_config_t;

esp_err_t dht11_init(const dht11_config_t *config);
esp_err_t dht11_read(float *temperature_c, float *humidity_percent);

#ifdef __cplusplus
}
#endif
