#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Apple Notification Center Service (ANCS): the parts SpinRX uses.
// Pure C, no HAL: tested on the computer (test/test_phone.c).
// Spec: developer.apple.com, "Apple Notification Center Service (ANCS) Specification".

#define ANCS_EVENT_ADDED    0
#define ANCS_EVENT_MODIFIED 1
#define ANCS_EVENT_REMOVED  2

#define ANCS_FLAG_SILENT       0x01
#define ANCS_FLAG_IMPORTANT    0x02
#define ANCS_FLAG_PRE_EXISTING 0x04  // was already on the phone when SpinRX subscribed

#define ANCS_CATEGORY_OTHER         0
#define ANCS_CATEGORY_INCOMING_CALL 1

#define ANCS_TITLE_MAX   48   // bytes of UTF-8 asked for; iOS cuts longer text
#define ANCS_MESSAGE_MAX 160
#define ANCS_COMMAND_LEN 11   // the Get Notification Attributes command ancs_request writes
// Largest answer to that command: header, then id + length + text for both
#define ANCS_ANSWER_MAX (5 + 3 + ANCS_TITLE_MAX + 3 + ANCS_MESSAGE_MAX)

// One Notification Source notification.
typedef struct {
    uint8_t event;     // ANCS_EVENT_*
    uint8_t flags;     // ANCS_FLAG_*
    uint8_t category;  // ANCS_CATEGORY_*, see ancs_category_name()
    uint32_t uid;      // the phone's id for the notification
} ancs_source_t;

bool ancs_parse_source(const uint8_t *data, size_t len, ancs_source_t *out);

// Writes the command asking for the title and message of `uid`, for the Control Point.
// Returns its length, ANCS_COMMAND_LEN, or 0 if `cap` is too small.
size_t ancs_request(uint32_t uid, uint8_t *buf, size_t cap);

typedef struct {
    uint32_t uid;
    char title[ANCS_TITLE_MAX + 1];  // UTF-8 as sent by the phone, NUL-terminated
    char message[ANCS_MESSAGE_MAX + 1];
} ancs_notification_t;

// Puts the answer to ancs_request back together: iOS can split it over several
// Data Source notifications.
typedef struct {
    uint8_t buf[ANCS_ANSWER_MAX];
    size_t len;
} ancs_reader_t;

void ancs_reader_reset(ancs_reader_t *r);
// Adds one Data Source notification. Returns true when an answer is complete: `out` is
// filled and the reader is empty again. Data that can't be an answer is dropped.
bool ancs_reader_feed(ancs_reader_t *r, const uint8_t *data, size_t len,
                      ancs_notification_t *out);

// Short uppercase name for the category, e.g. "MESSAGE".
const char *ancs_category_name(uint8_t category);
