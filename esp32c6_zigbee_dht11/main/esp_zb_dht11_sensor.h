#pragma once

#include "driver/gpio.h"
#include "esp_zigbee_core.h"

/* Zigbee configuration */
#define INSTALLCODE_POLICY_ENABLE       false
#define ED_AGING_TIMEOUT                ESP_ZB_ED_AGING_TIMEOUT_64MIN
#define ED_KEEP_ALIVE                   3000
#define HA_ESP_SENSOR_ENDPOINT          10
#define ESP_ZB_PRIMARY_CHANNEL_MASK     ESP_ZB_TRANSCEIVER_ALL_CHANNELS_MASK

#define ESP_ZB_ZED_CONFIG()                                         \
    {                                                               \
        .esp_zb_role = ESP_ZB_DEVICE_TYPE_ED,                       \
        .install_code_policy = INSTALLCODE_POLICY_ENABLE,           \
        .nwk_cfg.zed_cfg = {                                        \
            .ed_timeout = ED_AGING_TIMEOUT,                         \
            .keep_alive = ED_KEEP_ALIVE,                            \
        },                                                          \
    }

#define ESP_ZB_DEFAULT_RADIO_CONFIG()                           \
    {                                                           \
        .radio_mode = ZB_RADIO_MODE_NATIVE,                     \
    }

#define ESP_ZB_DEFAULT_HOST_CONFIG()                            \
    {                                                           \
        .host_connection_mode = ZB_HOST_CONNECTION_MODE_NONE,   \
    }

/* Sensor characteristics */
#define ESP_DHT11_SENSOR_MIN_TEMP_C       0
#define ESP_DHT11_SENSOR_MAX_TEMP_C       50
#define ESP_DHT11_SENSOR_MIN_HUMIDITY     20
#define ESP_DHT11_SENSOR_MAX_HUMIDITY     90

#define DHT11_DATA_GPIO                   ((gpio_num_t)CONFIG_EXAMPLE_DHT11_GPIO)
#define SENSOR_UPDATE_INTERVAL_S          CONFIG_EXAMPLE_SENSOR_UPDATE_INTERVAL_S
#define TEMP_REPORTABLE_CHANGE            CONFIG_EXAMPLE_TEMP_REPORTABLE_CHANGE
#define HUMIDITY_REPORTABLE_CHANGE        CONFIG_EXAMPLE_HUMIDITY_REPORTABLE_CHANGE

#define MANUFACTURER_NAME                 "\x09""ESPRESSIF"
#define MODEL_IDENTIFIER                  "\x07"CONFIG_IDF_TARGET

typedef struct {
    esp_zb_basic_cluster_cfg_t basic_cfg;
    esp_zb_identify_cluster_cfg_t identify_cfg;
    esp_zb_temperature_meas_cluster_cfg_t temp_meas_cfg;
    esp_zb_humidity_meas_cluster_cfg_t humidity_cfg;
} esp_zb_dht11_sensor_cfg_t;

#define ESP_ZB_DEFAULT_DHT11_SENSOR_CONFIG()                                      \
    {                                                                             \
        .basic_cfg = {                                                            \
            .zcl_version = ESP_ZB_ZCL_BASIC_ZCL_VERSION_DEFAULT_VALUE,            \
            .power_source = ESP_ZB_ZCL_BASIC_POWER_SOURCE_DEFAULT_VALUE,          \
        },                                                                        \
        .identify_cfg = {                                                         \
            .identify_time = ESP_ZB_ZCL_IDENTIFY_IDENTIFY_TIME_DEFAULT_VALUE,     \
        },                                                                        \
        .temp_meas_cfg = {                                                        \
            .measured_value = ESP_ZB_ZCL_TEMP_MEASUREMENT_MEASURED_VALUE_DEFAULT, \
            .min_value = ESP_ZB_ZCL_TEMP_MEASUREMENT_MIN_MEASURED_VALUE_DEFAULT,  \
            .max_value = ESP_ZB_ZCL_TEMP_MEASUREMENT_MAX_MEASURED_VALUE_DEFAULT,  \
        },                                                                        \
        .humidity_cfg = {                                                         \
            .measured_value = ESP_ZB_ZCL_REL_HUMIDITY_MEASUREMENT_MEASURED_VALUE_DEFAULT, \
            .min_value = ESP_ZB_ZCL_REL_HUMIDITY_MEASUREMENT_MIN_MEASURED_VALUE_DEFAULT, \
            .max_value = ESP_ZB_ZCL_REL_HUMIDITY_MEASUREMENT_MAX_MEASURED_VALUE_DEFAULT, \
        },                                                                        \
    }
