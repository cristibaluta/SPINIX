#include "task_gps.h"

#include "climb.h"
#include "data.h"
#include "hal_log.h"
#include "hal_os.h"
#include "hal_uart.h"
#include "nmea.h"
#include "sensor_status.h"

APP_LOG_MODULE(gps);

#define GPS_BAUD            9600
#define READ_TIMEOUT_MS     1000
#define NO_DATA_WARN_MS     5000  // GPS modules send several sentences per second

void task_gps(void *params) {
    APP_LOGI("------- init task GPS");

    int err = hal_uart_open(HAL_UART_GPS, GPS_BAUD);
    if (err != HAL_OK) {
        APP_LOGW("GPS serial port unavailable (%s), task exiting", hal_err_str(err));
        sensor_status_report(SENSOR_STATUS_GPS, false);
        hal_task_exit();
        return;
    }

    static nmea_decoder_t decoder;
    nmea_decoder_init(&decoder);
    static climb_t climb;

    int64_t last_line_us = hal_now_us();
    bool receiving = false;
    bool reported = false;  // startup result: first NMEA line or first outage
    uint8_t buf[64];

    while (1) {
        int n = hal_uart_read(HAL_UART_GPS, buf, sizeof(buf), READ_TIMEOUT_MS);
        if (n < 0) {
            APP_LOGE("read failed: %s", hal_err_str(n));
            hal_sleep_ms(READ_TIMEOUT_MS);
        }

        for (int i = 0; i < n; i++) {
            gps_fix_t fix;
            nmea_result_t r = nmea_decoder_feed(&decoder, (char)buf[i], &fix);
            if (r == NMEA_NONE) continue;

            last_line_us = hal_now_us();
            if (!receiving) {
                receiving = true;
                APP_LOGI("GPS detected");
                if (!reported) sensor_status_report(SENSOR_STATUS_GPS, true);
                reported = true;
            }
            if (r != NMEA_FIX) continue;

            int64_t unix_s = nmea_fix_unix_time(&fix);
            if (unix_s >= 0) data_set_time(unix_s);

            if (!fix.valid) {
                APP_LOGI("no fix (%u satellites)", fix.sats_in_use);
                data_clear_gps();
                continue;
            }
            APP_LOGI("%u/%02u/%02u %02u:%02u:%02u UTC => "
                     "lat=%.05f lon=%.05f alt=%.02fm speed=%.1fkm/h sats=%u",
                     fix.year, fix.month, fix.day, fix.hour, fix.minute, fix.second,
                     (double)fix.lat_deg, (double)fix.lon_deg, (double)fix.altitude_m,
                     (double)fix.speed_kmh, fix.sats_in_use);
            data_set_gps(fix.lat_deg, fix.lon_deg, fix.altitude_m, fix.speed_kmh);
            climb_update(&climb, fix.altitude_m);
            data_set_climb(climb.ascent_m, climb.descent_m);
        }

        // Warn once per outage: missing module, wrong wiring or wrong baud rate.
        // last_line_us == 0 means already warned.
        if (last_line_us != 0 && (hal_now_us() - last_line_us) > (int64_t)NO_DATA_WARN_MS * 1000) {
            APP_LOGW("no NMEA data for %d s: GPS missing or not wired", NO_DATA_WARN_MS / 1000);
            data_clear_gps();  // the time keeps running on the system clock
            if (!reported) sensor_status_report(SENSOR_STATUS_GPS, false);
            reported = true;
            receiving = false;
            last_line_us = 0;
        }
    }
}
