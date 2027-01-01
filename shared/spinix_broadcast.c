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

static void encode_ride(const spinix_broadcast_t *b, uint8_t *p) {
    uint8_t f = p[3];
    put_u32(p + 4, (f & SPINIX_BC_F_TIME) ? b->time_unix_s : 0);
    put_u16(p + 8, (uint32_t)clamp_round(b->wheel_speed_kmh * 10.0f, 0, UINT16_MAX));
    p[10] = b->cadence_rpm;
    bool gps = f & SPINIX_BC_F_GPS;
    put_u16(p + 11, gps ? (uint32_t)clamp_round(b->gps_speed_kmh * 10.0f, 0, UINT16_MAX) : 0);
    put_u16(p + 13, gps ? (uint16_t)clamp_round(b->altitude_m, INT16_MIN, INT16_MAX) : 0);
    p[15] = (f & SPINIX_BC_F_HR) ? b->heart_rate : 0;
    put_u24(p + 16, b->distance_m < SPINIX_BC_DISTANCE_MAX ? b->distance_m : SPINIX_BC_DISTANCE_MAX);
    put_u16(p + 19, b->ascent_m);
    put_u16(p + 21, b->descent_m);
}

static void encode_status(const spinix_broadcast_t *b, uint8_t *p) {
    uint8_t f = p[3];
    bool env = f & SPINIX_BC_F_ENV;
    put_u16(p + 4, env ? (uint16_t)clamp_round(b->temperature_c * 10.0f, INT16_MIN, INT16_MAX) : 0);
    p[6] = env ? (uint8_t)clamp_round(b->humidity_pct, 0, 100) : 0;
    put_u16(p + 7, (f & SPINIX_BC_F_BARO) ? (uint32_t)clamp_round(b->pressure_hpa * 10.0f, 0, UINT16_MAX) : 0);
    bool battery = f & SPINIX_BC_F_BATTERY;
    p[9] = battery ? (b->battery_percent < 100 ? b->battery_percent : 100) : 0;
    p[10] = battery ? b->battery_state : 0;
}

size_t spinix_broadcast_encode(const spinix_broadcast_t *b, uint8_t *ad, size_t cap) {
    if (b->type != SPINIX_BC_RIDE && b->type != SPINIX_BC_STATUS) return 0;
    bool ride = b->type == SPINIX_BC_RIDE;
    size_t len = 4 + (ride ? SPINIX_BC_RIDE_PAYLOAD_LEN : SPINIX_BC_STATUS_PAYLOAD_LEN);
    if (cap < len) return 0;

    ad[0] = (uint8_t)(len - 1);
    ad[1] = AD_TYPE_MANUFACTURER;
    put_u16(ad + 2, SPINIX_BC_COMPANY_ID);

    uint8_t *p = ad + 4;
    p[0] = 'S';
    p[1] = SPINIX_BC_VERSION;
    p[2] = b->type;
    p[3] = b->flags & (ride ? SPINIX_BC_RIDE_FLAGS : SPINIX_BC_STATUS_FLAGS);
    if (ride) {
        encode_ride(b, p);
    } else {
        encode_status(b, p);
    }
    return len;
}

static bool decode_payload(const uint8_t *p, size_t len, spinix_broadcast_t *out) {
    if (len < 4 || p[0] != 'S' || p[1] != SPINIX_BC_VERSION) return false;
    if (p[2] == SPINIX_BC_RIDE && len >= SPINIX_BC_RIDE_PAYLOAD_LEN) {
        *out = (spinix_broadcast_t){
            .type = SPINIX_BC_RIDE,
            .flags = p[3] & SPINIX_BC_RIDE_FLAGS,
            .time_unix_s = get_u32(p + 4),
            .wheel_speed_kmh = get_u16(p + 8) / 10.0f,
            .cadence_rpm = p[10],
            .gps_speed_kmh = get_u16(p + 11) / 10.0f,
            .altitude_m = (int16_t)get_u16(p + 13),
            .heart_rate = p[15],
            .distance_m = get_u16(p + 16) | ((uint32_t)p[18] << 16),
            .ascent_m = get_u16(p + 19),
            .descent_m = get_u16(p + 21),
        };
        return true;
    }
    if (p[2] == SPINIX_BC_STATUS && len >= SPINIX_BC_STATUS_PAYLOAD_LEN) {
        *out = (spinix_broadcast_t){
            .type = SPINIX_BC_STATUS,
            .flags = p[3] & SPINIX_BC_STATUS_FLAGS,
            .temperature_c = (int16_t)get_u16(p + 4) / 10.0f,
            .humidity_pct = p[6],
            .pressure_hpa = get_u16(p + 7) / 10.0f,
            .battery_percent = p[9],
            .battery_state = p[10],
        };
        return true;
    }
    return false;
}

void spinix_broadcast_merge(spinix_broadcast_t *all, const spinix_broadcast_t *packet) {
    bool status = packet->type == SPINIX_BC_STATUS;
    // The status fields come from one of the two, the ride fields from the other
    const spinix_broadcast_t s = status ? *packet : *all;
    spinix_broadcast_t merged = status ? *all : *packet;
    merged.temperature_c = s.temperature_c;
    merged.humidity_pct = s.humidity_pct;
    merged.pressure_hpa = s.pressure_hpa;
    merged.battery_percent = s.battery_percent;
    merged.battery_state = s.battery_state;
    uint8_t mask = status ? SPINIX_BC_STATUS_FLAGS : SPINIX_BC_RIDE_FLAGS;
    merged.flags = (uint8_t)((all->flags & ~mask) | (packet->flags & mask));
    *all = merged;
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
