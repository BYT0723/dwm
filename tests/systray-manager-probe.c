/* Tray manager probe: record the tray selection owner and every MANAGER
 * ClientMessage on the root window.
 *
 * usage: systray-manager-probe <seconds>
 *
 * Prints "own <ms> <window>" whenever the _NET_SYSTEM_TRAY_S0 owner appears or
 * changes, and one "t <ms> l0..l4" line per MANAGER broadcast. The check script
 * asserts that the first broadcast is delayed until after a client had time to
 * tear down its old icon, and that dwm keeps announcing for a few seconds.
 */
#include <X11/Xlib.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static long nowms(void) {
  struct timespec ts;

  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (long)ts.tv_sec * 1000L + (long)ts.tv_nsec / 1000000L;
}

int main(int argc, char **argv) {
  Display *dpy = XOpenDisplay(NULL);
  Window root, owner = None, prev = None;
  Atom manager, sel;
  XEvent ev;
  struct pollfd pfd;
  long start, deadline;
  int seconds = argc > 1 ? atoi(argv[1]) : 6;

  if (!dpy) {
    fprintf(stderr, "cannot open display\n");
    return 1;
  }
  root = DefaultRootWindow(dpy);
  manager = XInternAtom(dpy, "MANAGER", False);
  sel = XInternAtom(dpy, "_NET_SYSTEM_TRAY_S0", False);

  XSelectInput(dpy, root, StructureNotifyMask);
  XFlush(dpy);
  printf("sel %lu\n", (unsigned long)sel);
  fflush(stdout);

  pfd.fd = ConnectionNumber(dpy);
  pfd.events = POLLIN;
  start = nowms();
  deadline = start + (long)seconds * 1000L;
  while (nowms() < deadline) {
    poll(&pfd, 1, 50);
    while (XPending(dpy)) {
      XNextEvent(dpy, &ev);
      if (ev.type != ClientMessage || ev.xclient.message_type != manager)
        continue;
      printf("t %ld l0 %ld l1 %ld l2 %ld l3 %ld l4 %ld\n", nowms() - start,
             ev.xclient.data.l[0], ev.xclient.data.l[1],
             ev.xclient.data.l[2], ev.xclient.data.l[3],
             ev.xclient.data.l[4]);
      fflush(stdout);
    }
    owner = XGetSelectionOwner(dpy, sel);
    if (owner != prev) {
      printf("own %ld %lu\n", nowms() - start, (unsigned long)owner);
      fflush(stdout);
      prev = owner;
    }
  }
  XCloseDisplay(dpy);
  return 0;
}
