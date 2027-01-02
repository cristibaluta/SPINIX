#include "task_gps.h"

#include "climb.h"
#include "data.h"
#include "hal_log.h"
#include "hal_os.h"
#include "hal_uart.h"
#include "nmea.h"
#include "sensor_status.h"

APP_LOG_MODULE(gps);

#define READ_TIMEOUT_MS     1000
#define NO_DATA_WARN_MS     5000  // GPS modules send several sentences per second
#define BAUD_TRY_MS         2000  // per baud rate; a 1 Hz module sends a burst every second
#define UBX_SYNCS_NEEDED    3     // UBX frames that make a baud rate right, when no NMEA comes

// The GEP-M10-DQ (u-blox M10) comes set to 115200 baud; older modules (NEO-6M) use 9600,
// u-blox receivers with factory settings 38400. The first that gives data is used.
static const uint32_t s_bauds[] = {115200, 9600, 38400};

// u-blox M10 settings, sent as UBX-CFG-VALSET to RAM only (the module's saved
// configuration is left alone, a power cycle restores it). One message per key: a
// receiver that doesn't know one rejects only that one. Older receivers ignore them.
static const struct {
    uint32_t key;
    uint8_t size;  // bytes
    uint16_t value;
} s_ubx_config[] = {
    {0x30210001, 2, 1000},  // CFG-RATE-MEAS: one fix per second (the GEP module does 10)
    {0x10740002, 1, 1},     // CFG-UART1OUTPROT-NMEA: NMEA output on
    {0x209100bb, 1, 1},     // CFG-MSGOUT-NMEA_ID_GGA_UART1: GGA every fix
    {0x209100ac, 1, 1},     // CFG-MSGOUT-NMEA_ID_RMC_UART1: RMC every fix
};

static void send_ubx_config(void) {
    for (size_t k = 0; k < sizeof(s_ubx_config) / sizeof(s_ubx_config[0]); k++) {
        uint8_t msg[20];
        size_t n = 0;
        msg[n++] = 0xB5;  // sync
        msg[n++] = 0x62;
        msg[n++] = 0x06;  // class CFG
        msg[n++] = 0x8A;  // id VALSET
        uint16_t len = (uint16_t)(4 + 4 + s_ubx_config[k].size);
        msg[n++] = (uint8_t)len;
        msg[n++] = (uint8_t)(len >> 8);
        msg[n++] = 0x00;  // version
        msg[n++] = 0x01;  // layers: RAM
        msg[n++] = 0x00;  // reserved
        msg[n++] = 0x00;
        for (int i = 0; i < 4; i++) msg[n++] = (uint8_t)(s_ubx_config[k].key >> (8 * i));
        for (int i = 0; i < s_ubx_config[k].size; i++) msg[n++] = (uint8_t)(s_ubx_config[k].value >> (8 * i));
        // 8-bit Fletcher checksum over class, id, length and payload
        uint8_t ck_a = 0, ck_b = 0;
        for (size_t i = 2; i < n; i++) {
            ck_a = (uint8_t)(ck_a + msg[i]);
            ck_b = (uint8_t)(ck_b + ck_a);
        }
        msg[n++] = ck_a;
        msg[n++] = ck_b;

        int err = hal_uart_write(HAL_UART_GPS, msg, n);
        if (err != HAL_OK) {
            APP_LOGI("can't configure the GPS (%s): using its own settings", hal_err_str(err));
            return;
        }
    }
    APP_LOGI("GPS set to 1 fix per second, NMEA GGA + RMC");
}

// Listens at each baud rate in turn. Returns the one that gives NMEA sentences (or UBX
// frames), 0 if none does.
static uint32_t find_baud(nmea_decoder_t *decoder) {
    uint8_t buf[64];
    for (size_t b = 0; b < sizeof(s_bauds) / sizeof(s_bauds[0]); b++) {
        if (hal_uart_set_baud(HAL_UART_GPS, s_bauds[b]) != HAL_OK) continue;
        nmea_decoder_init(decoder);
        unsigned ubx_syncs = 0;
        uint8_t prev = 0;
        int64_t end = hal_now_us() + BAUD_TRY_MS * 1000LL;
        while (hal_now_us() < end) {
            int n = hal_uart_read(HAL_UART_GPS, buf, sizeof(buf), 100);
            for (int i = 0; i < n; i++) {
                gps_fix_t fix;
                if (nmea_decoder_feed(decoder, (char)buf[i], &fix) != NMEA_NONE) return s_bauds[b];
                if (prev == 0xB5 && buf[i] == 0x62 && ++ubx_syncs >= UBX_SYNCS_NEEDED) return s_bauds[b];
                prev = buf[i];
            }
        }
    }
    return 0;
}

void task_gps(void *params) {
    APP_LOGI("------- init task GPS");

    int err = hal_uart_open(HAL_UART_GPS, s_bauds[0]);
    if (err != HAL_OK) {
        APP_LOGW("GPS serial port unavailable (%s), task exiting", hal_err_str(err));
        sensor_status_report(SENSOR_STATUS_GPS, false);
        hal_task_exit();
        return;
    }

    static nmea_decoder_t decoder;
    static climb_t climb;
    bool reported = false;  // startup result: GPS found, or not found at any baud rate
    uint8_t buf[64];

    while (1) {
        uint32_t baud = find_baud(&decoder);
        if (baud == 0) {
            if (!reported) {
                APP_LOGW("no GPS data at any baud rate: GPS missing or not wired");
                sensor_status_report(SENSOR_STATUS_GPS, false);
                reported = true;
            }
            continue;
        }
        APP_LOGI("GPS detected at %u baud", (unsigned)baud);
        if (!reported) sensor_status_report(SENSOR_STATUS_GPS, true);
        reported = true;
        send_ubx_config();
        nmea_decoder_init(&decoder);

        int64_t last_line_us = hal_now_us();
        while ((hal_now_us() - last_line_us) <= (int64_t)NO_DATA_WARN_MS * 1000) {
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
        }

        // Unplugged, or restarted with other settings: look for it again.
        APP_LOGW("no NMEA data for %d s, searching for the GPS again", NO_DATA_WARN_MS / 1000);
        data_clear_gps();  // the time keeps running on the system clock
    }
}
