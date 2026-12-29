/* Publish a real XSettings selection with Net/IconThemeName, so the
 * icon-fallback test can prove dwm reads _XSETTINGS_SETTINGS from the
 * _XSETTINGS_S0 selection owner rather than only the GTK settings files.
 * The process stays alive to keep owning the selection.
 *
 * Usage: xsettings-set [theme]
 * Build: cc -O2 -o xsettings-set xsettings-set.c -lX11 */
#include <X11/Xlib.h>

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void put16(unsigned char *b, size_t *o, unsigned v) {
  b[(*o)++] = (unsigned char)v;
  b[(*o)++] = (unsigned char)(v >> 8);
}

static void put32(unsigned char *b, size_t *o, unsigned long v) {
  b[(*o)++] = (unsigned char)v;
  b[(*o)++] = (unsigned char)(v >> 8);
  b[(*o)++] = (unsigned char)(v >> 16);
  b[(*o)++] = (unsigned char)(v >> 24);
}

static void pad4(unsigned char *b, size_t *o) {
  while (*o % 4)
    b[(*o)++] = 0;
}

int main(int argc, char **argv) {
  const char *theme = argc > 1 ? argv[1] : "XSTheme";
  const char *name = "Net/IconThemeName";
  unsigned char buf[256];
  size_t o = 0, nlen = strlen(name), vlen = strlen(theme);
  Display *dpy;
  Window root, win;
  Atom prop, sel;

  memset(buf, 0, sizeof buf);
  buf[o++] = 0; /* LSBFirst */
  buf[o++] = 0;
  buf[o++] = 0;
  buf[o++] = 0;
  put32(buf, &o, 1); /* serial */
  put32(buf, &o, 1); /* n_settings */
  buf[o++] = 1;      /* type 1: string */
  buf[o++] = 0;      /* pad */
  put16(buf, &o, (unsigned)nlen);
  memcpy(buf + o, name, nlen);
  o += nlen;
  pad4(buf, &o);
  put32(buf, &o, 1); /* last_change_serial */
  put32(buf, &o, (unsigned long)vlen);
  memcpy(buf + o, theme, vlen);
  o += vlen;
  pad4(buf, &o);

  dpy = XOpenDisplay(NULL);
  if (!dpy) {
    fprintf(stderr, "xsettings-set: cannot open display\n");
    return 1;
  }
  root = DefaultRootWindow(dpy);
  win = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);
  prop = XInternAtom(dpy, "_XSETTINGS_SETTINGS", False);
  sel = XInternAtom(dpy, "_XSETTINGS_S0", False);
  XChangeProperty(dpy, win, prop, prop, 8, PropModeReplace, buf, (int)o);
  XSetSelectionOwner(dpy, sel, win, CurrentTime);
  XSync(dpy, False);
  if (XGetSelectionOwner(dpy, sel) != win) {
    fprintf(stderr, "xsettings-set: could not own %s\n", "_XSETTINGS_S0");
    XCloseDisplay(dpy);
    return 1;
  }
  for (;;)
    pause();
  XCloseDisplay(dpy);
  return 0;
}
