/* A client that publishes only an ICCCM WM_HINTS icon_pixmap, no
 * _NET_WM_ICON, so the icon-fallback test can prove the WM_HINTS path.
 * The icon is solid magenta and the class is hintapp; with "late" it swaps
 * to a cyan icon after two seconds to test a runtime WM_HINTS change.
 *
 * Build: cc -O2 -o wmhints-icon-client wmhints-icon-client.c -lX11 */
#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static Pixmap solid(Display *dpy, Window root, int depth, unsigned long pixel) {
  Pixmap pm = XCreatePixmap(dpy, root, 16, 16, (unsigned)depth);
  GC gc = XCreateGC(dpy, pm, 0, NULL);

  XSetForeground(dpy, gc, pixel);
  XFillRectangle(dpy, pm, gc, 0, 0, 16, 16);
  XFreeGC(dpy, gc);
  return pm;
}

int main(int argc, char **argv) {
  Display *dpy = XOpenDisplay(NULL);
  int screen, late = argc > 1 && strcmp(argv[1], "late") == 0;
  Window root, win;
  XClassHint classhint;
  XWMHints hints;

  if (!dpy)
    return 1;
  screen = DefaultScreen(dpy);
  root = RootWindow(dpy, screen);
  win = XCreateSimpleWindow(dpy, root, 600, 120, 240, 120, 0,
                            BlackPixel(dpy, screen), WhitePixel(dpy, screen));
  classhint.res_name = "hintapp";
  classhint.res_class = "hintapp";
  XSetClassHint(dpy, win, &classhint);
  XStoreName(dpy, win, "hintapp");

  memset(&hints, 0, sizeof hints);
  hints.flags = IconPixmapHint | InputHint | StateHint;
  hints.icon_pixmap = solid(dpy, root, DefaultDepth(dpy, screen), 0xFF00FF);
  hints.input = True;
  hints.initial_state = NormalState;
  XSetWMHints(dpy, win, &hints);
  XMapWindow(dpy, win);
  XFlush(dpy);

  if (late) {
    sleep(2);
    hints.icon_pixmap = solid(dpy, root, DefaultDepth(dpy, screen), 0x00FFFF);
    XSetWMHints(dpy, win, &hints);
    XFlush(dpy);
  }

  for (;;)
    pause();
}
