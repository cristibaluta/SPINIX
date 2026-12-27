#include "text.h"

#include <stdint.h>
#include <string.h>

// U+00C0..U+00FF, one letter each
static const char latin1[] =
    "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTs"
    "aaaaaaaceeeeiiiidnooooo/ouuuuyty";
_Static_assert(sizeof(latin1) == 64 + 1, "U+00C0..U+00FF");

// U+0100..U+017F (Latin Extended-A), one letter each
static const char latin_ext_a[] =
    "AaAaAa" "CcCcCcCc" "DdDd" "EeEeEeEeEe" "GgGgGgGg" "HhHh" "IiIiIiIiIi" "Ii" "Jj"
    "Kkk" "LlLlLlLlLl" "NnNnNnnNn" "OoOoOoOo" "RrRrRr" "SsSsSsSs" "TtTtTt"
    "UuUuUuUuUuUu" "Ww" "YyY" "ZzZzZz" "s";
_Static_assert(sizeof(latin_ext_a) == 128 + 1, "U+0100..U+017F");

// What to write for code point `cp`: a string, or "" to leave it out.
// `one` is scratch space for single letters.
static const char *replacement(uint32_t cp, char one[2]) {
    one[1] = '\0';
    if (cp == '\n') return "\n";
    if (cp == '\t') return " ";
    if (cp < 0x20 || cp == 0x7F) return "";
    if (cp < 0x80) {
        one[0] = (char)cp;
        return one;
    }
    if (cp >= 0xC0 && cp <= 0xFF) {
        one[0] = latin1[cp - 0xC0];
        return one;
    }
    if (cp >= 0x100 && cp <= 0x17F) {
        one[0] = latin_ext_a[cp - 0x100];
        return one;
    }
    switch (cp) {
    case 0x00A0: return " ";             // no-break space
    case 0x00B0: return "\xC2\xB0";      // degree sign, in the fonts
    case 0x0218: return "S";             // Romanian comma-below letters
    case 0x0219: return "s";
    case 0x021A: return "T";
    case 0x021B: return "t";
    case 0x2018: case 0x2019: case 0x201A: case 0x201B: return "'";
    case 0x201C: case 0x201D: case 0x201E: return "\"";
    case 0x2013: case 0x2014: case 0x2212: return "-";
    case 0x2022: return "\xE2\x80\xA2";  // bullet, in the fonts
    case 0x2026: return "...";
    default: return "";
    }
}

size_t text_simplify(const char *in, char *out, size_t cap) {
    if (out == NULL || cap == 0) return 0;
    size_t n = 0;
    const uint8_t *p = (const uint8_t *)(in != NULL ? in : "");
    while (*p != '\0') {
        uint32_t cp;
        size_t extra;
        if (*p < 0x80) {
            cp = *p;
            extra = 0;
        } else if ((*p & 0xE0) == 0xC0) {
            cp = *p & 0x1Fu;
            extra = 1;
        } else if ((*p & 0xF0) == 0xE0) {
            cp = *p & 0x0Fu;
            extra = 2;
        } else if ((*p & 0xF8) == 0xF0) {
            cp = *p & 0x07u;
            extra = 3;
        } else {
            p++;  // stray continuation byte
            continue;
        }
        p++;
        size_t k = 0;
        while (k < extra && (p[k] & 0xC0) == 0x80) {
            cp = cp << 6 | (p[k] & 0x3Fu);
            k++;
        }
        p += k;
        if (k < extra) continue;  // cut sequence

        char one[2];
        const char *rep = replacement(cp, one);
        size_t len = strlen(rep);
        if (n + len >= cap) break;  // full: whole characters only
        memcpy(&out[n], rep, len);
        n += len;
    }
    out[n] = '\0';
    return n;
}
