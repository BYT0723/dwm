#include "xsettings.h"

#include <string.h>

static unsigned int get16(const unsigned char *p, int msb) {
  if (msb)
    return ((unsigned int)p[0] << 8) | p[1];
  return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}

static unsigned long get32(const unsigned char *p, int msb) {
  if (msb)
    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
           ((unsigned long)p[2] << 8) | p[3];
  return (unsigned long)p[0] | ((unsigned long)p[1] << 8) |
         ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

int xsettings_string(const unsigned char *data, unsigned long len,
                     const char *name, char *out, size_t outlen) {
  unsigned long nsettings, off;
  size_t nlen;
  int msb;

  if (!data || len < 12 || !name || !*name || !out || outlen == 0)
    return 0;
  if (data[0] > 1)
    return 0;
  msb = data[0] == 1;
  nlen = strlen(name);
  nsettings = get32(data + 8, msb); /* byte order + pad, serial, n_settings */
  off = 12;
  while (nsettings-- && off + 4 <= len) {
    unsigned int type, snlen;
    int match;

    type = data[off];
    snlen = get16(data + off + 2, msb);
    off += 4;
    if (off + snlen > len)
      return 0;
    match = snlen == nlen && memcmp(data + off, name, nlen) == 0;
    off += snlen;
    off = (off + 3) & ~3UL;
    if (off > len || off + 4 > len)
      return 0;
    off += 4; /* last_change_serial */
    if (type == 0) { /* integer */
      if (off + 4 > len)
        return 0;
      if (match)
        return 0;
      off += 4;
    } else if (type == 1) { /* string */
      unsigned long slen;

      if (off + 4 > len)
        return 0;
      slen = get32(data + off, msb);
      off += 4;
      if (off + slen > len)
        return 0;
      if (match) {
        if (slen + 1 > outlen)
          return 0;
        memcpy(out, data + off, slen);
        out[slen] = '\0';
        return 1;
      }
      off += slen;
      off = (off + 3) & ~3UL;
      if (off > len)
        return 0;
    } else if (type == 2) { /* color: four CARD16 */
      if (off + 8 > len)
        return 0;
      if (match)
        return 0;
      off += 8;
    } else {
      return 0; /* unknown types have no length we can skip safely */
    }
  }
  return 0;
}
