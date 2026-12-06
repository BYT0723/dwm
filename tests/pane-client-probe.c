/* Pane dismiss probe: a plain mapped top-level client that selects
 * ButtonPressMask like a real application. Clicking its content must dismiss
 * an open systray flyout even when the client already owns the input focus,
 * and dwm must replay the press so this probe keeps seeing it.
 *
 * usage: pane-client-probe <display> <class> <title> <seconds>
 * prints "press <x> <y>" / "release" for the button pair on stdout.
 */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static volatile sig_atomic_t stop;

static void onstop(int sig) {
  (void)sig;
  stop = 1;
}

int main(int argc, char **argv) {
  Display *dpy;
  Window win;
  XClassHint ch;
  XEvent ev;
  int i, secs;

  if (argc != 5) {
    fprintf(stderr, "usage: %s <display> <class> <title> <seconds>\n", argv[0]);
    return 1;
  }
  if (!(dpy = XOpenDisplay(argv[1]))) {
    fprintf(stderr, "cannot open display %s\n", argv[1]);
    return 1;
  }
  secs = atoi(argv[4]);
  if (secs < 1)
    secs = 1;

  win = XCreateSimpleWindow(dpy, DefaultRootWindow(dpy), 40, 40, 320, 200, 0,
                            CopyFromParent, CopyFromParent);
  ch.res_name = argv[2];
  ch.res_class = argv[2];
  XSetClassHint(dpy, win, &ch);
  XStoreName(dpy, win, argv[3]);
  XSelectInput(dpy, win, ButtonPressMask | ButtonReleaseMask | ExposureMask |
                                StructureNotifyMask);
  XMapWindow(dpy, win);
  XFlush(dpy);

  signal(SIGTERM, onstop);
  signal(SIGINT, onstop);
  setvbuf(stdout, NULL, _IOLBF, 0);

  for (i = 0; i < secs * 20 && !stop; i++) {
    while (XPending(dpy)) {
      XNextEvent(dpy, &ev);
      if (ev.type == ButtonPress) {
        printf("press %d %d\n", ev.xbutton.x, ev.xbutton.y);
        fflush(stdout);
      } else if (ev.type == ButtonRelease) {
        printf("release\n");
        fflush(stdout);
      }
    }
    usleep(50000);
  }
  XCloseDisplay(dpy);
  return 0;
}
