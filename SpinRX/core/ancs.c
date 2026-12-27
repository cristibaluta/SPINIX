#include "ancs.h"

#include <string.h>

#define SOURCE_LEN 8
#define CMD_GET_NOTIFICATION_ATTRIBUTES 0
#define ATTR_TITLE   1
#define ATTR_MESSAGE 3
#define HEADER_LEN   5  // command id + uid
#define ATTR_HDR_LEN 3  // attribute id + length

static uint32_t get_u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

bool ancs_parse_source(const uint8_t *data, size_t len, ancs_source_t *out) {
    if (data == NULL || len < SOURCE_LEN || data[0] > ANCS_EVENT_REMOVED) return false;
    out->event = data[0];
    out->flags = data[1];
    out->category = data[2];
    // data[3] is how many notifications of this category the phone has
    out->uid = get_u32(&data[4]);
    return true;
}

static size_t put_attr(uint8_t *p, uint8_t id, uint16_t max_len) {
    p[0] = id;
    p[1] = (uint8_t)max_len;
    p[2] = (uint8_t)(max_len >> 8);
    return ATTR_HDR_LEN;
}

size_t ancs_request(uint32_t uid, uint8_t *buf, size_t cap) {
    if (buf == NULL || cap < ANCS_COMMAND_LEN) return 0;
    size_t n = 0;
    buf[n++] = CMD_GET_NOTIFICATION_ATTRIBUTES;
    for (int i = 0; i < 4; i++) buf[n++] = (uint8_t)(uid >> (8 * i));
    n += put_attr(&buf[n], ATTR_TITLE, ANCS_TITLE_MAX);
    n += put_attr(&buf[n], ATTR_MESSAGE, ANCS_MESSAGE_MAX);
    return n;
}

void ancs_reader_reset(ancs_reader_t *r) {
    r->len = 0;
}

static void copy_text(char *dst, size_t cap, const uint8_t *src, size_t len) {
    if (len > cap - 1) len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

// 1: complete answer in `out`; 0: needs more data; -1: not an answer
static int parse(const ancs_reader_t *r, ancs_notification_t *out) {
    const uint8_t *b = r->buf;
    size_t n = r->len;
    if (n == 0) return 0;
    if (b[0] != CMD_GET_NOTIFICATION_ATTRIBUTES) return -1;
    if (n < HEADER_LEN) return 0;

    memset(out, 0, sizeof(*out));
    out->uid = get_u32(&b[1]);
    bool title = false, message = false;
    size_t i = HEADER_LEN;
    while (!(title && message)) {
        if (n < i + ATTR_HDR_LEN) return 0;
        uint8_t id = b[i];
        size_t len = (size_t)b[i + 1] | (size_t)b[i + 2] << 8;
        i += ATTR_HDR_LEN;
        if (i + len > sizeof(r->buf)) return -1;  // longer than asked for
        if (n < i + len) return 0;
        if (id == ATTR_TITLE && !title) {
            copy_text(out->title, sizeof(out->title), &b[i], len);
            title = true;
        } else if (id == ATTR_MESSAGE && !message) {
            copy_text(out->message, sizeof(out->message), &b[i], len);
            message = true;
        } else {
            return -1;
        }
        i += len;
    }
    return 1;
}

bool ancs_reader_feed(ancs_reader_t *r, const uint8_t *data, size_t len,
                      ancs_notification_t *out) {
    if (data == NULL || len == 0) return false;
    if (len > sizeof(r->buf) - r->len) {
        r->len = 0;  // can't belong to what's there: start over with this piece
        if (len > sizeof(r->buf)) return false;
    }
    memcpy(&r->buf[r->len], data, len);
    r->len += len;
    int st = parse(r, out);
    if (st != 0) r->len = 0;
    return st == 1;
}

const char *ancs_category_name(uint8_t category) {
    static const char *const names[] = {
        "NOTIFICATION", "CALL", "MISSED CALL", "VOICEMAIL", "MESSAGE", "CALENDAR",
        "EMAIL", "NEWS", "FITNESS", "FINANCE", "LOCATION", "ENTERTAINMENT",
    };
    if (category >= sizeof(names) / sizeof(names[0])) return names[ANCS_CATEGORY_OTHER];
    return names[category];
}
