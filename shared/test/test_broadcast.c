// Host test for the broadcast codec:
//   cc -std=c11 -Wall -Wextra -I.. test_broadcast.c ../spinix_broadcast.c -o /tmp/t && /tmp/t
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "spinix_broadcast.h"

static void test_ride_round_trip(void) {
    spinix_broadcast_t in = {
        .type = SPINIX_BC_RIDE,
        .flags = SPINIX_BC_F_GPS | SPINIX_BC_F_TIME,
        .wheel_speed_kmh = 23.46f,
        .cadence_rpm = 87,
        .gps_speed_kmh = 22.94f,
        .altitude_m = -12.6f,
        .temperature_c = 20.0f,  // status field: not sent
        .heart_rate = 140,       // HR flag off: not sent
        .time_unix_s = 1798000000u,
        .distance_m = 120560,
        .ascent_m = 1240,
        .descent_m = 150,
    };
    uint8_t ad[40];
    size_t n = spinix_broadcast_encode(&in, ad, sizeof(ad));
    assert(n == SPINIX_BC_AD_MAX && n == 27);
    assert(ad[0] == 26 && ad[1] == 0xFF && ad[2] == 0xFF && ad[3] == 0xFF);
    assert(ad[4] == 'S' && ad[5] == 3 && ad[6] == SPINIX_BC_RIDE);
    assert(ad[8] == 0x80 && ad[9] == 0x4D && ad[10] == 0x2B && ad[11] == 0x6B);  // time (LE)

    spinix_broadcast_t out;
    assert(spinix_broadcast_decode(ad, n, &out));
    assert(out.type == SPINIX_BC_RIDE && out.flags == in.flags);
    assert(out.wheel_speed_kmh == 23.5f);
    assert(out.cadence_rpm == 87);
    assert(out.gps_speed_kmh == 22.9f);
    assert(out.altitude_m == -13.0f);
    assert(out.temperature_c == 0.0f);
    assert(out.heart_rate == 0);
    assert(out.time_unix_s == 1798000000u);
    assert(out.distance_m == 120560 && out.ascent_m == 1240 && out.descent_m == 150);
}

static void test_status_and_merge(void) {
    spinix_broadcast_t in = {
        .type = SPINIX_BC_STATUS,
        .flags = SPINIX_BC_F_ENV | SPINIX_BC_F_BARO | SPINIX_BC_F_BATTERY,
        .temperature_c = -3.25f,
        .humidity_pct = 54.4f,
        .pressure_hpa = 1013.27f,
        .battery_percent = 85,
        .battery_state = SPINIX_BC_BATTERY_CHARGING,
    };
    uint8_t ad[SPINIX_BC_AD_MAX];
    size_t n = spinix_broadcast_encode(&in, ad, sizeof(ad));
    assert(n == 15 && ad[6] == SPINIX_BC_STATUS);

    spinix_broadcast_t status;
    assert(spinix_broadcast_decode(ad, n, &status));
    assert(status.type == SPINIX_BC_STATUS && status.flags == in.flags);
    assert(status.temperature_c == -3.3f);
    assert(status.humidity_pct == 54.0f);
    assert(status.pressure_hpa == 1013.3f);
    assert(status.battery_percent == 85);
    assert(status.battery_state == SPINIX_BC_BATTERY_CHARGING);

    // Each packet updates its own values and keeps the other's.
    spinix_broadcast_t all = {0};
    spinix_broadcast_t ride = {.type = SPINIX_BC_RIDE, .flags = SPINIX_BC_F_GPS, .distance_m = 42};
    spinix_broadcast_merge(&all, &ride);
    spinix_broadcast_merge(&all, &status);
    assert(all.flags == (SPINIX_BC_F_GPS | in.flags));
    assert(all.distance_m == 42 && all.battery_percent == 85);
    ride.flags = 0;
    ride.distance_m = 43;
    spinix_broadcast_merge(&all, &ride);
    assert(all.flags == in.flags);
    assert(all.distance_m == 43 && all.battery_percent == 85 && all.temperature_c == -3.3f);
}

static void test_clamp_and_invalid(void) {
    spinix_broadcast_t in = {
        .type = SPINIX_BC_RIDE,
        .wheel_speed_kmh = 9000.0f,
        .altitude_m = 5000.0f,  // GPS flag off: not sent
        .distance_m = 20000000,
    };
    uint8_t ad[SPINIX_BC_AD_MAX];
    assert(spinix_broadcast_encode(&in, ad, sizeof(ad) - 1) == 0);
    assert(spinix_broadcast_encode(&in, ad, sizeof(ad)) == sizeof(ad));
    spinix_broadcast_t out;
    assert(spinix_broadcast_decode(ad, sizeof(ad), &out));
    assert(out.wheel_speed_kmh == 6553.5f);
    assert(out.altitude_m == 0.0f);
    assert(out.distance_m == SPINIX_BC_DISTANCE_MAX);

    spinix_broadcast_t status = {
        .type = SPINIX_BC_STATUS,
        .flags = SPINIX_BC_F_ENV | SPINIX_BC_F_BATTERY,
        .temperature_c = 5000.0f,
        .humidity_pct = 140.0f,
        .battery_percent = 200,
    };
    size_t n = spinix_broadcast_encode(&status, ad, sizeof(ad));
    assert(spinix_broadcast_decode(ad, n, &out));
    assert(out.temperature_c == 3276.7f);
    assert(out.humidity_pct == 100.0f);
    assert(out.battery_percent == 100);

    status.type = 2;
    assert(spinix_broadcast_encode(&status, ad, sizeof(ad)) == 0);
}

static void test_find_among_others(void) {
    spinix_broadcast_t in = {.distance_m = 42};
    uint8_t ad[64] = {
        2, 0x01, 0x06,                 // flags
        5, 0xFF, 0x4C, 0x00, 1, 2,     // someone else's manufacturer data
        5, 0xFF, 0xFF, 0xFF, 'Z', 'Z', // 0xFFFF, not ours
    };
    size_t n = 15;
    n += spinix_broadcast_encode(&in, ad + n, sizeof(ad) - n);
    spinix_broadcast_t out;
    assert(spinix_broadcast_decode(ad, n, &out));
    assert(out.distance_m == 42);

    // Newer payload with an appended field: still read.
    uint8_t longer[SPINIX_BC_AD_MAX + 2];
    spinix_broadcast_encode(&in, longer, sizeof(longer));
    longer[0] += 2;
    longer[SPINIX_BC_AD_MAX] = 0xAA;
    longer[SPINIX_BC_AD_MAX + 1] = 0xBB;
    assert(spinix_broadcast_decode(longer, sizeof(longer), &out) && out.distance_m == 42);

    // Truncated, other version, garbage length: rejected.
    assert(!spinix_broadcast_decode(ad + 15, SPINIX_BC_AD_MAX - 1, &out));
    uint8_t v2[SPINIX_BC_AD_MAX];
    spinix_broadcast_encode(&in, v2, sizeof(v2));
    v2[5] = 2;
    assert(!spinix_broadcast_decode(v2, sizeof(v2), &out));
    uint8_t bad[] = {200, 0xFF, 0xFF, 0xFF};
    assert(!spinix_broadcast_decode(bad, sizeof(bad), &out));
    assert(!spinix_broadcast_decode(NULL, 0, &out));
}

int main(void) {
    test_ride_round_trip();
    test_status_and_merge();
    test_clamp_and_invalid();
    test_find_among_others();
    printf("broadcast: all tests passed\n");
    return 0;
}
