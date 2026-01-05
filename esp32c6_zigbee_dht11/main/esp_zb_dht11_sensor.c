#include "esp_zb_dht11_sensor.h"

#include "dht11_driver.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_zigbee_cluster.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ha/esp_zigbee_ha_standard.h"
#include "nvs_flash.h"

static const char *TAG = "ESP_ZB_DHT11";

static int16_t zb_temperature_encode(float temp_c)
{
    if (temp_c < ESP_DHT11_SENSOR_MIN_TEMP_C) {
        temp_c = ESP_DHT11_SENSOR_MIN_TEMP_C;
    } else if (temp_c > ESP_DHT11_SENSOR_MAX_TEMP_C) {
        temp_c = ESP_DHT11_SENSOR_MAX_TEMP_C;
    }
    return (int16_t)(temp_c * 100.0f);
}

static uint16_t zb_humidity_encode(float humidity)
{
    if (humidity < ESP_DHT11_SENSOR_MIN_HUMIDITY) {
        humidity = ESP_DHT11_SENSOR_MIN_HUMIDITY;
    } else if (humidity > ESP_DHT11_SENSOR_MAX_HUMIDITY) {
        humidity = ESP_DHT11_SENSOR_MAX_HUMIDITY;
    }
    return (uint16_t)(humidity * 100.0f);
}

static void zb_update_sensor_values(float temperature_c, float humidity)
{
    int16_t temperature_attr = zb_temperature_encode(temperature_c);
    uint16_t humidity_attr = zb_humidity_encode(humidity);

    esp_zb_lock_acquire(portMAX_DELAY);
    esp_zb_zcl_set_attribute_val(HA_ESP_SENSOR_ENDPOINT,
                                 ESP_ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE,
                                 ESP_ZB_ZCL_ATTR_TEMP_MEASUREMENT_VALUE_ID,
                                 &temperature_attr, false);

    esp_zb_zcl_set_attribute_val(HA_ESP_SENSOR_ENDPOINT,
                                 ESP_ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE,
                                 ESP_ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_VALUE_ID,
                                 &humidity_attr, false);
    esp_zb_lock_release();

    ESP_LOGI(TAG, "Sensor update: %.1f C %.1f %%", temperature_c, humidity);
}

static void dht11_task(void *arg)
{
    const TickType_t delay_ticks = pdMS_TO_TICKS(SENSOR_UPDATE_INTERVAL_S * 1000);
    float temperature = 0;
    float humidity = 0;

    while (1) {
        esp_err_t err = dht11_read(&temperature, &humidity);
        if (err == ESP_OK) {
            zb_update_sensor_values(temperature, humidity);
        } else {
            ESP_LOGW(TAG, "DHT11 read failed: %s", esp_err_to_name(err));
        }
        vTaskDelay(delay_ticks ? delay_ticks : 1);
    }
}

static esp_err_t ensure_sensor_started(void)
{
    static bool initialized = false;
    if (initialized) {
        return ESP_OK;
    }
    dht11_config_t config = {
        .data_gpio = DHT11_DATA_GPIO,
    };
    ESP_RETURN_ON_ERROR(dht11_init(&config), TAG, "Failed to init DHT11");
    BaseType_t created = xTaskCreate(dht11_task, "dht11_task", 4096, NULL, 5, NULL);
    ESP_RETURN_ON_FALSE(created == pdPASS, ESP_FAIL, TAG, "Failed to start DHT task");
    initialized = true;
    return ESP_OK;
}

static esp_zb_cluster_list_t *custom_sensor_clusters_create(esp_zb_dht11_sensor_cfg_t *sensor_cfg)
{
    esp_zb_cluster_list_t *cluster_list = esp_zb_zcl_cluster_list_create();
    esp_zb_attribute_list_t *basic_cluster = esp_zb_basic_cluster_create(&(sensor_cfg->basic_cfg));
    ESP_ERROR_CHECK(esp_zb_basic_cluster_add_attr(basic_cluster, ESP_ZB_ZCL_ATTR_BASIC_MANUFACTURER_NAME_ID, MANUFACTURER_NAME));
    ESP_ERROR_CHECK(esp_zb_basic_cluster_add_attr(basic_cluster, ESP_ZB_ZCL_ATTR_BASIC_MODEL_IDENTIFIER_ID, MODEL_IDENTIFIER));
    ESP_ERROR_CHECK(esp_zb_cluster_list_add_basic_cluster(cluster_list, basic_cluster, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE));

    esp_zb_attribute_list_t *identify_cluster = esp_zb_identify_cluster_create(&(sensor_cfg->identify_cfg));
    ESP_ERROR_CHECK(esp_zb_cluster_list_add_identify_cluster(cluster_list, identify_cluster, ESP_ZB_ZCL_CLUSTER_SERVER_ROLE));
    ESP_ERROR_CHECK(esp_zb_cluster_list_add_identify_cluster(cluster_list,
                                                             esp_zb_zcl_attr_list_create(ESP_ZB_ZCL_CLUSTER_ID_IDENTIFY),
                                                             ESP_ZB_ZCL_CLUSTER_CLIENT_ROLE));

    ESP_ERROR_CHECK(esp_zb_cluster_list_add_temperature_meas_cluster(cluster_list,
                                                                     esp_zb_temperature_meas_cluster_create(&(sensor_cfg->temp_meas_cfg)),
                                                                     ESP_ZB_ZCL_CLUSTER_SERVER_ROLE));

    ESP_ERROR_CHECK(esp_zb_cluster_list_add_humidity_meas_cluster(cluster_list,
                                                                  esp_zb_humidity_meas_cluster_create(&(sensor_cfg->humidity_cfg)),
                                                                  ESP_ZB_ZCL_CLUSTER_SERVER_ROLE));
    return cluster_list;
}

