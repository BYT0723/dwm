/* See LICENSE file for copyright and license details.
 *
 * Unit tests for xsettings.c, the XSettings payload parser behind the icon
 * theme name. The parser is pure so the byte layout, padding and both byte
 * orders are tested without an X server. Build and run with `make test`. */
#define _XOPEN_SOURCE 700

#include "../xsettings.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
static int checks = 0;

#define CHECK(cond, ...)                                                       \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: ", __FILE__, __LINE__);                              \
      printf(__VA_ARGS__);                                                     \
      printf("\n");                                                            \
    }                                                                          \
  } while (0)

static size_t put16(unsigned char *b, size_t o, unsigned v, int msb) {
  if (msb) {
    b[o++] = (unsigned char)(v >> 8);
    b[o++] = (unsigned char)v;
  } else {
    b[o++] = (unsigned char)v;
    b[o++] = (unsigned char)(v >> 8);
  }
  return o;
}

static size_t put32(unsigned char *b, size_t o, unsigned long v, int msb) {
  int i;

  for (i = 0; i < 4; i++) {
    int shift = msb ? (3 - i) * 8 : i * 8;
    b[o++] = (unsigned char)(v >> shift);
  }
  return o;
}

/* one string setting, with the 4-byte padding the payload requires */
static size_t put_string(unsigned char *b, size_t o, int msb, const char *name,
                         const char *value) {
  size_t nlen = strlen(name), vlen = strlen(value);

  o = put16(b, o, 1, msb); /* type 1: string */
  o = put16(b, o, (unsigned)nlen, msb);
  memcpy(b + o, name, nlen);
  o += nlen;
  while (o % 4)
    b[o++] = 0;
  o = put32(b, o, (unsigned long)vlen, msb);
  memcpy(b + o, value, vlen);
  o += vlen;
  while (o % 4)
    b[o++] = 0;
  return o;
}

/* one integer setting before the string, to exercise the skip path */
static size_t put_int(unsigned char *b, size_t o, int msb, const char *name,
                      int value) {
  size_t nlen = strlen(name);

  o = put16(b, o, 0, msb); /* type 0: integer */
  o = put16(b, o, (unsigned)nlen, msb);
  memcpy(b + o, name, nlen);
  o += nlen;
  while (o % 4)
    b[o++] = 0;
  o = put32(b, o, (unsigned long)(unsigned)value, msb);
  return o;
}

static size_t begin(unsigned char *b, int msb) {
  memset(b, 0, 128);
  b[0] = (unsigned char)msb;
  return 8; /* order byte, 3 pad, serial */
}

int main(void) {
  unsigned char b[128];
  char out[64];
  size_t n;

  { /* LSBFirst string setting, name/value both needing padding */
    n = begin(b, 0);
    n = put_string(b, n, 0, "Net/IconThemeName", "WhiteSur-dark");
    CHECK(xsettings_string(b, n, "Net/IconThemeName", out, sizeof out) == 1 &&
              strcmp(out, "WhiteSur-dark") == 0,
          "little-endian string: '%s'", out);
  }

  { /* MSBFirst payload */
    n = begin(b, 1);
    n = put_string(b, n, 1, "Net/IconThemeName", "Adwaita");
    CHECK(xsettings_string(b, n, "Net/IconThemeName", out, sizeof out) == 1 &&
              strcmp(out, "Adwaita") == 0,
          "big-endian string: '%s'", out);
  }

  { /* integer settings before the string are skipped, not misparsed */
    n = begin(b, 0);
    n = put_int(b, n, 0, "Net/DoubleClickTime", 400);
    n = put_string(b, n, 0, "Net/IconThemeName", "Papirus");
    CHECK(xsettings_string(b, n, "Net/IconThemeName", out, sizeof out) == 1 &&
              strcmp(out, "Papirus") == 0,
          "integer skipped: '%s'", out);
  }

  { /* another key does not match */
    n = begin(b, 0);
    n = put_string(b, n, 0, "Net/ThemeName", "Adwaita");
    CHECK(xsettings_string(b, n, "Net/IconThemeName", out, sizeof out) == 0,
          "wrong key must not match");
  }

  { /* output buffer too small */
    n = begin(b, 0);
    n = put_string(b, n, 0, "Net/IconThemeName", "WhiteSur-dark");
    CHECK(xsettings_string(b, n, "Net/IconThemeName", out, 4) == 0,
          "truncated output must fail");
  }

  { /* truncated value length */
    n = begin(b, 0);
    n = put_string(b, n, 0, "Net/IconThemeName", "WhiteSur-dark");
    CHECK(xsettings_string(b, n - 6, "Net/IconThemeName", out, sizeof out) ==
              0,
          "truncated payload must fail");
  }

  { /* a payload shorter than the header */
    n = begin(b, 0);
    CHECK(xsettings_string(b, 6, "Net/IconThemeName", out, sizeof out) == 0,
          "short payload must fail");
    CHECK(xsettings_string(NULL, 0, "Net/IconThemeName", out, sizeof out) == 0,
          "NULL payload must fail");
  }

  { /* empty settings list */
    n = begin(b, 0);
    CHECK(xsettings_string(b, n, "Net/IconThemeName", out, sizeof out) == 0,
          "empty settings must fail");
  }

  printf("%s: %d checks, %d failures\n", failures ? "FAILED" : "ok", checks,
         failures);
  return failures ? 1 : 0;
}
