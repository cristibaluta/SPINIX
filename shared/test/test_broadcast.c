// Host test for the broadcast codec:
//   cc -std=c11 -Wall -Wextra -I.. test_broadcast.c ../spinix_broadcast.c -o /tmp/t && /tmp/t
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "spinix_broadcast.h"

static void test_round_trip(void) {
    spinix_broadcast_t in = {
        .seq = 200,
        .flags = SPINIX_BC_F_GPS | SPINIX_BC_F_TIME | SPINIX_BC_F_ENV | SPINIX_BC_F_BARO,
        .wheel_speed_kmh = 23.46f,
        .cadence_rpm = 87,
        .gps_speed_kmh = 22.94f,
        .altitude_m = -12.6f,
        .temperature_c = -3.25f,
        .humidity_pct = 54.4f,
        .pressure_hpa = 1013.27f,
        .heart_rate = 140,  // HR flag off: not sent
        .time_unix_s = 1798000000u,
        .distance_m = 120560,
        .ascent_m = 1240,
        .descent_m = 150,
    };
    uint8_t ad[40];
    size_t n = spinix_broadcast_encode(&in, ad, sizeof(ad));
    assert(n == SPINIX_BC_AD_LEN && n == 34);
    assert(ad[0] == 33 && ad[1] == 0xFF && ad[2] == 0xFF && ad[3] == 0xFF);
    assert(ad[4] == 'S' && ad[5] == 'X' && ad[6] == 1);

    spinix_broadcast_t out;
    assert(spinix_broadcast_decode(ad, n, &out));
    assert(out.seq == 200 && out.flags == in.flags);
    assert(out.wheel_speed_kmh == 23.5f);
    assert(out.cadence_rpm == 87);
    assert(out.gps_speed_kmh == 22.9f);
    assert(out.altitude_m == -13.0f);
    assert(out.temperature_c == -3.3f);
    assert(out.humidity_pct == 54.0f);
    assert(out.pressure_hpa == 1013.3f);
    assert(out.heart_rate == 0);
    assert(out.time_unix_s == 1798000000u);
    assert(out.distance_m == 120560 && out.ascent_m == 1240 && out.descent_m == 150);
}

static void test_clamp_and_invalid(void) {
    spinix_broadcast_t in = {
        .flags = SPINIX_BC_F_ENV,
        .wheel_speed_kmh = 9000.0f,
        .temperature_c = 5000.0f,
        .humidity_pct = 140.0f,
        .altitude_m = 5000.0f,  // GPS flag off: not sent
    };
    uint8_t ad[SPINIX_BC_AD_LEN];
    assert(spinix_broadcast_encode(&in, ad, sizeof(ad) - 1) == 0);
    assert(spinix_broadcast_encode(&in, ad, sizeof(ad)) == sizeof(ad));
    spinix_broadcast_t out;
    assert(spinix_broadcast_decode(ad, sizeof(ad), &out));
    assert(out.wheel_speed_kmh == 6553.5f);
    assert(out.temperature_c == 3276.7f);
    assert(out.humidity_pct == 100.0f);
    assert(out.altitude_m == 0.0f);
}

static void test_find_among_others(void) {
    spinix_broadcast_t in = {.seq = 7, .distance_m = 42};
    uint8_t ad[64] = {
        2, 0x01, 0x06,                 // flags
        5, 0xFF, 0x4C, 0x00, 1, 2,     // someone else's manufacturer data
        5, 0xFF, 0xFF, 0xFF, 'Z', 'Z', // 0xFFFF, not ours
    };
    size_t n = 15;
    n += spinix_broadcast_encode(&in, ad + n, sizeof(ad) - n);
    spinix_broadcast_t out;
    assert(spinix_broadcast_decode(ad, n, &out));
    assert(out.seq == 7 && out.distance_m == 42);

    // Newer payload with an appended field: still read.
    uint8_t longer[SPINIX_BC_AD_LEN + 2];
    spinix_broadcast_encode(&in, longer, sizeof(longer));
    longer[0] += 2;
    longer[SPINIX_BC_AD_LEN] = 0xAA;
    longer[SPINIX_BC_AD_LEN + 1] = 0xBB;
    assert(spinix_broadcast_decode(longer, sizeof(longer), &out) && out.distance_m == 42);

    // Truncated, other version, garbage length: rejected.
    assert(!spinix_broadcast_decode(ad + 15, SPINIX_BC_AD_LEN - 1, &out));
    uint8_t v2[SPINIX_BC_AD_LEN];
    spinix_broadcast_encode(&in, v2, sizeof(v2));
    v2[6] = 2;
    assert(!spinix_broadcast_decode(v2, sizeof(v2), &out));
    uint8_t bad[] = {200, 0xFF, 0xFF, 0xFF};
    assert(!spinix_broadcast_decode(bad, sizeof(bad), &out));
    assert(!spinix_broadcast_decode(NULL, 0, &out));
}

int main(void) {
    test_round_trip();
    test_clamp_and_invalid();
    test_find_among_others();
    printf("broadcast: all tests passed\n");
    return 0;
}
