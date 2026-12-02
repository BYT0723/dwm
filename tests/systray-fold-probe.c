/* Systray fold probe: dock one or more plain XEMBED icons with chosen
 * WM_CLASS values. Kept in C because a tray client is the only way to
 * reproduce a dock request (xdotool/xprop cannot send the ClientMessage).
 *
 * usage: systray-fold-probe <display> <seconds> <class[:WxH[:maxh=N]]>...
 *   Each entry becomes an unmapped window docked into the tray (default
 *   24x24); the process stays alive for <seconds> so the test can inspect
 *   the icons. A size suffix lets the fold test exercise non-square icons;
 *   maxh=N adds a WM_NORMAL_HINTS max-height that the tray must override.
 */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static Display *dpy;

static Window traywindow(void) {
  Atom sel = XInternAtom(dpy, "_NET_SYSTEM_TRAY_S0", False);
  Window tray = None;
  int i;

  for (i = 0; i < 50 && !tray; i++) {
    tray = XGetSelectionOwner(dpy, sel);
    if (!tray)
      usleep(100000);
  }
  return tray;
}

static Window mkwin(const char *spec) {
  char class[256];
  const char *colon = strchr(spec, ':');
  const char *size = colon ? colon + 1 : NULL;
  const char *extra = size ? strchr(size, ':') : NULL;
  size_t len = colon ? (size_t)(colon - spec) : strlen(spec);
  int w = 24, h = 24, maxh = 0;
  Window win;
  XClassHint ch;

  if (len >= sizeof class)
    len = sizeof class - 1;
  memcpy(class, spec, len);
  class[len] = '\0';
  if (size)
    sscanf(size, "%dx%d", &w, &h);
  if (extra && !strncmp(extra + 1, "maxh=", 5))
    maxh = atoi(extra + 6);
  if (w < 1)
    w = 1;
  if (h < 1)
    h = 1;
  win = XCreateWindow(dpy, DefaultRootWindow(dpy), 0, 0, (unsigned int)w,
                      (unsigned int)h, 0, CopyFromParent, InputOutput,
                      CopyFromParent, 0, NULL);
  if (maxh > 0) {
    XSizeHints sh;

    memset(&sh, 0, sizeof sh);
    sh.flags = PMaxSize;
    sh.max_width = w;
    sh.max_height = maxh;
    XSetWMNormalHints(dpy, win, &sh);
  }
  ch.res_name = class;
  ch.res_class = class;
  XSetClassHint(dpy, win, &ch);
  XStoreName(dpy, win, class);
  return win;
}

static void dock(Window tray, Window w) {
  Atom opcode = XInternAtom(dpy, "_NET_SYSTEM_TRAY_OPCODE", False);
  XEvent ev;

  memset(&ev, 0, sizeof ev);
  ev.xclient.type = ClientMessage;
  ev.xclient.window = tray;
  ev.xclient.message_type = opcode;
  ev.xclient.format = 32;
  ev.xclient.data.l[0] = CurrentTime;
  ev.xclient.data.l[1] = 0; /* SYSTEM_TRAY_REQUEST_DOCK */
  ev.xclient.data.l[2] = (long)w;
  XSendEvent(dpy, tray, False, NoEventMask, &ev);
  XSync(dpy, False);
}

int main(int argc, char **argv) {
  int i, secs;
  Window tray;

  if (argc < 4)
    return 2;
  if (!(dpy = XOpenDisplay(argv[1])))
    return 3;
  secs = atoi(argv[2]);
  if (secs < 1)
    secs = 1;
  tray = traywindow();
  if (!tray) {
    fprintf(stderr, "no tray owner\n");
    XCloseDisplay(dpy);
    return 4;
  }
  for (i = 3; i < argc; i++) {
    Window w = mkwin(argv[i]);

    XSync(dpy, False);
    dock(tray, w);
  }
  sleep((unsigned)secs);
  XCloseDisplay(dpy);
  return 0;
}
