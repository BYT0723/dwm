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

static size_t align4(unsigned char *b, size_t o) {
  while (o % 4)
    b[o++] = 0;
  return o;
}

/* type, pad, name length, name, pad, last_change_serial */
static size_t put_head(unsigned char *b, size_t o, int msb, unsigned type,
                       const char *name) {
  size_t nlen = strlen(name);

  b[o++] = (unsigned char)type;
  b[o++] = 0;
  o = put16(b, o, (unsigned)nlen, msb);
  memcpy(b + o, name, nlen);
  o += nlen;
  o = align4(b, o);
  o = put32(b, o, 1, msb); /* last_change_serial */
  return o;
}

/* one string setting, with the 4-byte padding the payload requires */
static size_t put_string(unsigned char *b, size_t o, int msb, const char *name,
                         const char *value) {
  size_t vlen = strlen(value);

  o = put_head(b, o, msb, 1, name);
  o = put32(b, o, (unsigned long)vlen, msb);
  memcpy(b + o, value, vlen);
  o += vlen;
  return align4(b, o);
}

/* one integer setting before the string, to exercise the skip path */
static size_t put_int(unsigned char *b, size_t o, int msb, const char *name,
                      int value) {
  o = put_head(b, o, msb, 0, name);
  return put32(b, o, (unsigned long)(unsigned)value, msb);
}

static size_t begin(unsigned char *b, int msb, unsigned long count) {
  size_t o = 0;

  memset(b, 0, 256);
  b[o++] = (unsigned char)msb; /* byte order */
  b[o++] = 0;
  b[o++] = 0;
  b[o++] = 0;
  o = put32(b, o, 1, msb); /* serial */
  o = put32(b, o, count, msb);
  return o;
}

int main(void) {
  unsigned char b[256];
  char out[64];
  size_t n;

  { /* LSBFirst string setting, name/value both needing padding */
    n = begin(b, 0, 1);
    n = put_string(b, n, 0, "Net/IconThemeName", "WhiteSur-dark");
    CHECK(xsettings_string(b, n, "Net/IconThemeName", out, sizeof out) == 1 &&
              strcmp(out, "WhiteSur-dark") == 0,
          "little-endian string: '%s'", out);
  }

  { /* MSBFirst payload */
    n = begin(b, 1, 1);
    n = put_string(b, n, 1, "Net/IconThemeName", "Adwaita");
    CHECK(xsettings_string(b, n, "Net/IconThemeName", out, sizeof out) == 1 &&
              strcmp(out, "Adwaita") == 0,
          "big-endian string: '%s'", out);
  }

  { /* integer settings before the string are skipped, not misparsed */
    n = begin(b, 0, 2);
    n = put_int(b, n, 0, "Net/DoubleClickTime", 400);
    n = put_string(b, n, 0, "Net/IconThemeName", "Papirus");
    CHECK(xsettings_string(b, n, "Net/IconThemeName", out, sizeof out) == 1 &&
              strcmp(out, "Papirus") == 0,
          "integer skipped: '%s'", out);
  }

  { /* another key does not match */
    n = begin(b, 0, 1);
    n = put_string(b, n, 0, "Net/ThemeName", "Adwaita");
    CHECK(xsettings_string(b, n, "Net/IconThemeName", out, sizeof out) == 0,
          "wrong key must not match");
  }

  { /* output buffer too small */
    n = begin(b, 0, 1);
    n = put_string(b, n, 0, "Net/IconThemeName", "WhiteSur-dark");
    CHECK(xsettings_string(b, n, "Net/IconThemeName", out, 4) == 0,
          "truncated output must fail");
  }

  { /* truncated value */
    n = begin(b, 0, 1);
    n = put_string(b, n, 0, "Net/IconThemeName", "WhiteSur-dark");
    CHECK(xsettings_string(b, n - 6, "Net/IconThemeName", out, sizeof out) ==
              0,
          "truncated payload must fail");
  }

  { /* a payload shorter than the header */
    n = begin(b, 0, 1);
    CHECK(xsettings_string(b, 6, "Net/IconThemeName", out, sizeof out) == 0,
          "short payload must fail");
    CHECK(xsettings_string(NULL, 0, "Net/IconThemeName", out, sizeof out) == 0,
          "NULL payload must fail");
  }

  { /* empty settings list */
    n = begin(b, 0, 0);
    CHECK(xsettings_string(b, n, "Net/IconThemeName", out, sizeof out) == 0,
          "empty settings must fail");
  }

  { /* the old layout without N_SETTINGS/last_change_serial is rejected */
    unsigned char old[64];

    memset(old, 0, sizeof old);
    n = put16(old, 0, 1, 0);
    n = put16(old, n, 17, 0);
    memcpy(old + n, "Net/IconThemeName", 17);
    n += 17;
    n = align4(old, n);
    n = put32(old, n, 6, 0);
    memcpy(old + n, "Adwaita", 6);
    n += 6;
    CHECK(xsettings_string(old, n, "Net/IconThemeName", out, sizeof out) == 0,
          "old fake layout must be rejected");
  }

  printf("%s: %d checks, %d failures\n", failures ? "FAILED" : "ok", checks,
         failures);
  return failures ? 1 : 0;
}
