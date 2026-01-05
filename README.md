# ESP32-C6 Zigbee Temperature & Humidity Sensor

This repository bootstraps a Zigbee end-device firmware for an ESP32-C6 module that reads a DHT11 sensor, publishes measurements through the standard Zigbee temperature and relative-humidity clusters, and is ready to be paired with Home Assistant via Zigbee2MQTT. The firmware lives in `esp32c6_zigbee_dht11/` and pulls Espressif's Zigbee components through the IDF component manager. The upstream `esp-zigbee-sdk/` folder is included for reference while extending the project.

## Hardware checklist
- ESP32-C6-DevKitM-1 (or any ESP32-C6 module with native 802.15.4 support)
- DHT11 sensor module with a 5k–10k pull-up resistor between VCC and DATA
- Jumper wires: DATA → configurable GPIO (default GPIO2), VCC → 3V3, GND → GND
- USB-C data cable for flashing/power

## Building and flashing the firmware
1. Install [ESP-IDF v5.3.2](https://docs.espressif.com/projects/esp-idf/en/v5.3.2/esp32c6/get-started/index.html) (or newer) and export the environment.
2. From this repository root:
   ```bash
   cd esp32c6_zigbee_dht11
   idf.py set-target esp32c6
   idf.py menuconfig     # DHT11 GPIO, sample interval, reportable change thresholds
   idf.py build
   idf.py flash monitor  # reset the board while this runs
   ```
   The first build pulls `espressif/esp-zboss-lib` and `espressif/esp-zigbee-lib` from the component registry automatically.
3. To force a factory-new Zigbee state, run `idf.py erase_flash` or erase the `zb_storage` partition via `esptool.py`.

## Firmware details
- The application registers a Home-Automation temperature-sensor endpoint (ID `0x0302`) with both temperature and relative-humidity measurement clusters.
- DHT11 samples run in a dedicated FreeRTOS task; attribute updates are synchronized with the Zigbee stack (`esp_zb_lock_acquire`).
- Zigbee attribute reporting is configured so the network only sees changes larger than the menuconfig thresholds (`CONFIG_EXAMPLE_TEMP_REPORTABLE_CHANGE` and `CONFIG_EXAMPLE_HUMIDITY_REPORTABLE_CHANGE`).
- Default polling interval is 10 seconds; adjust via *DHT11 Sensor Configuration* in menuconfig if you need faster updates.

## Pairing with Zigbee2MQTT / Home Assistant
1. Put your Zigbee2MQTT coordinator into *permit join* (UI button or `zigbee2mqtt/bridge/request/permit_join`).
2. Power the ESP32-C6 and monitor the serial output. On first boot you should see:
   - `Start network steering`
   - `Joined network ...` once the device is accepted by the coordinator
3. Zigbee2MQTT will discover the device as a temperature sensor that also exposes `humidity`. Assign a `friendly_name` if desired in the Zigbee2MQTT UI or by editing `configuration.yaml`:
   ```yaml
devices:
  '0x00124b0024abcd12':
    friendly_name: zigbee_dht11_office
   ```
4. Home Assistant (via the Zigbee2MQTT integration) will automatically create entities for temperature and humidity. Use the device page to confirm values are updating every ~10 seconds or when a large change occurs.
5. To rejoin another coordinator, erase flash or trigger a Zigbee factory reset (e.g., `idf.py erase_flash` or delete the `zb_storage` partition).

## Next steps
- Tune the reportable-change thresholds if Zigbee2MQTT should receive every sample instead of deltas.
- Add additional clusters (battery, identify, IAS) by extending `esp_zb_dht11_sensor.c`.
- Use the `esp-zigbee-sdk` reference folder to explore more advanced Zigbee profiles, OTA updates, or sleepy end-device optimizations.
