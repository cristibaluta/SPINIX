// Host test for core/ancs.c and core/text.c:
//   cc -std=c11 -Wall -Wextra -Wconversion -I../core test_phone.c ../core/ancs.c ../core/text.c -o /tmp/t_phone && /tmp/t_phone
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ancs.h"
#include "text.h"

static void test_source(void) {
    const uint8_t added[] = {0, 0x02, 4, 3, 0x78, 0x56, 0x34, 0x12};
    ancs_source_t s;
    assert(ancs_parse_source(added, sizeof(added), &s));
    assert(s.event == ANCS_EVENT_ADDED && s.flags == ANCS_FLAG_IMPORTANT);
    assert(s.category == 4 && s.uid == 0x12345678u);
    assert(!ancs_parse_source(added, 7, &s));
    const uint8_t bad_event[] = {3, 0, 0, 0, 0, 0, 0, 0};
    assert(!ancs_parse_source(bad_event, sizeof(bad_event), &s));
}

static void test_request(void) {
    uint8_t buf[ANCS_COMMAND_LEN];
    assert(ancs_request(0x01020304u, buf, sizeof(buf)) == ANCS_COMMAND_LEN);
    const uint8_t want[] = {0, 4, 3, 2, 1, 1, ANCS_TITLE_MAX, 0, 3, ANCS_MESSAGE_MAX, 0};
    assert(memcmp(buf, want, sizeof(want)) == 0);
    assert(ancs_request(1, buf, sizeof(buf) - 1) == 0);
}

// Answer for uid 7: title "Ana", message "Hi there"
static size_t answer(uint8_t *b) {
    size_t n = 0;
    b[n++] = 0;
    b[n++] = 7, b[n++] = 0, b[n++] = 0, b[n++] = 0;
    b[n++] = 1, b[n++] = 3, b[n++] = 0;
    memcpy(&b[n], "Ana", 3), n += 3;
    b[n++] = 3, b[n++] = 8, b[n++] = 0;
    memcpy(&b[n], "Hi there", 8), n += 8;
    return n;
}

static void test_reader(void) {
    uint8_t b[64];
    size_t n = answer(b);
    ancs_reader_t r;
    ancs_notification_t out;
    ancs_reader_reset(&r);

    // In one piece
    assert(ancs_reader_feed(&r, b, n, &out));
    assert(out.uid == 7 && strcmp(out.title, "Ana") == 0 && strcmp(out.message, "Hi there") == 0);
    assert(r.len == 0);

    // Split at every possible point, then byte by byte
    for (size_t cut = 1; cut < n; cut++) {
        assert(!ancs_reader_feed(&r, b, cut, &out));
        assert(ancs_reader_feed(&r, &b[cut], n - cut, &out));
        assert(strcmp(out.message, "Hi there") == 0);
    }
    for (size_t i = 0; i < n; i++) {
        assert(ancs_reader_feed(&r, &b[i], 1, &out) == (i == n - 1));
    }

    // Garbage is dropped and the next answer still parses
    const uint8_t junk[] = {9, 9, 9};
    assert(!ancs_reader_feed(&r, junk, sizeof(junk), &out));
    assert(r.len == 0);
    assert(ancs_reader_feed(&r, b, n, &out));

    // Empty title (length 0) is fine
    uint8_t e[] = {0, 1, 0, 0, 0, 1, 0, 0, 3, 2, 0, 'o', 'k'};
    assert(ancs_reader_feed(&r, e, sizeof(e), &out));
    assert(out.title[0] == '\0' && strcmp(out.message, "ok") == 0);

    // An attribute longer than an answer can be: dropped
    uint8_t big[] = {0, 1, 0, 0, 0, 1, 0xFF, 0xFF};
    assert(!ancs_reader_feed(&r, big, sizeof(big), &out));
    assert(r.len == 0);
}

static void test_category(void) {
    assert(strcmp(ancs_category_name(4), "MESSAGE") == 0);
    assert(strcmp(ancs_category_name(1), "CALL") == 0);
    assert(strcmp(ancs_category_name(200), "NOTIFICATION") == 0);
}

static void expect(const char *in, const char *want) {
    char out[64];
    text_simplify(in, out, sizeof(out));
    if (strcmp(out, want) != 0) {
        printf("text_simplify(\"%s\") = \"%s\", want \"%s\"\n", in, out, want);
        assert(0);
    }
}

static void test_text(void) {
    expect("Hello", "Hello");
    expect("\xC8\x99" "coal\xC4\x83 \xC8\x9B" "ar\xC4\x83", "scoala tara");  // școală țară
    expect("\xC5\x9E\xC5\xA2", "ST");                                          // Ş Ţ (cedilla)
    expect("Caf\xC3\xA9 \xC3\x9C" "ber", "Cafe Uber");                        // Café Über
    expect("\xE2\x80\x9CHi\xE2\x80\x9D \xE2\x80\x94 it\xE2\x80\x99s",
           "\"Hi\" - it's");                                                    // “Hi” — it’s
    expect("Wait\xE2\x80\xA6", "Wait...");
    expect("Ok \xF0\x9F\x91\x8D!", "Ok !");                                    // emoji dropped
    expect("a\r\nb\tc", "a\nb c");
    expect("20\xC2\xB0" "C", "20\xC2\xB0" "C");                               // degree kept
    expect("cut \xC3", "cut ");                                                // cut sequence
    expect("x\x80y", "xy");                                                    // stray byte

    char small[5];
    assert(text_simplify("abcdef", small, sizeof(small)) == 4 && strcmp(small, "abcd") == 0);
    assert(text_simplify("ab\xE2\x80\xA6", small, sizeof(small)) == 2);  // "..." doesn't fit whole
    assert(text_simplify("x", small, 0) == 0);
}

int main(void) {
    test_source();
    test_request();
    test_reader();
    test_category();
    test_text();
    printf("phone: all tests passed\n");
    return 0;
}