static esp_zb_ep_list_t *custom_sensor_ep_create(uint8_t endpoint_id, esp_zb_dht11_sensor_cfg_t *sensor_cfg)
{
    esp_zb_ep_list_t *ep_list = esp_zb_ep_list_create();
    esp_zb_endpoint_config_t endpoint_config = {
        .endpoint = endpoint_id,
        .app_profile_id = ESP_ZB_AF_HA_PROFILE_ID,
        .app_device_id = ESP_ZB_HA_TEMPERATURE_SENSOR_DEVICE_ID,
        .app_device_version = 0,
    };
    esp_zb_ep_list_add_ep(ep_list, custom_sensor_clusters_create(sensor_cfg), endpoint_config);
    return ep_list;
}

static void configure_reporting(void)
{
    esp_zb_zcl_reporting_info_t temp_reporting = {
        .direction = ESP_ZB_ZCL_CMD_DIRECTION_TO_SRV,
        .ep = HA_ESP_SENSOR_ENDPOINT,
        .cluster_id = ESP_ZB_ZCL_CLUSTER_ID_TEMP_MEASUREMENT,
        .cluster_role = ESP_ZB_ZCL_CLUSTER_SERVER_ROLE,
        .dst.profile_id = ESP_ZB_AF_HA_PROFILE_ID,
        .u.send_info.min_interval = 1,
        .u.send_info.max_interval = SENSOR_UPDATE_INTERVAL_S,
        .u.send_info.def_min_interval = 1,
        .u.send_info.def_max_interval = SENSOR_UPDATE_INTERVAL_S,
        .u.send_info.delta.u16 = TEMP_REPORTABLE_CHANGE,
        .attr_id = ESP_ZB_ZCL_ATTR_TEMP_MEASUREMENT_VALUE_ID,
        .manuf_code = ESP_ZB_ZCL_ATTR_NON_MANUFACTURER_SPECIFIC,
    };
    esp_zb_zcl_reporting_info_t humidity_reporting = {
        .direction = ESP_ZB_ZCL_CMD_DIRECTION_TO_SRV,
        .ep = HA_ESP_SENSOR_ENDPOINT,
        .cluster_id = ESP_ZB_ZCL_CLUSTER_ID_REL_HUMIDITY_MEASUREMENT,
        .cluster_role = ESP_ZB_ZCL_CLUSTER_SERVER_ROLE,
        .dst.profile_id = ESP_ZB_AF_HA_PROFILE_ID,
        .u.send_info.min_interval = 1,
        .u.send_info.max_interval = SENSOR_UPDATE_INTERVAL_S,
        .u.send_info.def_min_interval = 1,
        .u.send_info.def_max_interval = SENSOR_UPDATE_INTERVAL_S,
        .u.send_info.delta.u16 = HUMIDITY_REPORTABLE_CHANGE,
        .attr_id = ESP_ZB_ZCL_ATTR_REL_HUMIDITY_MEASUREMENT_VALUE_ID,
        .manuf_code = ESP_ZB_ZCL_ATTR_NON_MANUFACTURER_SPECIFIC,
    };
    esp_zb_zcl_update_reporting_info(&temp_reporting);
    esp_zb_zcl_update_reporting_info(&humidity_reporting);
}

static void bdb_start_top_level_commissioning_cb(uint8_t mode_mask)
{
    ESP_ERROR_CHECK(esp_zb_bdb_start_top_level_commissioning(mode_mask));
}

