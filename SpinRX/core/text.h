#pragma once

#include <stddef.h>

// Makes UTF-8 text from the phone showable with the display's fonts, which have ASCII
// plus the degree sign and the bullet: accented Latin letters lose the accent
// (ș -> s, é -> e), typographic quotes, dashes and the ellipsis become ASCII, line
// breaks stay, tabs become spaces and anything else (emoji, other scripts) is left out.
// Cut UTF-8 sequences (the phone cuts text by bytes) are dropped too.
// `out` is always NUL-terminated; returns its length.
size_t text_simplify(const char *in, char *out, size_t cap);
