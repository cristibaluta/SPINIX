/* NMEA Parser example, that decode data stream from GPS receiver

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/

#include <stdio.h>
#include <stdlib.h>
#include "task_gps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "nmea_parser.h"
#include <dps310.h>
#include "data.h"
#include "pins.h"

#define YEAR_BASE (2000) //date in GPS starts from 2000

static dps310_t dps_dev = {0};

/**
 * @brief GPS Event Handler
 *
 * @param event_handler_arg handler specific arguments
 * @param event_base event base, here is fixed to ESP_NMEA_EVENT
 * @param event_id event id
 * @param event_data event specific arguments
 */
static void gps_event_handler(void *event_handler_arg, 
                                esp_event_base_t event_base, 
                                int32_t event_id, 
                                void *event_data)
{
    gps_t *gps = NULL;
    switch (event_id) {
    case GPS_UPDATE:
        gps = (gps_t *)event_data;
        if (!gps->valid) {
            ESP_LOGI(GPS_TAG, "no fix (%d satellites)", gps->sats_in_use);
            break;
        }
        float speed_kmh = gps->speed * 3.6f;
        /* print information parsed from GPS statements */
        ESP_LOGI(GPS_TAG, "%d/%02d/%02d %02d:%02d:%02d UTC => "
                 "lat=%.05f lon=%.05f alt=%.02fm speed=%.1fkm/h sats=%d",
                 gps->date.year + YEAR_BASE, gps->date.month, gps->date.day,
                 gps->tim.hour, gps->tim.minute, gps->tim.second,
                 gps->latitude, gps->longitude, gps->altitude, speed_kmh, gps->sats_in_use);

        data_set_gps(gps->latitude, gps->longitude, gps->altitude, speed_kmh);
        break;
    case GPS_UNKNOWN:
        /* sentences we don't decode (GSV, GSA, VTG, ...) */
        ESP_LOGD(GPS_TAG, "Unknown statement:%s", (char *)event_data);
        break;
    default:
        break;
    }
}

void task_gps(void *params) {
    ESP_LOGI(GPS_TAG, "------- init task GPS");

    // init DPS310 over I2C
    // TODO there are two addresses we can use, check which one is valid
    dps310_config_t dps_config = DPS310_CONFIG_DEFAULT();
    esp_err_t err = dps310_init_desc(&dps_dev, DPS310_I2C_ADDRESS_0, 0, PIN_I2C_SDA, PIN_I2C_SCL);
    if (err == ESP_OK) {
        err = dps310_init(&dps_dev, &dps_config);
    }
    bool baro_ok = (err == ESP_OK);
    if (!baro_ok) {
        ESP_LOGW(GPS_TAG, "DPS310 init failed (%s), barometer disabled", esp_err_to_name(err));
    }

    // init GPS NMEA
    nmea_parser_config_t nmea_config = NMEA_PARSER_CONFIG_DEFAULT();
    nmea_parser_handle_t nmea_hdl = nmea_parser_init(&nmea_config);
    if (nmea_hdl == NULL) {
        ESP_LOGE(GPS_TAG, "NMEA parser init failed, GPS disabled");
    } else {
        nmea_parser_add_handler(nmea_hdl, gps_event_handler, NULL);
    }

    if (!baro_ok) {
        // The NMEA parser runs in its own task; nothing left to do here.
        vTaskDelete(NULL);
    }

    while (1) {
        float pressure;
        if (dps310_read_pressure(&dps_dev, &pressure) == ESP_OK) {
            ESP_LOGI(GPS_TAG, "pressure=%.2f hPa", pressure);
            data_set_barometer(pressure);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
