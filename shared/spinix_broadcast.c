#include "spinix_broadcast.h"

#define AD_TYPE_MANUFACTURER 0xFF

static int32_t clamp_round(float v, int32_t min, int32_t max) {
    if (!(v == v)) return 0;  // NaN
    if (v <= (float)min) return min;
    if (v >= (float)max) return max;
    return (int32_t)(v >= 0.0f ? v + 0.5f : v - 0.5f);
}

static void put_u16(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put_u24(uint8_t *p, uint32_t v) {
    put_u16(p, v);
    p[2] = (uint8_t)(v >> 16);
}

static void put_u32(uint8_t *p, uint32_t v) {
    put_u16(p, v);
    put_u16(p + 2, v >> 16);
}

static uint16_t get_u16(const uint8_t *p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t get_u32(const uint8_t *p) {
    return get_u16(p) | ((uint32_t)get_u16(p + 2) << 16);
}

size_t spinix_broadcast_encode(const spinix_broadcast_t *b, uint8_t *ad, size_t cap) {
    if (cap < SPINIX_BC_AD_LEN) return 0;
    uint8_t f = b->flags;

    ad[0] = SPINIX_BC_AD_LEN - 1;
    ad[1] = AD_TYPE_MANUFACTURER;
    put_u16(ad + 2, SPINIX_BC_COMPANY_ID);

    uint8_t *p = ad + 4;
    p[0] = 'S';
    p[1] = SPINIX_BC_VERSION;
    put_u32(p + 2, (f & SPINIX_BC_F_TIME) ? b->time_unix_s : 0);
    p[6] = f;
    put_u16(p + 7, (uint32_t)clamp_round(b->wheel_speed_kmh * 10.0f, 0, UINT16_MAX));
    p[9] = b->cadence_rpm;
    bool gps = f & SPINIX_BC_F_GPS;
    put_u16(p + 10, gps ? (uint32_t)clamp_round(b->gps_speed_kmh * 10.0f, 0, UINT16_MAX) : 0);
    put_u16(p + 12, gps ? (uint16_t)clamp_round(b->altitude_m, INT16_MIN, INT16_MAX) : 0);
    bool env = f & SPINIX_BC_F_ENV;
    put_u16(p + 14, env ? (uint16_t)clamp_round(b->temperature_c * 10.0f, INT16_MIN, INT16_MAX) : 0);
    p[16] = env ? (uint8_t)clamp_round(b->humidity_pct, 0, 100) : 0;
    put_u16(p + 17, (f & SPINIX_BC_F_BARO) ? (uint32_t)clamp_round(b->pressure_hpa * 10.0f, 0, UINT16_MAX) : 0);
    p[19] = (f & SPINIX_BC_F_HR) ? b->heart_rate : 0;
    put_u24(p + 20, b->distance_m < SPINIX_BC_DISTANCE_MAX ? b->distance_m : SPINIX_BC_DISTANCE_MAX);
    put_u16(p + 23, b->ascent_m);
    put_u16(p + 25, b->descent_m);
    return SPINIX_BC_AD_LEN;
}

static bool decode_payload(const uint8_t *p, size_t len, spinix_broadcast_t *out) {
    if (len < SPINIX_BC_PAYLOAD_LEN || p[0] != 'S' || p[1] != SPINIX_BC_VERSION) {
        return false;
    }
    *out = (spinix_broadcast_t){
        .time_unix_s = get_u32(p + 2),
        .flags = p[6],
        .wheel_speed_kmh = get_u16(p + 7) / 10.0f,
        .cadence_rpm = p[9],
        .gps_speed_kmh = get_u16(p + 10) / 10.0f,
        .altitude_m = (int16_t)get_u16(p + 12),
        .temperature_c = (int16_t)get_u16(p + 14) / 10.0f,
        .humidity_pct = p[16],
        .pressure_hpa = get_u16(p + 17) / 10.0f,
        .heart_rate = p[19],
        .distance_m = get_u16(p + 20) | ((uint32_t)p[22] << 16),
        .ascent_m = get_u16(p + 23),
        .descent_m = get_u16(p + 25),
    };
    return true;
}

bool spinix_broadcast_decode(const uint8_t *ad, size_t len, spinix_broadcast_t *out) {
    size_t i = 0;
    while (i < len) {
        size_t field_len = ad[i];  // type + data
        if (field_len == 0) break;  // early end of the significant part
        if (i + 1 + field_len > len) break;  // truncated
        const uint8_t *type = ad + i + 1;
        if (type[0] == AD_TYPE_MANUFACTURER && field_len >= 3 &&
            get_u16(type + 1) == SPINIX_BC_COMPANY_ID &&
            decode_payload(type + 3, field_len - 3, out)) {
            return true;
        }
        i += 1 + field_len;
    }
    return false;
}
