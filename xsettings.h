#ifndef XSETTINGS_H
#define XSETTINGS_H

#include <stddef.h>

/* Read one string setting out of an XSettings _XSETTINGS_SETTINGS byte
   payload (the property on the _XSETTINGS_S0 selection owner window). The
   payload starts with the byte-order flag, serial and setting count, then each
   setting's type, name, last_change_serial and value; both LSBFirst and
   MSBFirst managers are accepted. Returns 1 and copies the value when the
   setting exists, is a string and fits; 0 on a missing key or a
   malformed/truncated payload. */
int xsettings_string(const unsigned char *data, unsigned long len,
                     const char *name, char *out, size_t outlen);

#endif