void esp_zb_app_signal_handler(esp_zb_app_signal_t *signal_struct)
{
    uint32_t *p_sg_p = signal_struct->p_app_signal;
    esp_err_t err_status = signal_struct->esp_err_status;
    esp_zb_app_signal_type_t sig_type = *p_sg_p;

    switch (sig_type) {
    case ESP_ZB_ZDO_SIGNAL_SKIP_STARTUP:
        ESP_LOGI(TAG, "Zigbee stack initialized");
        esp_zb_bdb_start_top_level_commissioning(ESP_ZB_BDB_MODE_INITIALIZATION);
        break;
    case ESP_ZB_BDB_SIGNAL_DEVICE_FIRST_START:
    case ESP_ZB_BDB_SIGNAL_DEVICE_REBOOT:
        if (err_status == ESP_OK) {
            ESP_LOGI(TAG, "Sensor init %s", (ensure_sensor_started() == ESP_OK) ? "OK" : "failed");
            if (esp_zb_bdb_is_factory_new()) {
                ESP_LOGI(TAG, "Start network steering");
                esp_zb_bdb_start_top_level_commissioning(ESP_ZB_BDB_MODE_NETWORK_STEERING);
            } else {
                ESP_LOGI(TAG, "Device rebooted, waiting for network");
            }
        } else {
            ESP_LOGW(TAG, "%s failed with status: %s", esp_zb_zdo_signal_to_string(sig_type),
                     esp_err_to_name(err_status));
            esp_zb_scheduler_alarm((esp_zb_callback_t)bdb_start_top_level_commissioning_cb,
                                   ESP_ZB_BDB_MODE_INITIALIZATION, 1000);
        }
        break;
    case ESP_ZB_BDB_SIGNAL_STEERING:
        if (err_status == ESP_OK) {
            esp_zb_ieee_addr_t extended_pan_id;
            esp_zb_get_extended_pan_id(extended_pan_id);
            ESP_LOGI(TAG,
                     "Joined network (Extended PAN ID %02x:%02x:%02x:%02x:%02x:%02x:%02x:%02x, PAN 0x%04hx, Channel %d, Short 0x%04hx)",
                     extended_pan_id[7], extended_pan_id[6], extended_pan_id[5], extended_pan_id[4],
                     extended_pan_id[3], extended_pan_id[2], extended_pan_id[1], extended_pan_id[0],
                     esp_zb_get_pan_id(), esp_zb_get_current_channel(), esp_zb_get_short_address());
        } else {
            ESP_LOGW(TAG, "Network steering failed: %s", esp_err_to_name(err_status));
            esp_zb_scheduler_alarm((esp_zb_callback_t)bdb_start_top_level_commissioning_cb,
                                   ESP_ZB_BDB_MODE_NETWORK_STEERING, 1000);
        }
        break;
    default:
        ESP_LOGI(TAG, "ZDO signal: %s (0x%x), status: %s", esp_zb_zdo_signal_to_string(sig_type), sig_type,
                 esp_err_to_name(err_status));
        break;
    }
}

static void esp_zb_task(void *pvParameters)
{
    esp_zb_cfg_t zb_nwk_cfg = ESP_ZB_ZED_CONFIG();
    esp_zb_init(&zb_nwk_cfg);

    esp_zb_dht11_sensor_cfg_t sensor_cfg = ESP_ZB_DEFAULT_DHT11_SENSOR_CONFIG();
    sensor_cfg.temp_meas_cfg.min_value = zb_temperature_encode(ESP_DHT11_SENSOR_MIN_TEMP_C);
    sensor_cfg.temp_meas_cfg.max_value = zb_temperature_encode(ESP_DHT11_SENSOR_MAX_TEMP_C);
    sensor_cfg.humidity_cfg.min_value = zb_humidity_encode(ESP_DHT11_SENSOR_MIN_HUMIDITY);
    sensor_cfg.humidity_cfg.max_value = zb_humidity_encode(ESP_DHT11_SENSOR_MAX_HUMIDITY);

    esp_zb_ep_list_t *sensor_ep = custom_sensor_ep_create(HA_ESP_SENSOR_ENDPOINT, &sensor_cfg);
    esp_zb_device_register(sensor_ep);

    configure_reporting();

    esp_zb_set_primary_network_channel_set(ESP_ZB_PRIMARY_CHANNEL_MASK);
    ESP_ERROR_CHECK(esp_zb_start(false));
    esp_zb_stack_main_loop();
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    esp_zb_platform_config_t config = {
        .radio_config = ESP_ZB_DEFAULT_RADIO_CONFIG(),
        .host_config = ESP_ZB_DEFAULT_HOST_CONFIG(),
    };
    ESP_ERROR_CHECK(esp_zb_platform_config(&config));
    xTaskCreate(esp_zb_task, "Zigbee_main", 4096, NULL, 5, NULL);
}
