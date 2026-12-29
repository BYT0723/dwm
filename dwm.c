/* See LICENSE file for copyright and license details.
 *
 * dynamic window manager is designed like any other X client as well. It is
 * driven through handling X events. In contrast to other X clients, a window
 * manager selects for SubstructureRedirectMask on the root window, to receive
 * events about window (dis-)appearance. Only one X connection at a time is
 * allowed to select for this event mask.
 *
 * The event handlers of dwm are organized in an array which is accessed
 * whenever a new event has been fetched. This allows event dispatching
 * in O(1) time.
 *
 * Each child of the root window is called a client, except windows which have
 * set the override_redirect flag. Clients are organized in a linked client
 * list on each monitor, the focus history is remembered through a stack list
 * on each monitor. Each client contains a bit array to indicate the tags of a
 * client.
 *
 * Keys and tagging rules are organized as arrays and defined in config.h.
 *
 * To understand everything else, start reading main().
 */
#include <X11/X.h>
#include <X11/Xatom.h>
#include <X11/Xcursor/Xcursor.h>
#include <X11/Xlib.h>
#include <X11/Xproto.h>
#include <X11/Xresource.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <locale.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>
#include <limits.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef XINERAMA
#include <X11/extensions/Xinerama.h>
#endif /* XINERAMA */
#include <X11/Xft/Xft.h>
#include <poll.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>

#include <Imlib2.h>

#include "anim.h"
#include "barparse.h"
#include "deskicon.h"
#include "drw.h"
#include "util.h"
#include "xsettings.h"

/* macros */
#define BUTTONMASK (ButtonPressMask | ButtonReleaseMask)
#define SYSTRAY_RELAYOUT_DELAY 250 /* ms before re-applying tray icon geometry */
#define CLEANMASK(mask)                                                        \
  (mask & ~(numlockmask | LockMask) &                                          \
   (ShiftMask | ControlMask | Mod1Mask | Mod2Mask | Mod3Mask | Mod4Mask |      \
    Mod5Mask))
#define INTERSECT(x, y, w, h, m)                                               \
  (MAX(0, MIN((x) + (w), (m)->wx + (m)->ww) - MAX((x), (m)->wx)) *             \
   MAX(0, MIN((y) + (h), (m)->wy + (m)->wh) - MAX((y), (m)->wy)))
#define ISVISIBLE(C) ((C->tags & C->mon->tagset[C->mon->seltags]))
#define HIDDEN(C) ((C)->hidden)
#define ISHIDDENSTATE(S) ((S) == IconicState || (S) == WithdrawnState)
#define LENGTH(X) (sizeof X / sizeof X[0])
#define MOUSEMASK (BUTTONMASK | PointerMotionMask)
#define WIDTH(X) ((X)->w + 2 * (X)->bw)
#define HEIGHT(X) ((X)->h + 2 * (X)->bw)
#define TAGMASK ((1 << LENGTH(tags)) - 1)
#define TEXTW(X) (drw_fontset_getwidth(drw, (X)) + lrpad)
#define INMON(m, x, y) \
    ((m) && \
     (x) >= (m)->mx && (x) < (m)->mx + (m)->mw && \
     (y) >= (m)->my && (y) < (m)->my + (m)->mh)

#define SYSTEM_TRAY_REQUEST_DOCK 0
#define _NET_SYSTEM_TRAY_ORIENTATION_HORZ 0

/* XEMBED messages */
#define XEMBED_EMBEDDED_NOTIFY 0
#define XEMBED_WINDOW_ACTIVATE 1
#define XEMBED_WINDOW_DEACTIVATE 2
#define XEMBED_FOCUS_IN 4
#define XEMBED_MODALITY_ON 10

#define XEMBED_MAPPED (1 << 0)

#define VERSION_MAJOR 0
#define VERSION_MINOR 0
#define XEMBED_EMBEDDED_VERSION (VERSION_MAJOR << 16) | VERSION_MINOR

/* enums */
enum { CurNormal, CurMove, CurLast }; /* cursor */
enum {
  SchemeNorm,
  SchemeSel,
  SchemeHid,
  SchemeHost,
  SchemeTabIcons,
  SchemeTagNorm,
  SchemeTagSel,
  SchemeStatus,
  SchemeSystray,
  SchemeLayout,
  SchemeEmpty,
  SchemeTooltip,
}; /* color schemes */
enum {
  NetSupported,
  NetWMName,
  NetWMIcon,
  NetWMState,
  NetWMCheck,
  NetSystemTray,
  NetSystemTrayOP,
  NetSystemTrayOrientation,
  NetSystemTrayOrientationHorz,
  NetSystemTrayVisual,
  NetSystemTrayIconSize,
  NetWMFullscreen,
  NetWMMaximizedVert,
  NetWMMaximizedHorz,
  NetWMStateDemandsAttention,
  NetWMStateHidden,
  NetActiveWindow,
  NetWMMoveResize,
  NetCloseWindow,
  NetMoveResizeWindow,
  NetRequestFrameExtents,
  NetFrameExtents,
  NetWMWindowType,
  NetWMWindowTypeDock,
  NetWMWindowTypeDialog,
  NetWMWindowTypeTooltip,
  NetWMWindowTypeSplash,
  NetWMWindowTypeUtility,
  NetWMWindowTypeNotification,
  NetWMWindowTypeMenu,
  NetClientList,
  NetWMWindowOpacity,
  NetNumberOfDesktops,
  NetCurrentDesktop,
  NetDesktopNames,
  NetWMDesktop,
  NetShowingDesktop,
  NetLast
};
/* EWMH atoms */
enum { Manager, Xembed, XembedInfo, SystrayClass, XLast }; /* Xembed atoms */
enum {
  WMProtocols,
  WMDelete,
  WMState,
  WMChangeState,
  WMTakeFocus,
  WMLast
}; /* default atoms */
enum {
  ClkHost,
  ClkTagBar,
  ClkTagLeft,
  ClkLtSymbol,
  ClkStatusText,
  ClkWinTitle,
  ClkClientWin,
  ClkTitleBar,
  ClkSystray,
  ClkRootWin,
  ClkLast
}; /* clicks */

typedef union {
  int i;
  unsigned int ui;
  float f;
  const void *v;
} Arg;

typedef struct {
  unsigned int click;
  unsigned int mask;
  unsigned int button;
  void (*func)(const Arg *arg, unsigned int event);
  const Arg arg;
} Button;

typedef struct Monitor Monitor;
typedef struct Client Client;
struct Client {
  char name[256];
  char class[256];
  char instance[256];
  float mina, maxa;
  float cfact;
  int x, y, w, h;
  int oldx, oldy, oldw, oldh;
  int sfx, sfy, sfw, sfh; /* last floating geometry, restored when leaving tiled state */
  int basew, baseh, incw, inch, maxw, maxh, minw, minh, hintsvalid;
  int bw, oldbw, basebw; /* basebw = rule-specified border, restored by arrangemon */
  unsigned int tags;
  int isfixed, isfloating, isurgent, neverfocus, oldstate, isfullscreen;
  int hidden; /* 1 = IconicState (hide) or WithdrawnState (tray hide), mirrors WM_STATE */
  unsigned int icw, ich, icon_alpha;
  Picture icon;
  /* the same icon at the tab's own size, when the bar reserves room under it
     for the selection dot; None when the two sizes agree. tabicon_size is the
     target size that picture was built for (0 = none), so a mode change can
     tell it went stale */
  unsigned int tabicw, tabich;
  Picture tabicon;
  int tabicon_size;
  /* the same icon at the titlebar's own size, for strips thinner than the
     bar-sized picture (small title_pad); None when c->icon fits.
     titleicon_size is the target size that picture was built for (0 = reuse
     c->icon, <0 = hide), so a titlebar height change can tell it went stale */
  unsigned int titleicw, titleich;
  Picture titleicon;
  int titleicon_size;
  Pixmap hspm;   /* hidden snapshot pixmap, None when absent */
  Picture hspic; /* hidden snapshot picture, None when absent */
  unsigned int hspw, hsph; /* hidden snapshot size, fits the hidden box */
  /* 1:1 staging copy of the client contents, which scaled previews sample
     instead of the window picture (see stageclient) */
  Pixmap stagepm;
  Picture stagepic;
  unsigned int stagew, stageh;
  int stagedepth;
  Client *next;
  Client *snext;
  Monitor *mon;
  Window win;   /* application window, child of frame */
  Window frame; /* reparenting frame carrying border + titlebar, None until managed */
  int ignoreunmap; /* expected UnmapNotifies to swallow (reparent/hide) */
  int rule_notitle; /* Rule override: 1 = never show a titlebar for this client */
  int notitle;  /* resolved: rule override OR motif/gtk self-decoration hints */
  int fromredock; /* tray icon: 1 = re-docked leftover of a previous dwm session */
  int folded; /* tray icon: 1 = lives in the systray fold pane, 0 = inline in the bar */
  int desktop_hidden; /* 1 = hidden by desktop mode, restored on toggle off */
};

typedef struct {
  unsigned int mod;
  KeySym keysym;
  void (*func)(const Arg *arg, unsigned int event);
  const Arg arg;
} Key;

typedef struct {
  const char *symbol;
  void (*arrange)(Monitor *);
} Layout;

/* bar layout: items are grouped into three zones (config.h) and each zone
   is filled in array order. Every status block is its own item,
   { BarStatus, StCpu }, and consecutive BarHost/BarTags/BarLayout/BarStatus
   items share one pill; { BarPillBreak, 0 } starts a new pill. BarTabs always
   starts its own pill and never joins. A status block the writer left out
   (empty panel, portrait cut) draws nothing, and a pill whose items all
   draw nothing emits no pill and no gap. */
typedef enum { BarNone, BarHost, BarTags, BarLayout, BarTabs, BarStatus, BarPillBreak } BarModule;
typedef struct {
  BarModule mod;
  int id; /* BarStatus only: the StatusBlockId drawn; other modules ignore it */
} BarItem;
/* config shorthand: ST(Cpu) is { BarStatus, StCpu }, so zones list bare
   block names once instead of repeating the St prefix per item */
#define ST(x) { BarStatus, St##x }

/* one drawn bar element, recorded as the bar is painted so clicks and hover
   resolve against exactly what is on screen instead of re-deriving it */
typedef struct {
  int x, w;
  unsigned int click;
  Arg arg;
} BarSlot;
/* Click/hover table. Every drawn element needs a slot: the fixed left zone
   (host + layout + compact tags' label + LENGTH(tags) dots = 10), its status
   cells (3), every visible tab (TAB_CELLS = 64) and the right zone's status
   blocks (up to MAX_STBLOCKS). 32 was below that worst case, so a busy tab
   row exhausted the table before the right zone was drawn and its blocks
   (weather/date/battery/...) were painted but no longer clickable. */
#define BAR_SLOTS 128

/* one drawn tab: where it sits, how wide, and which client it belongs to */
typedef struct {
  int x, w;
  Client *c;
} TabCell;
#define TAB_CELLS 64

typedef struct Pertag Pertag;
enum { PW_ITEM, PW_RUN, PW_TAG, PW_STATUS, PW_TAB };
typedef struct {
  int used, seen, kind, sub, order;
  const void *ptr;
  PillW pw;
} PillRec;
#define PILL_RECS 256
typedef struct {
  PillRec *r;
  int ghost, blank, order;
} TabEnt;
struct Monitor {
  char ltsymbol[16];
  float mfact;
  int nmaster;
  int num;
  int by;             /* bar geometry */
  BarSlot slots[BAR_SLOTS]; /* drawn bar elements, for clicks and hover */
  int nslots;
  int mx, my, mw, mh; /* screen size */
  int wx, wy, ww, wh; /* window area  */
  int gappih;         /* horizontal gap between windows */
  int gappiv;         /* vertical gap between windows */
  int gappoh;         /* horizontal outer gaps */
  int gappov;         /* vertical outer gaps */
  unsigned int seltags;
  unsigned int sellt;
  unsigned int tagset[2];
  int showbar;
  int topbar;
  int hidsel;
  int desktop_mode; /* 1 = every client on this monitor is hidden */
  int desktop_alert; /* 1 = an activation was ignored; layout shows [!] */
  int last_mouse_pos[2];
  Client *tabanim_from; /* outgoing active client during the pill transition */
  Client *tabanim_seen; /* active client at the last bar update */
  Anim tabanim;         /* eased progress of the current transition */
  unsigned int taganim_from; /* selected tag mask at the start of the transition */
  unsigned int taganim_seen; /* selected tag mask at the last bar update */
  Anim taganim;              /* eased progress of the current tag transition */
  PillRec pills[PILL_RECS];
  int pill_frame, pill_snap, status_shown, status_snap;
  uint64_t pill_now;
  Client *clients;
  Client *sel;
  Client *stack;
  Monitor *next;
  Window barwin;
  const Layout *lt[2];
  Pertag *pertag;
};

typedef struct {
  const char *class;
  const char *instance;
  const char *title;
  unsigned int tags;
  int isfloating;
  int monitor;
  int bw; /* < 0 = default borderpx, >= 0 overrides c->bw/basebw */
  int notitle; /* 1 = never show a titlebar for this client, 0 = auto-detect */
} Rule;

typedef struct Systray Systray;
struct Systray {
  Window win;    /* 32-bit mode only: the separate tray window */
  Window pane;   /* folded-icon flyout; None until the first folded dock */
  Window btn;    /* fold chevron, a child of traywin() like the icons */
  GC btn_gc;     /* chevron drawing context, owned with btn */
  Monitor *mon;  /* flat mode only: monitor whose barwin owns the tray */
  Client *icons;
  int paneopen;  /* 1 = the flyout is mapped */
};

/* function declarations */
static int activateclient(Client *c, int quiet);
static void applyrules(Client *c);
static int applysizehints(Client *c, int *x, int *y, int *w, int *h,
                          int interact);
static void applypertag(Monitor *m);
static void arrange(Monitor *m);
static void arrange_(Monitor *m, unsigned int draw);
static void arrangemon(Monitor *m);
static void attach(Client *c);
static void attachbottom(Client *c);
static void attachstack(Client *c);
static void blockrestartsignals(int block);
static void buttonpress(XEvent *e);
static void checkotherwm(void);
static void closeclient(Client *c);
static void cleanup(void);
static void cleanupmon(Monitor *mon);
static void clientmessage(XEvent *e);
static int clientwinbound(XButtonEvent *ev);
static void configure(Client *c);
static void configurenotify(XEvent *e);
static void configurerequest(XEvent *e);
static Monitor *createmon(void);
static void cyclecfact(const Arg *arg, unsigned int event);
static void cyclemfact(const Arg *arg, unsigned int event);
static void destroynotify(XEvent *e);
static void detach(Client *c);
static void detachstack(Client *c);
static Monitor *dirtomon(int dir);
static void drawbar(Monitor *m);
static void drawbars(void);
static void drawtabborder(int x, int w, Clr *s);
static PillRec *pillrec_get(Monitor *m, int kind, const void *ptr, int sub,
                            int w, int gap);
static void pillanim_reset(Monitor *m);
static int pillanim_active(void);
static int drawstatusseg(Monitor *m, int x, const BarItem *items, size_t k,
                         size_t n, int first, int last);
#if TAG_PILL_COMPACT
static int tagswidth(Monitor *m, int occ);
#endif
static int tablayout(Monitor *m, int avail, TabCell *cells, int max, int *ncells);
static int drawbarpill(Monitor *m, const BarItem *items, size_t nitems, size_t k,
                       int x, int occ, int urg);
static void tabicon_size(Client *c, int *w, int *h);
static int tabicon_get(Client *c, int scm, Picture *pic, unsigned int *w,
                       unsigned int *h);
static void tabseldot_paint(int scm, int cx, int cy, int r);
static void clrmix(Clr *dst, const Clr *a, const Clr *b, int pct);
static void drawdisc(int x, int y, int d);
static uint32_t prealpha(uint32_t p, uint32_t custom_alpha);
static void iconscale(uint32_t w, uint32_t h, uint32_t target, uint32_t *cw,
                      uint32_t *ch);
static void tabdraw(Monitor *m, int x, const TabCell *cells, int ncells, int roww);
static int titleh(Client *c);
static void updatenodecor(Client *c);
static int tabiconsize(void);
static int titleiconsize(void);
static Picture titleicon_get(Client *c, int *w, int *h);
static void createframe(Client *c);
static void placeclient(Client *c);
static void drawtitle(Client *c);
static void drawtitles(void);
static int titlebtnsat(Client *c, int x, int y);
static Client *frameclient(Window w);
static void enternotify(XEvent *e);
static void expose(XEvent *e);
static unsigned int firsttag(unsigned int set);
static void focus(Client *c);
static void focusin(XEvent *e);
static Client *focusclient(Monitor *m);
static int focusmode(Monitor *m);
static void focusmon(const Arg *arg, unsigned int event);
static void focusstack(int inc, int vis);
static void focusstackhid(const Arg *arg, unsigned int event);
static void focusstackvis(const Arg *arg, unsigned int event);
static void freestage(Client *c);
static void freeicon(Client *c);
static void freeschemes(void);
static void fullscreen(const Arg *arg, unsigned int event);
static Atom getatomprop(Client *c, Atom prop);
static int getatomlist(Client *c, Atom prop, Atom *out, int max);
static void setwmstate(Client *c, Atom state, int on);
static int hasatomprop(Client *c, Atom prop, Atom val);
static Picture geticonprop(Window w, unsigned int *icw, unsigned int *ich,
                           unsigned int alpha, int target);
static Picture loadiconimage(Imlib_Image im, unsigned int alpha, int target,
                             unsigned int *icw, unsigned int *ich);
static Picture loadiconfile(const char *path, unsigned int alpha, int target,
                            unsigned int *icw, unsigned int *ich);
static Picture getdesktopicon(Client *c, unsigned int alpha, int target,
                              unsigned int *icw, unsigned int *ich);
static Picture geticonhints(Client *c, unsigned int alpha, int target,
                            unsigned int *icw, unsigned int *ich);
static Picture geticon(Client *c, unsigned int alpha, int target,
                       unsigned int *icw, unsigned int *ich);
static int getrootptr(int *x, int *y);
static long getstate(Window w);
static long getstateprop(Window w, const char *name, long *out, long maxvals);
static unsigned int getsystraywidth();
static int systraybtnw(void);
static void systraybtncreate(void);
static void systraybtnredraw(void);
static int systraybtnvalid(void);
static int systrayfoldcount(void);
static int systrayfolded(Client *i);
static int systrayfoldrank(void);
static void systraygrabdismiss(Client *c);
static Window systrayiconparent(Client *i);
static int systrayicony(void);
static void systraypaneclose(void);
static void systraypanecreate(void);
static void systraypanelayout(int mapicons, int refresh);
static void systraypaneopen(void);
static void systraypanesync(int refresh);
static unsigned int systrayrowplace(Monitor *m, int x0, int y, int mapall,
                                    int refresh);
static unsigned int systrayrowwidth(void);
static int gettextprop(Window w, Atom atom, char *text, unsigned int size);
static void grabbuttons(Client *c, int focused);
static void grabkeys(void);
static void hide(const Arg *arg, unsigned int event);
static void hideclient(Client *c);
static void hidewin(Client *c);
static void incnmaster(const Arg *arg, unsigned int event);
static void initatoms(void);
static void initbars(void);
static void initcursors(void);
static void initevents(void);
static void initewmh(void);
static void initfonts(void);
static void initmetrics(void);
static void initschemes(void);
static void initscreen(void);
static void initreloadpipe(void);
static void keyevent(XEvent *e);
static void leavenotify(XEvent *e);
static void killclient(const Arg *arg, unsigned int event);
static void loadxrdb(void);
static void layoutmenu(const Arg *arg, unsigned int event);
static void manage(Window w, XWindowAttributes *wa, int mapped);
static void mappingnotify(XEvent *e);
static void maprequest(XEvent *e);
static void monocle(Monitor *m);
static void motionnotify(XEvent *e);
static void movemouse(const Arg *arg, unsigned int event);
static Client *nexttiled(Client *c);
static void persistenvtags(void);
static void persiststate(void);
static void pop(Client *);
static void propertynotify(XEvent *e);
static void quit(const Arg *arg, unsigned int event);
static Monitor *recttomon(int x, int y, int w, int h);
static void removesystrayicon(Client *i);
static void reloadtheme(void);
static void resize(Client *c, int x, int y, int w, int h, int interact);
static void resizebarwin(Monitor *m);
static unsigned int barwininnerw(Monitor *m);
static void resizeclient(Client *c, int x, int y, int w, int h);
static void resizemouse(const Arg *arg, unsigned int event);
static void resizerequest(XEvent *e);
static void restack(Monitor *m);
static void restack_(Monitor *m, unsigned int draw);
static void restoreclientorder(void);
static void restoreenvtags(void);
static void restorefocus(void);
static void restorestacking(void);
static void run(void);
static void runautostart(void);
static void scan(void);
static int sendevent(Window w, Atom proto, int m, long d0, long d1, long d2, long d3, long d4);
static void sendmon(Client *c, Monitor *m);
static void setclientstate(Client *c, long state);
static void setcurrentmon(Monitor *m);
static void setfocus(Client *c);
static void setfullscreen(Client *c, int fullscreen);
static void setlayout(const Arg *arg, unsigned int event);
static void setstateprop(Window w, Atom a, unsigned long *vals, int nvals);
static void settrayiconsize(Window w);
static void setup(void);
static void setframeextents(Client *c);
static void setframeextentswin(Window w, int bw, int top);
static void syncattention(Client *c);
static void clearattention(Client *c);
static void seturgent(Client *c, int urg);
static void show(const Arg *arg, unsigned int event);
static void showall(const Arg *arg, unsigned int event);
static void desktoptoggle(const Arg *arg, unsigned int event);
static void showhide(Client *c, int *rootheight);
static void showwin(Client *c);
static void sigchld(int unused);
static void sighup(int unused);
static void sigterm(int unused);
static void sigusr1(int unused);
static void spawn(const Arg *arg, unsigned int event);
static void runwindowhook(Client *c, const char *action);
static void statuspills_buildrun(Monitor *m, const BarItem *items, size_t k,
                                 size_t n);
static int runstatuswidth(Monitor *m, const BarItem *items, size_t k, size_t n);
static int barpillwidth(Monitor *m, const BarItem *items, size_t k, size_t run,
                        int occ, int *target);
static int tab_targetw;
static void statusparse(const char *text);
static int status_block_width(int i);
static int barzonewidth(Monitor *m, const BarItem *items, size_t nitems, int occ,
                        int n, int avail);
static void addslot(Monitor *m, int x, int w, unsigned int click, Arg arg);
static const BarSlot *barslotat(Monitor *m, int x);
static int tagindex(unsigned int mask);
static void drawpillcap(Clr *work, int capx, int pillw);
static int status2d_runwidth(char *s);
static void systraydock(Window w);
static int systrayredock(Window w);
static Monitor *systraytomon(Monitor *m);
static void tag(const Arg *arg, unsigned int event);
static void tagmon(const Arg *arg, unsigned int event);
static void togglebar(const Arg *arg, unsigned int event);
static void togglesystray(const Arg *arg, unsigned int event);
static void togglefloating(const Arg *arg, unsigned int event);
static void togglefloatingclient(Client *c);
static void focusmaster(const Arg *arg, unsigned int event);
static void maximize(const Arg *arg, unsigned int event);
static void switcher(const Arg *arg, unsigned int event);
static void switcherclamp(int cols, int rows);
static void switchercollect(void);
static void switchercommit(Client *c);
static void switcherdraw(void);
static void switcherhide(void);
static void switcherwin_prepare(unsigned int w, unsigned int h);
static int tagtextw(unsigned int i);
typedef const char *(*template_resolve)(const char *f, size_t *plen, void *ctx);
static void template_expand(const char *fmt, template_resolve resolve, void *ctx, char *buf, size_t len);
static const char *tab_placeholder(const char *f, size_t *plen, void *ctx);
static const char *tag_placeholder(const char *f, size_t *plen, void *ctx);
static void toggletabmode(const Arg *arg, unsigned int event);
static void toggletag(const Arg *arg, unsigned int event);
static void toggletitle(const Arg *arg, unsigned int event);
static void toggleview(const Arg *arg, unsigned int event);
static void togglewin(const Arg *arg, unsigned int event);
static void fitmonitor(Client *c);
static int trayrank(const char *class);
static void unfocus(Client *c, int setfocus);
static void unmanage(Client *c, int destroyed);
static void unmapnotify(XEvent *e);
static void updatebarpos(Monitor *m);
static void updatebars(void);
static void updateclientlist(void);
static int clientdesktop(Client *c);
static void updatecurrentdesktop(void);
static void updatedesktopnames(void);
static void updatenumberofdesktops(void);
static void updatewmdesktop(Client *c);
static int updategeom(void);
static void updateicon(Client *c);
static void updatenumlockmask(void);
static void updatesizehints(Client *c);
static void updatestatus(void);
static void updatesystray(int flag);
static void updatewindowcolors(void);
static Window traywin(void);
static void updatesystrayicongeom(Client *i, int w, int h);
static void updatesystrayiconstate(Client *i, XPropertyEvent *ev);
static int xembed_flags(Window w, long *flags);
static void updatetitle(Client *c);
static void updatewindowtype(Client *c);
static void updatewmhints(Client *c);
static void view(const Arg *arg, unsigned int event);
static Client *wintoclient(Window w);
static Monitor *wintomon(Window w);
static Client *wintosystrayicon(Window w);
static int xerror(Display *dpy, XErrorEvent *ee);
static int xerrordummy(Display *dpy, XErrorEvent *ee);
static int xerrorstart(Display *dpy, XErrorEvent *ee);
static void xinitvisual();
static void zoom(const Arg *arg, unsigned int event);

/* variables */
static const char autostartblocksh[] = "autostart_blocking.sh";
static const char autostartsh[] = "autostart.sh";
static const char broken[] = "broken";
static const char dwmdir[] = "dwm";
static const char localshare[] = ".local/share";
static char stext[1024];
#define MAX_STBLOCKS 32
static char stbuf[1024];                  /* stext with control chars filtered out */
static BarBlock stblocks[MAX_STBLOCKS];   /* visible blocks of stbuf, in draw order */
static int nstblocks;
/* bumped whenever stext changes, so statusparse() splits it once per update
   instead of once per zone measurement and again per zone draw */
static int statusgen;
static int statusparsed_gen = -1;
static char pbuf[2048];                   /* pills built from stbuf, ^PILL_OPEN .. ^PILL_CLOSE wrapped */
/* one drawn status block: where it sits and how wide, so a click maps back
   to the control-character id the writer tagged it with. poff maps the
   block to its content in the pill string for the draw pass, gap tells
   whether a pill_gap follows it in the layout, and blk is its index in
   stblocks for content scans. */
typedef struct {
  unsigned int id;
  int x, w;
  int poff;
  int blk;
} StatusCell;
static StatusCell scells[MAX_STBLOCKS];
static int nscells;
/* one drawn pill's body width, so it can be painted with the pill's own ^b
   colour before its text runs */
typedef struct {
  int w;
} StatusPill;
static StatusPill spills[MAX_STBLOCKS];
static int nspills;
static int spillidx; /* draw-time cursor into spills */
static int stpills_w;                     /* total current width of the pills */
static int stpills_tw;                    /* total settled target width */
static int statuscmdn;
static char lastbutton[] = "-";
static int screen;
static int sw, sh;      /* X display screen geometry width, height */
static int bh; /* bar geometry */
static int th = 0;        /* titlebar height (font height + 2 * title_pad when enabled, 0 when disabled) */
static int lrpad;       /* sum of left and right padding for text */
static int lpad;        /* left padding for text, equal lrpad/2  */
static int vp;          /* vertical padding for bar */
static int sp;          /* side padding for bar */
static int pillr;        /* bar pill corner radius, MIN(pill_radius, lpad) */
static int drawr;        /* effective cap radius of the pill being drawn */
static int (*xerrorxlib)(Display *, XErrorEvent *);
static unsigned int numlockmask = 0;
static void (*handler[LASTEvent])(XEvent *) = {
    [ButtonPress] = buttonpress,
    [ClientMessage] = clientmessage,
    [ConfigureRequest] = configurerequest,
    [ConfigureNotify] = configurenotify,
    [DestroyNotify] = destroynotify,
    [EnterNotify] = enternotify,
    [Expose] = expose,
    [FocusIn] = focusin,
    [KeyPress] = keyevent,
    [LeaveNotify] = leavenotify,
    [MappingNotify] = mappingnotify,
    [MapRequest] = maprequest,
    [MotionNotify] = motionnotify,
    [PropertyNotify] = propertynotify,
    [ResizeRequest] = resizerequest,
    [UnmapNotify] = unmapnotify};
static Atom wmatom[WMLast], netatom[NetLast], xatom[XLast];
static Atom motifwmhints = None;   /* _MOTIF_WM_HINTS: decorations == 0 → self-decorated */
static Atom gtkframeextents = None; /* _GTK_FRAME_EXTENTS present → GTK CSD window */
static int restart = 0;
static int running = 1;
static volatile sig_atomic_t reloadpending = 0;
static int reloadpipe[2] = {-1, -1};
static Cur *cursor[CurLast];
/* one themed resize cursor per EWMH direction (0=TL .. 7=L) */
static Cur *sizecursor[8];
static char *cursortheme = NULL;
static int cursorsize = 0;
static int cursorsdirty = 1;
static const char *sizenames[8][3] = {
  { "nw-resize", "top_left_corner", NULL },
  { "n-resize", "top_side", NULL },
  { "ne-resize", "top_right_corner", NULL },
  { "e-resize", "right_side", NULL },
  { "se-resize", "bottom_right_corner", NULL },
  { "s-resize", "bottom_side", NULL },
  { "sw-resize", "bottom_left_corner", NULL },
  { "w-resize", "left_side", NULL },
};
static const int sizeshapes[8] = {
  XC_top_left_corner, XC_top_side, XC_top_right_corner, XC_right_side,
  XC_bottom_right_corner, XC_bottom_side, XC_bottom_left_corner, XC_left_side
};
static Clr **scheme;
static Display *dpy;
static Drw *drw;
static Fnt *fonts_set;
static Fnt *fonts_stacked_set; /* small companion fontset for stacked rows, NULL on failure */
static uint64_t hovernow(void);
static void hoverpreview(Drw *d, Client *c, int x, int y, int w, int h);
static Monitor *mons, *selmon;
static Window root, wmcheckwin;

static Systray *systray = NULL;

/* A client that is still tearing down its old icon during a hot restart caches
   the new tray owner without docking if MANAGER arrives too early, and then
   ignores every later broadcast. The announce is therefore delayed until the
   clients have finished; see traymanagerarm(). */
static uint64_t traytimer = 0; /* monotonic ms deadline for the announce, 0 = idle */
static uint64_t systraytimer = 0; /* delayed relayout after a dock/open, 0 = idle */
static uint64_t baranim_next = 0; /* monotonic ms of the next animation frame */
static void traymanagerarm(void);
static void traymanagerfire(void);

static int useargb = 0;
static int flatbar = 0; /* 1 = 24-bit opaque flat bar (bar_mode == BarModeFlat
                           with a 24-bit visual): unified background, no pill
                           shapes */
static int flatborder = 0; /* flat barwin's real X border width (0 otherwise);
                              it lives inside the bar rect */
static Visual *visual;
static int depth;
static Colormap cmap;

/* configuration, allows nested code to access above variables */
#include "config.h"

static int opaqueactive = 0;
static Visual *opaquevisual;
static int opaquedepth;
static Colormap opaquecmap;
static Drw *framedrw = NULL;
static Clr **opaquescheme = NULL;
static Clr **winscheme = NULL;

/* compact tag pill internals (compiled only when TAG_PILL_COMPACT is set) */
#if TAG_PILL_COMPACT
static void tagsel(Monitor *m, int *sel, int *count);
static int tagdotr(void);
static int tagseldotr(void);
static int tagdotswidth(void);
static int tagleftw(void);
static void tagdot_state(int sel, int occ, int urg, Clr *fill, Clr *ring,
                         int *r);
static void tagdot_paint(Clr fill, Clr ring, int cx, int cy, int r);
static void taganim_update(Monitor *m, uint64_t now);
static int taganim_active(void);
static int drawtagscompact(Monitor *m, const BarItem *item, int x, int occ,
                           int urg, int first, int last);
static const char *tagcombo_placeholder(const char *f, size_t *plen, void *ctx);
#endif

/* hover preview internals (compiled only when HOVER_PREVIEWS is set) */
#if HOVER_PREVIEWS
static int hoverw;                        /* width of the hovered tab slot */
static Window toolwin = None; /* hover tooltip window */
static Drw *tooldrw = NULL;   /* drawing context for the tooltip */
static Client *hoverc = NULL; /* client the tooltip is shown for */
static int hoverarm = 0;      /* 1 = pointer resting on a tab, timer running */
static int hoverx = 0;        /* tab left edge at arm time */
static uint64_t hoverstart = 0; /* monotonic ms when the timer was armed */
static int prevpx = 0, prevpy = 0, prevw = 0, prevh = 0; /* preview area geometry */
static void freehspic(Client *c);
static void hoverfire(void);
static void hoverhide(void);
static void hovershow(Client *c, int tx);
static void hoverrefresh(void);
static void takesnapshot(Client *c);
#endif

struct Pertag {
  unsigned int curtag, prevtag;          /* current and previous tag */
  int nmasters[LENGTH(tags) + 1];        /* number of windows in master area */
  float mfacts[LENGTH(tags) + 1];        /* mfacts per tag */
  unsigned int sellts[LENGTH(tags) + 1]; /* selected layouts */
  const Layout *ltidxs[LENGTH(tags) + 1][2];    /* matrix of tags and layouts indexes  */
  int showbars[LENGTH(tags) + 1];      /* display bar for the current tag */
  int focusmaster[LENGTH(tags) + 1];   /* 1 = focusmaster (host centeredfloatingmaster, focused window centered), 2 = maximize (host monocle, all tiled stacked with gaps) */
  const Layout *fmlast[LENGTH(tags) + 1];  /* layout active before the first single-master mode; restored on leaving */
  const Layout *fslast[LENGTH(tags) + 1];  /* layout active before fullscreen() hid the bar */
  int fslast_set[LENGTH(tags) + 1];
};

/* compile-time check if all tags fit into an unsigned int bit array. */
struct NumTags {
  char limitexceeded[LENGTH(tags) > 31 ? -1 : 1];
};

/* function implementations */
void applyrules(Client *c) {
  const char *class, *instance;
  unsigned int i;
  const Rule *r;
  Monitor *m;
  XClassHint ch = {NULL, NULL};

  /* rule matching */
  c->isfloating = 0;
  c->tags = 0;
  c->rule_notitle = 0;
  c->bw = c->basebw = borderpx;
  XGetClassHint(dpy, c->win, &ch);
  class = ch.res_class ? ch.res_class : broken;
  instance = ch.res_name ? ch.res_name : broken;

  strncpy(c->class, class, sizeof(c->class) - 1);
  c->class[sizeof(c->class) - 1] = '\0';
  strncpy(c->instance, instance, sizeof(c->instance) - 1);
  c->instance[sizeof(c->instance) - 1] = '\0';

  for (i = 0; i < LENGTH(rules); i++) {
    r = &rules[i];
    if ((!r->title || strstr(c->name, r->title)) &&
        (!r->class || strstr(class, r->class)) &&
        (!r->instance || strstr(instance, r->instance))) {
      c->isfloating = r->isfloating;
      c->tags |= r->tags;
      c->rule_notitle = r->notitle;
      if (r->bw >= 0)
        c->bw = c->basebw = r->bw;
      for (m = mons; m && m->num != r->monitor; m = m->next);
      if (m)
        c->mon = m;
    }
  }
  if (ch.res_class)
    XFree(ch.res_class);
  if (ch.res_name)
    XFree(ch.res_name);
  c->tags = c->tags & TAGMASK ? c->tags & TAGMASK : c->mon->tagset[c->mon->seltags];
}

int applysizehints(Client *c, int *x, int *y, int *w, int *h, int interact) {
  int baseismin;
  Monitor *m = c->mon;
  /* frame geometry in, client hints operate on the client area only.
     Frameless clients (systray icons, frame == None) have no titlebar. */
  int dh = (c->frame != None) ? titleh(c) : 0;

  /* set minimum possible */
  *w = MAX(1, *w);
  *h = MAX(1, *h);
  if (interact) {
    if (*x > sw)
      *x = sw - WIDTH(c);
    if (*y > sh)
      *y = sh - HEIGHT(c);
    if (*x + *w + 2 * c->bw < 0)
      *x = 0;
    if (*y + *h + 2 * c->bw < 0)
      *y = 0;
  } else {
    if (*x >= m->wx + m->ww)
      *x = m->wx + m->ww - WIDTH(c);
    if (*y >= m->wy + m->wh)
      *y = m->wy + m->wh - HEIGHT(c);
    if (*x + *w + 2 * c->bw <= m->wx)
      *x = m->wx;
    if (*y + *h + 2 * c->bw <= m->wy)
      *y = m->wy;
  }
  if (*h < bh)
    *h = bh;
  if (*w < bh)
    *w = bh;
  /* strip the titlebar before honoring ICCCM hints (base/inc/min/max/aspect
     all describe the client, not the frame) */
  if (resizehints || c->isfloating || !c->mon->lt[c->mon->sellt]->arrange) {
    *h -= dh;
    *h = MAX(1, *h);
    if (!c->hintsvalid)
      updatesizehints(c);
    /* see last two sentences in ICCCM 4.1.2.3 */
    baseismin = c->basew == c->minw && c->baseh == c->minh;
    if (!baseismin) { /* temporarily remove base dimensions */
      *w -= c->basew;
      *h -= c->baseh;
    }
    /* adjust for aspect limits */
    if (c->mina > 0 && c->maxa > 0) {
      if (c->maxa < (float)*w / *h)
        *w = *h * c->maxa + 0.5;
      else if (c->mina < (float)*h / *w)
        *h = *w * c->mina + 0.5;
    }
    if (baseismin) { /* increment calculation requires this */
      *w -= c->basew;
      *h -= c->baseh;
    }
    /* adjust for increment value */
    if (c->incw)
      *w -= *w % c->incw;
    if (c->inch)
      *h -= *h % c->inch;
    /* restore base dimensions */
    *w = MAX(*w + c->basew, c->minw);
    *h = MAX(*h + c->baseh, c->minh);
    if (c->maxw)
      *w = MIN(*w, c->maxw);
    if (c->maxh)
      *h = MIN(*h, c->maxh);
    /* back to frame geometry for resizeclient()/placeclient() */
    *h += dh;
  }
  return *x != c->x || *y != c->y || *w != c->w || *h != c->h;
}

/* Paint requests for arrange_()/restack_(): focus() has already repainted the
   bar with the post-change tagset and selection, so a caller that focuses
   before arranging only asks for the parts the arrange itself invalidates.
   Window widths come from the new layout, so resized titles must be redrawn;
   the bar does not depend on client geometry and can be skipped. */
#define DRAW_BAR (1u << 0)
#define DRAW_TITLES (1u << 1)

void arrange(Monitor *m) {
  arrange_(m, DRAW_BAR | DRAW_TITLES);
}

void arrange_(Monitor *m, unsigned int draw) {
  int rootheight = 0;

  if (m)
    showhide(m->stack, &rootheight);
  else
    for (m = mons; m; m = m->next) {
      rootheight = 0;
      showhide(m->stack, &rootheight);
    }
  if (m) {
    arrangemon(m);
    restack_(m, draw);
  } else
    for (m = mons; m; m = m->next)
      arrangemon(m);
}

/* fake fullscreen (Mod+Shift+f): monocle layout with the bar hidden.
   Plain [M] and the maximize host (focusmaster == 2) are not fullscreen.
   This is distinct from c->isfullscreen (EWMH _NET_WM_STATE_FULLSCREEN). */
static int isfakefullscreen(Monitor *m) {
  return m->lt[m->sellt]->arrange == monocle &&
      m->pertag->focusmaster[m->pertag->curtag] != 2 && !m->showbar;
}

void arrangemon(Monitor *m) {
  Client *c;
  /* only fullscreen() is borderless; plain [M]
     and the maximize host (focusmaster == 2, tiled with gaps) keep borders */
  int borderless = isfakefullscreen(m);
  for (c = m->clients; c; c = c->next) {
    int target = c->basebw;
    if (c->isfullscreen)
      continue;
    if (borderless && !c->isfloating && ISVISIBLE(c) && !HIDDEN(c))
      target = 0;
    if (c->bw != target) {
      c->bw = target;
      if (c->frame != None)
        XSetWindowBorderWidth(dpy, c->frame, c->bw);
    }
  }
  strncpy(m->ltsymbol, m->lt[m->sellt]->symbol, sizeof m->ltsymbol);
  if (m->lt[m->sellt]->arrange)
    m->lt[m->sellt]->arrange(m);
}

void attach(Client *c) {
  c->next = c->mon->clients;
  c->mon->clients = c;
}

void attachbottom(Client *c) {
  Client **tc;
  c->next = NULL;
  for (tc = &c->mon->clients; *tc; tc = &(*tc)->next);
  *tc = c;
}

void attachstack(Client *c) {
  c->snext = c->mon->stack;
  c->mon->stack = c;
}

/* shared prologue when a client or its frame is clicked */
static void
focusclicked(Client *c) {
#if HOVER_PREVIEWS
  hoverhide();
#endif
  focus(c);
  restack_(selmon, 0); /* focus() already repainted */
  XAllowEvents(dpy, ReplayPointer, CurrentTime);
}

static int clientwinbound(XButtonEvent *ev) {
  unsigned int i;

  for (i = 0; i < LENGTH(buttons); i++)
    if (buttons[i].click == ClkClientWin && buttons[i].func &&
        buttons[i].button == ev->button &&
        CLEANMASK(buttons[i].mask) == CLEANMASK(ev->state))
      return 1;
  return 0;
}

void buttonpress(XEvent *e) {
  unsigned int click;
  int i, paneclick;
  const BarSlot *s;
  Arg arg = {0};
  Client *c;
  Monitor *m;
  XButtonPressedEvent *ev = &e->xbutton;

  click = ClkRootWin;
  /* focus monitor if necessary */
  if ((m = wintomon(ev->window)) && m != selmon) {
    unfocus(selmon->sel, 1);
    selmon = m;
    focus(NULL);
  }

  /* an open flyout closes on any click outside the bar. Clicks on tray icons
     never reach dwm, so interacting with the pane itself keeps it open. */
  paneclick = tray_show && systray && systray->paneopen &&
              (c = wintoclient(ev->window)) && c == selmon->sel;
  if (tray_show && systray && systray->paneopen &&
      ev->window != selmon->barwin && ev->window != systray->btn)
    systraypaneclose();
  /* the dismiss grab on the focused client caught a plain press its app would
     otherwise swallow: dismiss above, then replay it so the client keeps its
     click and focus/stacking stay untouched */
  if (paneclick && !clientwinbound(ev)) {
    XAllowEvents(dpy, ReplayPointer, CurrentTime);
    return;
  }

  if (ev->window == selmon->barwin) {
#if HOVER_PREVIEWS
    hoverhide();
#endif
    if ((s = barslotat(selmon, ev->x))) {
      click = s->click;
      arg = s->arg;
      if (click == ClkStatusText) {
        /* hand the block's control character to the click command */
        *lastbutton = '0' + ev->button;
        statuscmdn = (int)s->arg.ui;
      }
    }
  } else if ((c = wintoclient(ev->window))) {
    focusclicked(c);
    click = ClkClientWin;
  } else if ((c = frameclient(ev->window))) {
    int btn;
    focusclicked(c);
    if (titleh(c) > 0) {
      /* left-click on a titlebar button acts directly (min/max/close),
         clicks elsewhere fall through to the ClkTitleBar bindings (drag) */
      if (ev->button == Button1 && (btn = titlebtnsat(c, ev->x, ev->y)) >= 0) {
        if (btn == 0)
          hideclient(c);
        else if (btn == 1)
          togglefloatingclient(c);
        else
          killclient(NULL, KeyPressMask);
        return;
      }
      click = ClkTitleBar;
    } else {
      click = ClkClientWin;
    }
  } else if (tray_show && systray && systray->btn &&
             ev->window == systray->btn) {
    click = ClkSystray;
  } else if (ev->window == root) {
#if HOVER_PREVIEWS
    hoverhide();
#endif
  }
  /* a bar click other than the chevron also dismisses the flyout */
  if (tray_show && systray && systray->paneopen && click != ClkSystray)
    systraypaneclose();
  for (i = 0; i < LENGTH(buttons); i++)
    if (click == buttons[i].click &&
      buttons[i].func &&
      buttons[i].button == ev->button &&
      CLEANMASK(buttons[i].mask) == CLEANMASK(ev->state))
      buttons[i].func((click == ClkTagBar || click == ClkWinTitle) &&
      buttons[i].arg.i == 0 ? &arg : &buttons[i].arg, KeyPressMask);
}

/* SIGHUP/SIGTERM/SIGUSR1 are installed in setup(); execvp() resets their
   disposition to SIG_DFL. Keep them blocked across the exec and unblock only
   once the new image has installed its handlers, so a signal delivered during
   startup cannot take the default action and kill dwm before setup() runs. */
void blockrestartsignals(int block) {
  sigset_t set;

  sigemptyset(&set);
  sigaddset(&set, SIGHUP);
  sigaddset(&set, SIGTERM);
  sigaddset(&set, SIGUSR1);
  sigprocmask(block ? SIG_BLOCK : SIG_UNBLOCK, &set, NULL);
}

void checkotherwm(void) {
  xerrorxlib = XSetErrorHandler(xerrorstart);
  /* this causes an error if some other window manager is running */
  XSelectInput(dpy, DefaultRootWindow(dpy), SubstructureRedirectMask);
  XSync(dpy, False);
  XSetErrorHandler(xerror);
  XSync(dpy, False);
}

static void freeschemes(void) {
  size_t i;

  if (!scheme)
    return;
  for (i = 0; i < LENGTH(colors) + 1; i++) {
    if (!scheme[i])
      continue;
    XftColorFree(dpy, visual, cmap, &scheme[i][ColFg]);
    XftColorFree(dpy, visual, cmap, &scheme[i][ColBg]);
    XftColorFree(dpy, visual, cmap, &scheme[i][ColBorder]);
    free(scheme[i]);
  }
  if (opaquescheme) {
    for (i = 0; i < LENGTH(colors) + 1; i++)
      free(opaquescheme[i]);
    free(opaquescheme);
    opaquescheme = NULL;
  }
  winscheme = NULL;
  free(scheme);
  scheme = NULL;
}

void cleanup(void) {
  Arg a = {.ui = ~0};
  Layout foo = {"", NULL};
  Monitor *m;
  Client *ci;
  size_t i;

  view(&a, KeyPressMask);
  selmon->lt[selmon->sellt] = &foo;
  for (m = mons; m; m = m->next)
    while (m->stack)
      unmanage(m->stack, 0);
  XUngrabKey(dpy, AnyKey, AnyModifier, root);
  while (mons)
    cleanupmon(mons);

  if (tray_show && systray) {
    for (ci = systray->icons; ci; ci = ci->next)
      XReparentWindow(dpy, ci->win, root, ci->x, ci->y);
    while (systray->icons)
      removesystrayicon(systray->icons);
    if (systray->btn) {
      if (systray->btn_gc)
        XFreeGC(dpy, systray->btn_gc);
      XDestroyWindow(dpy, systray->btn);
    }
    if (systray->pane)
      XDestroyWindow(dpy, systray->pane);
    if (!flatbar) {
      XUnmapWindow(dpy, systray->win);
      XDestroyWindow(dpy, systray->win);
    }
    free(systray);
  }

  for (i = 0; i < CurLast; i++)
    drw_cur_free(drw, cursor[i]);
  for (i = 0; i < 8; i++)
    drw_cur_free(drw, sizecursor[i]);
  free(cursortheme);
  freeschemes();
#if HOVER_PREVIEWS
  if (toolwin != None) {
    /* tooldrw shares fonts_set with drw (hovershow swaps it in and back);
       don't let drw_free release it twice. Its scheme pointer aliased one of
       the Clr arrays just freed, but drw_free() never touches scheme */
    tooldrw->fonts = NULL;
    drw_free(tooldrw);
    XDestroyWindow(dpy, toolwin);
  }
#endif
  XDestroyWindow(dpy, wmcheckwin);
  if (framedrw) {
    framedrw->fonts = NULL;
    drw_free(framedrw);
    framedrw = NULL;
  }
  drw_free(drw);
  drw_fontset_free(fonts_stacked_set);
  XSync(dpy, False);
  XSetInputFocus(dpy, PointerRoot, RevertToPointerRoot, CurrentTime);
  XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
}

void cleanupmon(Monitor *mon) {
  Monitor *m;
  Client *ci;

  if (mon == mons)
    mons = mons->next;
  else {
    for (m = mons; m && m->next != mon; m = m->next);
    if (!m)
      return;
    m->next = mon->next;
  }
  /* flat mode: this barwin is the tray selection owner and the parent of
     every icon, and an explicit destroy takes those child windows down with
     it (the save set only protects on connection close, not on a parent
     destroy). Hand the icons back to root and drop ownership first, so the
     next updatesystray() re-adopts them on a surviving barwin instead of
     leaving dead icon windows and a dangling systray->mon behind. */
  if (flatbar && systray && systray->mon == mon) {
    for (ci = systray->icons; ci; ci = ci->next)
      if (!ci->folded)
        XReparentWindow(dpy, ci->win, root, ci->x, ci->y);
    systray->mon = NULL;
  }
  XUnmapWindow(dpy, mon->barwin);
  XDestroyWindow(dpy, mon->barwin);
  free(mon->pertag);
  free(mon);
}

void clientmessage(XEvent *e) {
  XClientMessageEvent *cme = &e->xclient;
  Client *c = wintoclient(cme->window);

  if (tray_show && cme->window == traywin() &&
      cme->message_type == netatom[NetSystemTrayOP]) {
    /* add systray icons */
    if (cme->data.l[1] == SYSTEM_TRAY_REQUEST_DOCK)
      systraydock(cme->data.l[2]);
    return;
  }

  if (!c) {
    /* _NET_REQUEST_FRAME_EXTENTS targets not-yet-mapped windows (EWMH 4.5).
       Rules and self-decoration hints cannot be resolved before manage, so
       answer with the config defaults; the spec allows imperfect estimates. */
    if (cme->message_type == netatom[NetRequestFrameExtents])
      setframeextentswin(cme->window, borderpx, title_show ? th : 0);
    return;
  }
  if (cme->message_type == netatom[NetWMState]) {
    if (cme->data.l[1] == netatom[NetWMFullscreen] ||
        cme->data.l[2] == netatom[NetWMFullscreen])
      setfullscreen(c, (cme->data.l[0] == 1 /* _NET_WM_STATE_ADD    */
                        || (cme->data.l[0] == 2 /* _NET_WM_STATE_TOGGLE */ &&
                            !c->isfullscreen)));
    else if (cme->data.l[1] == netatom[NetWMMaximizedVert] ||
             cme->data.l[2] == netatom[NetWMMaximizedVert] ||
             cme->data.l[1] == netatom[NetWMMaximizedHorz] ||
             cme->data.l[2] == netatom[NetWMMaximizedHorz])
      /* CSD "maximize" uses the same transition as the titlebar button:
         ADD/REMOVE/TOGGLE all mean "press maximize once". */
      togglefloatingclient(c);
  } else if (cme->message_type == wmatom[WMChangeState]) {
    if (cme->data.l[0] == IconicState)
      hideclient(c);
  } else if (cme->message_type == netatom[NetCloseWindow]) {
    /* EWMH close: close the target without stealing focus, so it also
       works for hidden clients and clients on other tags/monitors */
    closeclient(c);
  } else if (cme->message_type == netatom[NetRequestFrameExtents]) {
    setframeextents(c);
  } else if (cme->message_type == netatom[NetMoveResizeWindow]) {
    /* EWMH programmatic move/resize: data.l[0] = gravity + flags
       (bit8/9/10/11 = x/y/w/h present), then x, y, width, height.
       Treated exactly as a ConfigureRequest (NorthWest gravity):
       floating clients move, tiled ones keep layout geometry. */
    XEvent rq;
    XConfigureRequestEvent *rev = &rq.xconfigurerequest;
    long gf = cme->data.l[0];
    memset(&rq, 0, sizeof rq);
    rev->type = ConfigureRequest;
    rev->window = cme->window;
    rev->value_mask = ((gf & (1 << 8)) ? CWX : 0) |
                      ((gf & (1 << 9)) ? CWY : 0) |
                      ((gf & (1 << 10)) ? CWWidth : 0) |
                      ((gf & (1 << 11)) ? CWHeight : 0);
    rev->x = cme->data.l[1];
    rev->y = cme->data.l[2];
    rev->width = cme->data.l[3];
    rev->height = cme->data.l[4];
    configurerequest(&rq);
    /* configurerequest pre-writes c->x/y, so resize()'s change check can
       come back clean with the frame still at the old spot; sync the
       screen whenever a position was requested. c->w/h are hints-clean
       here: resize() snapped them, or they were never touched. */
    if ((gf & ((1 << 8) | (1 << 9))) &&
        !c->isfullscreen && ISVISIBLE(c) &&
        (c->isfloating || !selmon->lt[selmon->sellt]->arrange))
      resizeclient(c, c->x, c->y, c->w, c->h);
  } else if (cme->message_type == netatom[NetWMMoveResize]) {
    /* CSD drag: the client draws its own titlebar and asks the WM to
       move/resize. data.l[2]: 8 = move, 0-7 = resize, others ignored. */
    long dir = cme->data.l[2];
    if (c->isfullscreen || (dir != 8 && (dir < 0 || dir > 7)))
      return;
    /* movemouse/resizemouse act on selmon->sel, so focus first */
    if (c != selmon->sel)
      focus(c);
    if (selmon->sel != c)
      return;
    if (dir == 8)
      movemouse(NULL, KeyPressMask);
    else {
      Arg a = {.i = (int)dir };
      resizemouse(&a, KeyPressMask);
    }
  } else if (cme->message_type == netatom[NetActiveWindow]) {
    /* desktop mode owns the monitor: keep the wallpaper up, but leave a
       visible trace instead of silently swallowing the request */
    if (c->mon->desktop_mode) {
      if (!c->mon->desktop_alert) {
        c->mon->desktop_alert = 1;
        drawbars();
      }
      return;
    }
    if (policy_jump_on_activate) {
      if (c != selmon->sel)
        activateclient(c, 0);
    } else if (c != selmon->sel && !c->isurgent) {
      seturgent(c, 1);
    }
  }
}

void configure(Client *c) {
  XConfigureEvent ce;
  int dh = titleh(c);

  /* report the client's visible geometry inside its frame */
  ce.type = ConfigureNotify;
  ce.display = dpy;
  ce.event = c->win;
  ce.window = c->win;
  ce.x = c->x;
  ce.y = c->y + dh;
  ce.width = c->w;
  ce.height = MAX(c->h - dh, 1);
  ce.border_width = 0;
  ce.above = None;
  ce.override_redirect = False;
  XSendEvent(dpy, c->win, False, StructureNotifyMask, (XEvent *)&ce);
}

void configurenotify(XEvent *e) {
  Monitor *m;
  Client *c;
  XConfigureEvent *ev = &e->xconfigure;
  int dirty;

  /* TODO: updategeom handling sucks, needs to be simplified */
  if (ev->window == root) {
    dirty = (sw != ev->width || sh != ev->height);
    sw = ev->width;
    sh = ev->height;
    if (updategeom() || dirty) {
      drw_resize(drw, sw, bh);
      updatebars();
      for (m = mons; m; m = m->next) {
        for (c = m->clients; c; c = c->next)
          if (c->isfullscreen)
            resizeclient(c, m->mx, m->my, m->mw, m->mh);
        resizebarwin(m);
      }
      focus(NULL);
      arrange(NULL);
    }
  }
}

void configurerequest(XEvent *e) {
  Client *c;
  Monitor *m;
  XConfigureRequestEvent *ev = &e->xconfigurerequest;
  XWindowChanges wc;

  if ((c = wintoclient(ev->window))) {
    if (c->isfullscreen) {
      configure(c);
    } else if (ev->value_mask & CWBorderWidth) {
      /* the frame owns the border; the client stays borderless */
      if (c->frame != None) {
        c->bw = ev->border_width;
        XSetWindowBorderWidth(dpy, c->frame, c->bw);
        setframeextents(c);
      }
    } else if (c->isfloating || !c->mon->lt[c->mon->sellt]->arrange) {
      m = c->mon;
      if (ev->value_mask & CWX) {
        c->oldx = c->x;
        c->x = ev->x;
      }
      if (ev->value_mask & CWY) {
        c->oldy = c->y;
        c->y = ev->y - titleh(c);
      }
      if (ev->value_mask & CWWidth) {
        c->oldw = c->w;
        c->w = ev->width;
      }
      if (ev->value_mask & CWHeight) {
        c->oldh = c->h;
        c->h = ev->height + titleh(c);
      }
      if (c->isfloating && !c->isfullscreen)
        fitmonitor(c);
      if ((c->x + c->w) > m->mx + m->mw && c->isfloating)
        c->x = m->mx + (m->mw / 2 - WIDTH(c) / 2); /* center in x direction */
      if ((c->y + c->h) > m->my + m->mh && c->isfloating)
        c->y = m->my + (m->mh / 2 - HEIGHT(c) / 2); /* center in y direction */
      if ((ev->value_mask & (CWX | CWY)) &&
          !(ev->value_mask & (CWWidth | CWHeight)))
        configure(c);
      if (ISVISIBLE(c)) {
        int nx = c->x, ny = c->y, nw = c->w, nh = c->h;

        /* c->* already hold the request above, so resize() would compare the
           request with itself, report "no change" and skip resizeclient(),
           dropping the client's size request (e.g. scrcpy after a device
           rotation).  Apply the hints and push the frame unconditionally. */
        applysizehints(c, &nx, &ny, &nw, &nh, 0);
        resizeclient(c, nx, ny, nw, nh);
      }
    } else
      configure(c);
  } else if (!frameclient(ev->window)) {
    wc.x = ev->x;
    wc.y = ev->y;
    wc.width = ev->width;
    wc.height = ev->height;
    wc.border_width = ev->border_width;
    wc.sibling = ev->above;
    wc.stack_mode = ev->detail;
    XConfigureWindow(dpy, ev->window, ev->value_mask, &wc);
  }
  XSync(dpy, False);
}

Monitor *createmon(void) {
  Monitor *m;
  unsigned int i;

  m = ecalloc(1, sizeof(Monitor));
  m->tagset[0] = m->tagset[1] = 1;
  m->mfact = mfact;
  m->nmaster = nmaster;
  m->showbar = showbar;
  m->topbar = topbar;
  m->pill_snap = 1;
  m->gappih = gappih;
  m->gappiv = gappiv;
  m->gappoh = gappoh;
  m->gappov = gappov;
  m->lt[0] = &layouts[0];
  m->lt[1] = &layouts[1 % LENGTH(layouts)];
  strncpy(m->ltsymbol, layouts[0].symbol, sizeof m->ltsymbol);
  m->pertag = ecalloc(1, sizeof(Pertag));
  m->pertag->curtag = m->pertag->prevtag = 1;

  for (i = 0; i <= LENGTH(tags); i++) {
    m->pertag->nmasters[i] = m->nmaster;
    m->pertag->mfacts[i] = m->mfact;

    m->pertag->ltidxs[i][0] = m->lt[0];
    m->pertag->ltidxs[i][1] = m->lt[1];
    m->pertag->sellts[i] = m->sellt;

    m->pertag->showbars[i] = m->showbar;
    m->pertag->focusmaster[i] = 0;
    m->pertag->fmlast[i] = NULL;
  }

  return m;
}

void destroynotify(XEvent *e) {
  Client *c;
  XDestroyWindowEvent *ev = &e->xdestroywindow;

  if (frameclient(ev->window))
    return; /* our own frame teardown, ignore */
  if ((c = wintoclient(ev->window))) {
#if HOVER_PREVIEWS
    if (c == hoverc)
      hoverhide();
#endif
    unmanage(c, 1);
  } else if (tray_show && (c = wintosystrayicon(ev->window))) {
    removesystrayicon(c);
    /* a removal shifts every icon after it left; force an Expose so moved
       icons repaint (composited ARGB bridges like SysTray-X otherwise keep
       showing the parent background while staying interactive) */
    updatesystray(3);
  }
  if (selmon->sel && !selmon->sel->neverfocus)
    setfocus(selmon->sel);
}

void detach(Client *c) {
  Client **tc;

  if (!c || !c->mon)
    return;
  for (tc = &c->mon->clients; *tc && *tc != c; tc = &(*tc)->next)
    ;
  if (*tc)
    *tc = c->next;
}

void detachstack(Client *c) {
  Client **tc, *t;

  if (!c || !c->mon)
    return;
  for (tc = &c->mon->stack; *tc && *tc != c; tc = &(*tc)->snext)
    ;
  if (!*tc)
    return;
  *tc = c->snext;

  if (c == c->mon->sel) {
    for (t = c->mon->stack; t && !ISVISIBLE(t); t = t->snext)
      ;
    c->mon->sel = t;
  }
}

Monitor *dirtomon(int dir) {
  Monitor *m = NULL;

  if (dir > 0) {
    if (!(m = selmon->next))
      m = mons;
  } else if (selmon == mons)
    for (m = mons; m->next; m = m->next)
      ;
  else
    for (m = mons; m->next != selmon; m = m->next)
      ;
  return m;
}

/* border-colored outline around a rounded-cap tab spanning [x, x + w):
   caps get the arc-following border, the flat middle gets top/bottom
   lines. The outline reads the ColBorder channel of scheme s; pass NULL
   to keep the caller's current scheme (tabs use their own scheme). */
static void drawtabborder(int x, int w, Clr *s) {
  Clr *prev = drw->scheme;

  if (bar_borderpx <= 0 || bar_borderpx >= bh || w <= 0)
    return;
  if (s && s != prev)
    drw_setscheme(drw, s);
  if (drawr > 0 && w > 2 * drawr) {
    drw_rounded_border(drw, x, 0, bh, drawr, RoundedLeft, bar_borderpx);
    drw_rounded_border(drw, x + w - drawr, 0, bh, drawr, RoundedRight, bar_borderpx);
    drw_rect_border(drw, x + drawr, 0, w - 2 * drawr, bar_borderpx);
    drw_rect_border(drw, x + drawr, bh - bar_borderpx, w - 2 * drawr, bar_borderpx);
  } else {
    drw_rect_border(drw, x, 0, w, bar_borderpx);
    drw_rect_border(drw, x, bh - bar_borderpx, w, bar_borderpx);
    drw_rect_border(drw, x, 0, bar_borderpx, bh);
    drw_rect_border(drw, x + w - bar_borderpx, 0, bar_borderpx, bh);
  }
  drw_setscheme(drw, prev);
}

/* append a drawn bar element; this table is what clicks and hover consult */
static void addslot(Monitor *m, int x, int w, unsigned int click, Arg arg) {
  if (!w || m->nslots >= BAR_SLOTS)
    return;
  m->slots[m->nslots].x = x;
  m->slots[m->nslots].w = w;
  m->slots[m->nslots].click = click;
  m->slots[m->nslots].arg = arg;
  m->nslots++;
}

/* drawn element under x, NULL on empty bar space */
static const BarSlot *barslotat(Monitor *m, int x) {
  int i;

  for (i = 0; i < m->nslots; i++)
    if (x >= m->slots[i].x && x < m->slots[i].x + m->slots[i].w)
      return &m->slots[i];
  return NULL;
}

/* BarHost, BarTags, BarLayout and single status blocks are joinable:
   consecutive ones share one pill. BarPillBreak, BarTabs and BarNone all end
   the run. Returns how many items starting at k form that pill (1 for a lone
   item). */
static int barjoinable(BarModule mod) {
  return mod == BarHost || mod == BarTags || mod == BarLayout || mod == BarStatus;
}

static size_t pillrun(const BarItem *items, size_t nitems, size_t k) {
  size_t run = 0;

  while (k + run < nitems && barjoinable(items[k + run].mod))
    run++;
  return run ? run : 1;
}

/* duration for pill width transitions: flatbar and pill_anim_ms == 0 snap */
static int pillms(void) {
  return (flatbar || !pill_anim_ms) ? 0 : (int)pill_anim_ms;
}

/* fetch/update the animated width record for one drawable bar segment.
   callers pass the segment's settled target width and preceding gap; the
   returned record's pw.cur / pw.gap_cur drive the current frame layout. */
static PillRec *pillrec_find(Monitor *m, int kind, const void *ptr, int sub) {
  int i;

  for (i = 0; i < PILL_RECS; i++)
    if (m->pills[i].used && m->pills[i].kind == kind &&
        m->pills[i].ptr == ptr && m->pills[i].sub == sub)
      return &m->pills[i];
  return NULL;
}

static int pillrec_isstatus(const PillRec *r) {
  return r->kind == PW_STATUS ||
         (r->kind == PW_RUN && ((const BarItem *)r->ptr)->mod == BarStatus);
}

static PillRec *pillrec_update(Monitor *m, PillRec *r, int w, int gap) {
  int snap = m->pill_snap || (m->status_snap && pillrec_isstatus(r));
  int ms = snap ? 0 : pillms();

  r->seen = m->pill_frame;
  pillw_set(&r->pw, w, gap, m->pill_now, (unsigned int)ms,
            r->kind == PW_STATUS ? status_snap_delta : 0);
  pillw_update(&r->pw, m->pill_now);
  if (pillw_running(&r->pw) && ms &&
      (!baranim_next || baranim_next <= m->pill_now))
    baranim_next = m->pill_now + ANIM_FRAME_MS;
  return r;
}

static PillRec *pillrec_get(Monitor *m, int kind, const void *ptr, int sub,
                            int w, int gap) {
  PillRec *r = pillrec_find(m, kind, ptr, sub);
  int i;

  if (!r) {
    for (i = 0; i < PILL_RECS && m->pills[i].used; i++)
      ;
    if (i >= PILL_RECS)
      return &m->pills[0];
    r = &m->pills[i];
    r->used = 1;
    r->kind = kind;
    r->ptr = ptr;
    r->sub = sub;
    pillw_snap(&r->pw, 0, 0);
  }
  return pillrec_update(m, r, w, gap);
}

/* forget all animated widths and snap the next draw to its targets */
static void pillanim_reset(Monitor *m) {
  int i;

  for (i = 0; i < PILL_RECS; i++) {
    m->pills[i].used = 0;
    m->pills[i].seen = 0;
  }
  m->pill_frame = 0;
  m->pill_now = 0;
  m->pill_snap = 1;
}

/* tag view switches snap pill widths (and stop the focus crossfade): the
   tag dots still ease on their own tag_anim_ms clock */
static void pillview_reset(Monitor *m) {
  m->tabanim_from = NULL;
  m->tabanim_seen = NULL;
  anim_stop(&m->tabanim);
  pillanim_reset(m);
}

static int pillanim_active(void) {
  Monitor *m;
  int i;

  for (m = mons; m; m = m->next)
    if (m->showbar)
      for (i = 0; i < PILL_RECS; i++)
        if (m->pills[i].used && pillw_running(&m->pills[i].pw))
          return 1;
  return 0;
}

#if !TAG_PILL_COMPACT
/* 1 if tag i draws: all tags, or occupied/selected when vacant tags hide */
static int tagvisible(Monitor *m, int occ, int i) {
  return !policy_hide_vacant_tags || occ & 1 << i ||
         m->tagset[m->seltags] & 1 << i;
}
#endif

#if TAG_PILL_COMPACT
/* width of the visible tags */
static int tagswidth(Monitor *m, int occ) {
  (void)m;
  (void)occ;
  /* the left cell always reserves the widest tag text, so switching tags
     never moves the pill (nor anything after it) */
  return tagleftw() + tagdotswidth();
}
#endif

/* animated current width of one BarTags item; *target receives its settled
   width. Compact tags keep a fixed width; full tags animate each visible tag
   cell and keep shrinking cells for tags that just disappeared. */
static int tagitemwidth(Monitor *m, const BarItem *item, int occ, int *target) {
#if TAG_PILL_COMPACT
  int tw = tagswidth(m, occ);
  PillRec *r = pillrec_get(m, PW_ITEM, item, 0, tw, 0);

  if (target)
    *target = tw;
  return r->pw.cur;
#else
  int i, w = 0, tw = 0;

  for (i = 0; i < (int)LENGTH(tags); i++) {
    int vis = tagvisible(m, occ, i), vw = vis ? tagtextw((unsigned int)i) : 0;
    PillRec *r = pillrec_get(m, PW_TAG, item, i, vw, 0);

    w += r->pw.cur;
    tw += vw;
  }
  if (target)
    *target = tw;
  return w;
#endif
}

/* Paint the pill's left cap at x. pillr <= lpad by construction (setup
   clamps it), so the text inset is always lpad: the rounded cap covers the
   first pillr pixels and a square fill extends it to lpad, keeping the fill
   clear of the corner. Call with the pill's text scheme already set; the
   strip uses its background. Unlike drawpillcap, this paints no body
   (tags/layout runs fill their own background). */
static void drawleftcap(int x) {
  drw_rounded(drw, x, 0, bh, drawr, RoundedLeft);
  if (lpad > drawr)
    drw_rect(drw, x + drawr, 0, (unsigned int)(lpad - drawr), bh, 1, 1);
}

#if TAG_PILL_COMPACT
/* selected-tag state for the Compact tags pill: sel is the lowest selected
   tag, count how many are selected (multi view shows the combo label) */
static void tagsel(Monitor *m, int *sel, int *count) {
  unsigned int mask = m->tagset[m->seltags];
  int i, n = 0;

  *sel = tagindex(mask);
  for (i = 0; i < (int)LENGTH(tags); i++)
    if (mask & 1u << i)
      n++;
  *count = n;
}

/* dot radius clamped to the bar height, the single source for dot geometry */
static int tagdotr(void) {
  return MAX(1, MIN((int)tag_dot_radius, bh / 2 - 1));
}

/* selected-dot radius: lives in the same pitch cell as a normal dot, so the
   pill never moves with selection; clamped clear of neighbours (1px) and of
   the right cap (the trailing pad keeps lpad past it when last) */
static int tagseldotr(void) {
  int r = tagdotr(), pitch = 2 * r + (int)tag_dot_gap;

  return MAX(1, MIN((int)tag_sel_dot_radius,
                    MIN(pitch - r - 1, MIN(lpad + r - (int)tag_dot_gap / 2, bh / 2 - 1))));
}

/* fixed width of the Compact dot row: symmetric lpad plus one diameter per
   tag at gap pitch, so occupancy never moves the pill. The trailing pad
   carries an extra pillr: when this run is last the right cap eats exactly
   that, so the dots keep the same clearance in every case */
static int tagdotswidth(void) {
  int n = (int)LENGTH(tags), d = 2 * tagdotr();

  if (n <= 0)
    return 0;
  return lpad + n * d + (n - 1) * (int)tag_dot_gap + lpad + pillr;
}

/* fixed width of the Compact left cell: the widest of every tag text under
   the tag_text template and the combo label at full count, so switching
   tags (or in and out of multi view) never moves the pill */
static int tagleftw(void) {
  int i, w = 0;
  char combo[64];
  unsigned int full = (unsigned int)LENGTH(tags);

  template_expand(tag_combo_text, tagcombo_placeholder, &full, combo, sizeof(combo));
  w = TEXTW(combo);
  for (i = 0; i < (int)LENGTH(tags); i++)
    w = MAX(w, tagtextw((unsigned int)i));
  return w;
}
#endif

/* a filled dot in the given fill colour; both tag and tab dots share it,
   drw_rounded paints in ColBg so a scratch scheme carries the fill */
static void dotfill_paint(int scm, Clr fill, int cx, int cy, int r) {
  Clr *work = scheme[LENGTH(colors)];

  if (r <= 0)
    return;
  drw_setscheme(drw, work);
  work[ColBg] = fill;
  drawdisc(cx - r, cy - r, 2 * r);
  drw_setscheme(drw, scheme[scm]);
}

#if TAG_PILL_COMPACT
/* empty-dot radius, 0 means draw nothing; clamped like tagdotr */
static int tagemptydotr(void) {
  return MAX(0, MIN((int)tag_empty_dot_radius, bh / 2 - 1));
}

/* the fill, ring and radius of one Compact tag dot in its settled state:
   selected = SEL blue big dot, urgent = SEL blue dot with a NORM fg ring,
   occupied = NORM fg dot, empty = tiny NORM fg dot. ring equals fill when
   the state has no ring, so the painter can skip drawing it */
static void tagdot_state(int sel, int occ, int urg, Clr *fill, Clr *ring,
                         int *r) {
  if (sel) {
    *fill = scheme[SchemeTagSel][ColBg];
    *ring = *fill;
    *r = tagseldotr();
  } else if (urg) {
    *fill = scheme[SchemeTagSel][ColBg];
    *ring = scheme[SchemeTagNorm][ColFg];
    *r = tagdotr();
  } else {
    *fill = scheme[SchemeTagNorm][ColFg];
    *ring = *fill;
    *r = occ ? tagdotr() : tagemptydotr();
  }
}

/* paint one tag dot with an explicit fill and ring, so the transition can
   blend both colours and the radius between the old and new states */
static void tagdot_paint(Clr fill, Clr ring, int cx, int cy, int r) {
  Clr *work = scheme[LENGTH(colors)];

  if (r <= 0)
    return;
  drw_setscheme(drw, work);
  work[ColBg] = fill;
  work[ColFg] = ring;
  drawdisc(cx - r, cy - r, 2 * r);
  if (ring.pixel != fill.pixel)
    drw_circle_empty(drw, cx, cy, r);
  drw_setscheme(drw, scheme[SchemeTagNorm]);
}

/* the Compact tags pill from x on: the selected tag's [icon name] on the left
   (the cell always reserves the widest tag/combo text; the combo label when
   several tags are selected) and a fixed row of status dots on the right
   (tiny dot = empty, NORM filled = occupied, SEL filled bigger = selected,
   filled + ring = urgent). Dots keep fixed geometry and each one is
   clickable like a full tag; last shortens the dot zone for the right cap
   the way drawlayout() does. Returns the new x. */
static int drawtagscompact(Monitor *m, const BarItem *item, int x, int occ, int urg, int first, int last) {
  unsigned int selmask = m->tagset[m->seltags];
  unsigned int oldmask = m->taganim_from ? m->taganim_from : selmask;
  int pct = m->taganim_from ? m->taganim.pct : ANIM_SCALE;
  int gx = x, n = (int)LENGTH(tags), r = tagdotr(), d = 2 * r;
  int gap = (int)tag_dot_gap, pitch = d + gap;
  int cw = tagitemwidth(m, item, occ, NULL), reserve = last ? MIN(drawr, cw) : 0;
  int visw = cw - reserve;
  int zone = tagdotswidth(), zw = zone - reserve;
  int sel, nsel, multi, i, dx, cy = bh / 2, lw = tagleftw();

  if (visw <= 0)
    return x;
  drw_clip(drw, x, 0, (unsigned int)visw, bh);
  tagsel(m, &sel, &nsel);
  multi = nsel > 1;
  drw_setscheme(drw, scheme[SchemeTagSel]);
  if (!multi && sel >= 0) {
    char text[64];
    int cap = first && drawr > 0;

    template_expand(tag_text, tag_placeholder, &sel, text, sizeof(text));
    if (cap)
      drawleftcap(x);
    /* the left segment is the peek target: press-hold hides, release restores */
    addslot(m, x, lw, ClkTagLeft, (Arg){0});
    /* the full cell is filled so short names leave blank Sel background;
       the text stays left-aligned at the same x for every tag */
    x = drw_text(drw, x, 0, (unsigned int)lw, bh, lpad, text, urg & 1 << sel, cap);
  } else {
    /* multi-select: the combo label in the full cell, so the reserved width
       reads as intentional; inverts when any viewed tag is urgent */
    char text[64];
    int cap = first && drawr > 0;
    int minv = (urg & selmask) != 0;
    unsigned int cn = (unsigned int)nsel;

    template_expand(tag_combo_text, tagcombo_placeholder, &cn, text, sizeof(text));
    if (cap)
      drawleftcap(x);
    /* multi-select shares the same peek target as the single-tag cell */
    addslot(m, x, lw, ClkTagLeft, (Arg){0});
    x = drw_text(drw, x, 0, (unsigned int)lw, bh, lpad, text, minv, cap);
  }

  dx = x;
  drw_setscheme(drw, scheme[SchemeTagNorm]);
  drw_rect(drw, dx, 0, (unsigned int)zw, bh, 1, 1);
  for (i = 0; i < n; i++) {
    /* every dot is centred in its pitch cell, so a larger selected dot
       never moves its neighbours or the pill */
    int cx = dx + lpad + i * pitch + pitch / 2;
    int x0 = i ? dx + lpad + i * pitch - gap / 2 : dx;
    int x1 = (i == n - 1) ? dx + zw + reserve
                          : dx + lpad + (i + 1) * pitch - gap / 2;

    {
      int bit = 1 << i, oldsel = oldmask & bit, newsel = selmask & bit;
      Clr fill, ring;
      int dotr;

      if (oldsel != newsel && pct < ANIM_SCALE) {
        Clr f0, f1, r0, r1;
        int r0i, r1i;

        tagdot_state(oldsel != 0, occ & bit, urg & bit, &f0, &r0, &r0i);
        tagdot_state(newsel != 0, occ & bit, urg & bit, &f1, &r1, &r1i);
        clrmix(&fill, &f0, &f1, pct);
        clrmix(&ring, &r0, &r1, pct);
        dotr = anim_mix(r0i, r1i, pct);
      } else
        tagdot_state(newsel != 0, occ & bit, urg & bit, &fill, &ring, &dotr);
      tagdot_paint(fill, ring, cx, cy, dotr);
    }
    addslot(m, x0, x1 - x0, ClkTagBar, (Arg){.ui = 1 << i});
  }
  /* the pill tail is the NORM dot zone, so the right cap drawbarpill appends
     uses its background */
  drw_setscheme(drw, scheme[SchemeTagNorm]);
  drw_unclip(drw);
  return gx + cw - reserve;
}
#endif

/* the visible tags from x on. first draws the pill's left cap and keeps the
   first run clear of it; last shortens the final run so the right cap fits
   inside its padding, the way drawlayout() does. Returns the new x. */
static int drawtags(Monitor *m, const BarItem *item, int x, int occ, int urg,
                    int first, int last) {
#if TAG_PILL_COMPACT
  return drawtagscompact(m, item, x, occ, urg, first, last);
#else
  int cw[LENGTH(tags)], tw[LENGTH(tags)];
  int i, c, lastidx = -1, firstidx = -1, total = 0, start = x;

  for (i = 0; i < (int)LENGTH(tags); i++) {
    int t = tagvisible(m, occ, i) ? tagtextw((unsigned int)i) : 0;
    PillRec *r = pillrec_get(m, PW_TAG, item, i, t, 0);

    cw[i] = r->pw.cur;
    tw[i] = t;
    if (cw[i] > 0) {
      if (firstidx < 0)
        firstidx = i;
      lastidx = i;
      total += cw[i];
    }
  }
  if (total <= 0)
    return x;
  for (i = 0; i < (int)LENGTH(tags); i++) {
    char text[64];
    int skip, tx, reserve;

    c = cw[i];
    if (c <= 0)
      continue;
    template_expand(tag_text, tag_placeholder, &i, text, sizeof(text));
    reserve = (last && i == lastidx) ? MIN(drawr, c) : 0;
    drw_setscheme(drw, scheme[m->tagset[m->seltags] & 1 << i ? SchemeTagSel : SchemeTagNorm]);
    tx = x;
    if (c - reserve > 0) {
      drw_clip(drw, x, 0, (unsigned int)(c - reserve), bh);
      if (first && i == firstidx && drawr > 0) {
        drawleftcap(x);
        skip = 1;
      } else
        skip = 0;
      x += drw_text(drw, x, 0, (unsigned int)MAX(MAX(tw[i], c) - reserve, 0), bh,
                    lpad, text, urg & 1 << i, skip);
      drw_unclip(drw);
    }
    x = tx + c - reserve;
    addslot(m, tx, c, ClkTagBar, (Arg){.ui = 1 << i});
  }
  return start + total - (last ? MIN(drawr, cw[lastidx]) : 0);
#endif
}

/* the layout symbol from x on; first draws the left cap, last leaves room for
   the right one. Returns the new x. */
static int drawstrpill(Monitor *m, const BarItem *item, int x, int first,
                       int last, int scm, const char *text,
                       unsigned int click) {
  int tw = TEXTW(text), cw, reserve, skip, visw;

  cw = pillrec_get(m, PW_ITEM, item, 0, tw, 0)->pw.cur;
  if (cw <= 0)
    return x;
  reserve = last ? MIN(drawr, cw) : 0;
  visw = cw - reserve;
  skip = first && drawr > 0;
  drw_setscheme(drw, scheme[scm]);
  if (visw > 0) {
    drw_clip(drw, x, 0, (unsigned int)visw, bh);
    if (skip)
      drawleftcap(x);
    addslot(m, x, cw, click, (Arg){0});
    drw_text(drw, x, 0, (unsigned int)MAX(MAX(tw, cw) - reserve, 0), bh, lpad,
             text, 0, skip);
    drw_unclip(drw);
  }
  return x + visw;
}

/* the layout slot doubles as the desktop-mode indicator */
static const char *desktoplsymbol(Monitor *m) {
  if (!m->desktop_mode)
    return m->ltsymbol;
  return m->desktop_alert ? desktop_alert_symbol : desktop_symbol;
}

static int drawlayout(Monitor *m, const BarItem *item, int x, int first,
                      int last) {
  return drawstrpill(m, item, x, first, last, SchemeLayout, desktoplsymbol(m),
                     ClkLtSymbol);
}

/* the host symbol from x on; first draws the left cap, last leaves room for
   the right one. Returns the new x. */
static int drawhost(Monitor *m, const BarItem *item, int x, int first,
                    int last) {
  return drawstrpill(m, item, x, first, last, SchemeHost, host, ClkHost);
}

/* animated current and settled target width of one bar item; status groups
   advance *ng over the consecutive BarStatus items they draw as one pane. */
static int baritemwidth(Monitor *m, const BarItem *items, size_t k, size_t run,
                        int occ, size_t *ng, int *target) {
  const BarItem *item = &items[k];
  int cw = 0, tw = 0;

  *ng = 1;
  if (item->mod == BarHost) {
    tw = TEXTW(host);
    cw = pillrec_get(m, PW_ITEM, item, 0, tw, 0)->pw.cur;
  } else if (item->mod == BarTags) {
    cw = tagitemwidth(m, item, occ, &tw);
  } else if (item->mod == BarLayout) {
    tw = TEXTW(desktoplsymbol(m));
    cw = pillrec_get(m, PW_ITEM, item, 0, tw, 0)->pw.cur;
  } else if (item->mod == BarStatus) {
    size_t g = 1;

    while (k + g < run && items[k + g].mod == BarStatus)
      g++;
    *ng = g;
    if (m == selmon) {
      cw = runstatuswidth(m, items, k, g);
      tw = stpills_tw;
    }
  }
  if (target)
    *target = tw;
  return cw;
}

/* draw the pill formed by the items [k, k + pillrun(k)): host, tags, layout
   and status blocks join into one pill with shared outer caps and one
   outline. Consecutive BarStatus items draw as one joined segment; first/last
   land on the visible segments so absent blocks never steal a cap. Returns
   the new x. */
static int drawbarpill(Monitor *m, const BarItem *items, size_t nitems, size_t k,
                       int x, int occ, int urg) {
  int cw[PILL_RECS], tgt[PILL_RECS];
  size_t glen[PILL_RECS];
  size_t run = pillrun(items, nitems, k), j, g, o;
  int gx = x, first = !flatbar, appendcap = 0, total = 0;
  int lastj = -1;

  if (run > PILL_RECS)
    run = PILL_RECS;
  statusparse(stext);
  for (j = 0; j < run; j += g) {
    cw[j] = baritemwidth(m, items, k + j, run, occ, &g, &tgt[j]);
    if (j + g > run)
      g = run - j;
    glen[j] = g;
    for (o = 1; o < g; o++)
      glen[j + o] = 0;
    total += cw[j];
    if (cw[j] > 0)
      lastj = (int)j;
  }
  drawr = 0;
  if (!flatbar && pillr > 0 && total > 2 * pillr && lastj >= 0) {
    if (items[k + lastj].mod == BarStatus || cw[lastj] >= pillr)
      drawr = pillr;
  }

  for (j = 0; j < run; j += g) {
    int before = x, last = 1;

    g = glen[j] ? glen[j] : 1;
    if (cw[j] <= 0)
      continue;
    for (o = j + g; o < run; o++)
      if (cw[o] > 0) {
        last = 0;
        break;
      }
    last = flatbar ? 0 : last;

    if (items[k + j].mod == BarTags) {
      x = drawtags(m, &items[k + j], x, occ, urg, first, last);
      if (last)
        appendcap = 1;
    } else if (items[k + j].mod == BarHost) {
      x = drawhost(m, &items[k + j], x, first, last);
      if (last)
        appendcap = 1;
    } else if (items[k + j].mod == BarLayout) {
      x = drawlayout(m, &items[k + j], x, first, last);
      if (last)
        appendcap = 1;
    } else {
      x = drawstatusseg(m, x, items, k + j, g, first, last);
    }
    if (x > before)
      first = 0;
  }

  if (x > gx && !flatbar) {
    /* host/tags/layout shorten their last run for the cap; a trailing status
       segment already painted its own cap over its last runs */
    if (appendcap && drawr > 0)
      x += drw_rounded(drw, x, 0, bh, drawr, RoundedRight);
    drawtabborder(gx, x - gx, scheme[SchemeStatus]);
  }
  return x;
}

/* current and settled target width of one pill run: host, tags, layout and
   the present status blocks. */
static int barpillwidth(Monitor *m, const BarItem *items, size_t k, size_t run,
                        int occ, int *target) {
  size_t j = 0, g;
  int w = 0, tw = 0;

  while (j < run) {
    int t = 0;

    w += baritemwidth(m, items, k + j, run, occ, &g, &t);
    tw += t;
    j += g;
  }
  if (target)
    *target = tw;
  return w;
}

/* gap before a zone item: animates from the old gap to the target gap while
   the item appears or disappears, and the first target-drawn item has none. */
static int zonerungap(Monitor *m, const BarItem *item, int present,
                      int *tfirst) {
  int gap = present ? (*tfirst ? 0 : (int)pill_gap) : 0;

  if (present)
    *tfirst = 0;
  return pillrec_get(m, PW_RUN, item, 0, 0, gap)->pw.gap_cur;
}

/* width a zone takes, counting the gaps between its pills; avail is the
   room elastic tabs may stretch into (0 outside the center zone) */
static int barzonewidth(Monitor *m, const BarItem *items, size_t nitems,
                        int occ, int n, int avail) {
  size_t k, run;
  int w = 0, tfirst = 1;

  (void)n;
  for (k = 0; k < nitems; k += run) {
    if (items[k].mod == BarPillBreak) {
      run = 1;
      continue; /* separator: no pill, no gap (consecutive breaks collapse) */
    }
    run = pillrun(items, nitems, k);
    if (barjoinable(items[k].mod)) {
      int tw, rw = barpillwidth(m, items, k, run, occ, &tw);

      w += zonerungap(m, &items[k], tw > 0, &tfirst);
      w += rw;
    } else if (items[k].mod == BarTabs) {
      int row = tablayout(m, avail, NULL, 0, NULL);

      w += zonerungap(m, &items[k], tab_targetw > 0, &tfirst);
      w += row;
    } else { /* BarNone: an intentionally empty slot */
      w += zonerungap(m, &items[k], 1, &tfirst);
    }
  }
  return w;
}

/* the zone lists a monitor uses: portrait (wh > ww) has its own set, so the
   layout can differ per orientation without a marker in the status text */
typedef struct {
  const BarItem *left, *center, *right;
  size_t nleft, ncenter, nright;
} BarZones;

static BarZones barzones(Monitor *m) {
  BarZones z;

  if (m->wh > m->ww) {
    z.left = bar_left_portrait;
    z.nleft = LENGTH(bar_left_portrait);
    z.center = bar_center_portrait;
    z.ncenter = LENGTH(bar_center_portrait);
    z.right = bar_right_portrait;
    z.nright = LENGTH(bar_right_portrait);
  } else {
    z.left = bar_left;
    z.nleft = LENGTH(bar_left);
    z.center = bar_center;
    z.ncenter = LENGTH(bar_center);
    z.right = bar_right;
    z.nright = LENGTH(bar_right);
  }
  return z;
}

/* draw one zone left to right and record its slots; tabs take width w */
static int drawzone(Monitor *m, const BarItem *items, size_t nitems, int x,
                    int avail, int occ, int urg, int n) {
  size_t k, run;
  int tfirst = 1;

  (void)n;
  for (k = 0; k < nitems; k += run) {
    int cw, tw, gap;

    if (items[k].mod == BarPillBreak) {
      run = 1;
      continue; /* separator: no pill, no gap */
    }
    run = pillrun(items, nitems, k);
    if (barjoinable(items[k].mod)) {
      cw = barpillwidth(m, items, k, run, occ, &tw);
      gap = zonerungap(m, &items[k], tw > 0, &tfirst);
      x += gap;
      if (cw > 0)
        x = drawbarpill(m, items, nitems, k, x, occ, urg);
      continue;
    }
    if (items[k].mod == BarTabs) {
      TabCell cells[TAB_CELLS];
      int nc = 0, roww = tablayout(m, avail, cells, TAB_CELLS, &nc);

      gap = zonerungap(m, &items[k], tab_targetw > 0, &tfirst);
      x += gap;
      if (roww > 0) {
        if (nc > 0 || tab_mode == TabModeIcons)
          tabdraw(m, x, cells, nc, roww);
        x += roww;
      }
      continue;
    }
    /* BarNone: an intentionally empty slot (BarStatus is joinable and always
       drawn by drawbarpill above, never reaches here) */
    x += zonerungap(m, &items[k], 1, &tfirst);
  }
  return x;
}

static void tabanim_update(Monitor *m, uint64_t now) {
  if (!pill_anim_ms ||
      (tab_mode != TabModeIconTitleActive &&
       !(tab_mode == TabModeIcons && tab_mark == TabMarkStroke))) {
    m->tabanim_from = NULL;
    anim_stop(&m->tabanim);
    m->tabanim_seen = m->sel;
    return;
  }
  if (m->tabanim_seen != m->sel) {
    if (m->tabanim_seen && m->sel) {
      m->tabanim_from = m->tabanim_seen;
      anim_start(&m->tabanim, now, pill_anim_ms);
      baranim_next = now + MIN(ANIM_FRAME_MS, (uint64_t)pill_anim_ms);
    } else {
      m->tabanim_from = NULL;
      anim_stop(&m->tabanim);
    }
    m->tabanim_seen = m->sel;
  }
  if (m->tabanim_from) {
    anim_update(&m->tabanim, now);
    if (!anim_running(&m->tabanim))
      m->tabanim_from = NULL;
  } else
    anim_stop(&m->tabanim);
}

static int tabanim_active(void) {
  Monitor *m;

  for (m = mons; m; m = m->next)
    if (m->showbar && m->tabanim_from)
      return 1;
  return 0;
}

#if TAG_PILL_COMPACT
static void taganim_update(Monitor *m, uint64_t now) {
  unsigned int mask = m->tagset[m->seltags];

  if (!tag_anim_ms) {
    m->taganim_from = 0;
    anim_stop(&m->taganim);
    m->taganim_seen = mask;
    return;
  }
  if (m->taganim_seen != mask) {
    if (m->taganim_seen && mask) {
      m->taganim_from = m->taganim_seen;
      anim_start(&m->taganim, now, tag_anim_ms);
      baranim_next = now + MIN(ANIM_FRAME_MS, (uint64_t)tag_anim_ms);
    } else {
      m->taganim_from = 0;
      anim_stop(&m->taganim);
    }
    m->taganim_seen = mask;
  }
  if (m->taganim_from) {
    anim_update(&m->taganim, now);
    if (!anim_running(&m->taganim))
      m->taganim_from = 0;
  } else
    anim_stop(&m->taganim);
}

static int taganim_active(void) {
  Monitor *m;

  for (m = mons; m; m = m->next)
    if (m->showbar && m->taganim_from)
      return 1;
  return 0;
}
#endif

static int baranim_active(void) {
#if TAG_PILL_COMPACT
  if (taganim_active())
    return 1;
#endif
  if (pillanim_active())
    return 1;
  return tabanim_active();
}

void drawbar(Monitor *m) {
  int leftw, centerw, centerx, rightw, barw, stw = 0, n = 0, rgap = 0;
  BarZones zones;
  unsigned int occ = 0, urg = 0;
  Client *c;

  if (!m->showbar)
    return;

  /* status moves to the newly selected monitor with its width unchanged: snap
     it instead of animating it in from zero */
  m->status_snap = m == selmon && !m->status_shown;
  m->status_shown = m == selmon;

  {
    uint64_t now = hovernow();

    m->pill_frame++;
    m->pill_now = now;
    tabanim_update(m, now);
#if TAG_PILL_COMPACT
    taganim_update(m, now);
#endif
  }
  if (tray_show && m == systraytomon(m)) {
    unsigned int tw = getsystraywidth();
    unsigned int inner = barwininnerw(m);

    stw = (int)(tw > inner ? inner : tw);
  }

  drw_setscheme(drw, scheme[flatbar ? SchemeSystray : SchemeEmpty]);
  drw_rect(drw, 0, 0, m->ww, bh, 1, 1);
  resizebarwin(m);

  for (c = m->clients; c; c = c->next) {
    if (ISVISIBLE(c))
      n++;
    occ |= c->tags;
    if (c->isurgent)
      urg |= c->tags;
  }

  /* three zones inside the bar window: left from the start, right from the
     end (systray reserved), center in the middle. The center zone is sized to
     its own content and then centred on the monitor's middle, not on the bar
     window's: the window stops at the systray, so window centring would sit
     half a systray left of the monitor's middle. */
  zones = barzones(m);
  barw = barwininnerw(m) > (unsigned int)stw
             ? (int)(barwininnerw(m) - (unsigned int)stw)
             : 1;
  leftw = barzonewidth(m, zones.left, zones.nleft, occ, n, 0);
  if (leftw > barw)
    leftw = barw;
  /* Argb separate systray window: keep one pill_gap of empty bar background
     between the right zone and the tray, the same gap pills keep between
     each other (the tray's own X border then reads as the next pill's
     outline). Flat mode needs none: its icons already start pill_gap past
     the bar content inside the same window. */
  if (!flatbar && stw)
    rgap = (int)pill_gap;
  if (rgap > barw - leftw)
    rgap = barw - leftw;
  rightw = barzonewidth(m, zones.right, zones.nright, occ, n, 0);
  if (rightw > barw - leftw - rgap)
    rightw = barw - leftw - rgap;
  {
    int centeravail = barw - leftw - rightw - rgap;

    if (centeravail < 0)
      centeravail = 0;
    centerw = barzonewidth(m, zones.center, zones.ncenter, occ, n,
                           centeravail);
    if (centerw > centeravail)
      centerw = centeravail;
    if (centerw < 0)
      centerw = 0;
    /* centred on the monitor while there is slack, but never over a side zone:
       a middle that is as wide as the gap can only fill that gap */
    centerx = bar_centerx(barw, stw, leftw, rightw + rgap, centerw);
    m->nslots = 0;
    drawzone(m, zones.left, zones.nleft, 0, 0, occ, urg, n);
    drawzone(m, zones.center, zones.ncenter, centerx, centeravail, occ, urg, n);
    drawzone(m, zones.right, zones.nright, barw - rightw - rgap, 0, occ, urg, n);
  }

  {
    int i;

    for (i = 0; i < PILL_RECS; i++)
      if (m->pills[i].used && m->pills[i].seen != m->pill_frame)
        m->pills[i].used = 0;
    m->pill_snap = 0;
    m->status_snap = 0;
  }
#if HOVER_PREVIEWS
  if (hoverc) {
    const BarSlot *hs = NULL;
    int i;

    for (i = 0; i < m->nslots; i++)
      if (m->slots[i].click == ClkWinTitle && m->slots[i].arg.v == hoverc) {
        hs = &m->slots[i];
        break;
      }
    if (!hs)
      hoverhide();
    else if (hs->x != hoverx || hs->w != hoverw) {
      hoverx = hs->x;
      hoverw = hs->w;
      if (!hoverarm)
        hoverhide(); /* shown tooltip: dismiss instead of moving stale */
    }
  }
#endif
  drw_map(drw, m->barwin, 0, 0,
          m->ww > (unsigned int)stw ? m->ww - (unsigned int)stw : 1, bh);
}

void drawbars(void) {
  Monitor *m;

  for (m = mons; m; m = m->next)
    drawbar(m);

  if (tray_show && !tray_pinning)
    updatesystray(0);
}

/* vertical space the titlebar takes inside c's frame, 0 when disabled/hidden.
   c->x/y/w/h always describe the FRAME; the client lives at (0, titleh). */
int titleh(Client *c) {
  if (!title_show || !c || c->isfullscreen || c->notitle)
    return 0;
  if (title_hide_fullscreen && !c->isfloating && isfakefullscreen(c->mon))
    return 0;
  return th;
}

/* 1 if the client asked for no window-manager decorations via Motif hints */
static int motifnodecor(Window w) {
  Atom actual;
  int fmt;
  unsigned long n, extra;
  unsigned char *p = NULL;
  long *m;
  int nodecor = 0;

  if (motifwmhints == None)
    return 0;
  if (XGetWindowProperty(dpy, w, motifwmhints, 0, 5, False, AnyPropertyType,
                         &actual, &fmt, &n, &extra, &p) != Success ||
      !p || fmt != 32 || n < 3)
    goto out;
  m = (long *)p;
  nodecor = ((m[0] & 2L) && m[2] == 0); /* MWM_HINTS_DECORATIONS && decorations == 0 */
out:
  if (p)
    XFree(p);
  return nodecor;
}

/* 1 if the client advertises GTK client-side decorations */
static int hasgtkcsd(Window w) {
  Atom actual;
  int fmt;
  unsigned long n, extra;
  unsigned char *p = NULL;
  int found = 0;

  if (gtkframeextents == None)
    return 0;
  if (XGetWindowProperty(dpy, w, gtkframeextents, 0, 4, False, AnyPropertyType,
                         &actual, &fmt, &n, &extra, &p) != Success || !p)
    goto out;
  found = (n > 0);
out:
  if (p)
    XFree(p);
  return found;
}

/* resolve c->notitle from the rule override and live self-decoration hints */
void updatenodecor(Client *c) {
  if (c->rule_notitle) {
    c->notitle = 1;
    return;
  }
  c->notitle = 0;
  if (motifnodecor(c->win) || hasgtkcsd(c->win))
    c->notitle = 1;
}

/* create c->frame, reparent c->win into it and place it below the title area.
   The frame owns the border (c->bw); the client border is forced to 0. */
void createframe(Client *c) {
  XSetWindowAttributes wa = {
    .override_redirect = False,
    .background_pixel = 0,
    .border_pixel = winscheme[SchemeNorm][ColBorder].pixel,
    .colormap = opaquecmap,
    .event_mask = ButtonPressMask | ExposureMask | EnterWindowMask |
                  LeaveWindowMask | SubstructureRedirectMask |
                  SubstructureNotifyMask,
  };
  XClassHint ch = {"dwm", "dwm"};
  XWindowChanges wc;

  c->frame = XCreateWindow(dpy, root, c->x, c->y, c->w, c->h, c->bw,
    opaquedepth, InputOutput, opaquevisual,
    CWBackPixel | CWBorderPixel | CWColormap | CWEventMask, &wa);
  XDefineCursor(dpy, c->frame, cursor[CurNormal]->cursor);
  XSetClassHint(dpy, c->frame, &ch);
  c->ignoreunmap++;
  /* keep the client alive if the frame dies with us (quit/hot-restart) */
  XAddToSaveSet(dpy, c->win);
  XReparentWindow(dpy, c->win, c->frame, 0, titleh(c));
  wc.border_width = 0;
  XConfigureWindow(dpy, c->win, CWBorderWidth, &wc);
  placeclient(c);
}

/* (re)position c->win inside c->frame below the title area */
void placeclient(Client *c) {
  int dh = titleh(c);

  XMoveResizeWindow(dpy, c->win, 0, dh, c->w, MAX(c->h - dh, 1));
}

/* publish the frame extents (left, right, top, bottom) on a client window
   so CSD clients can align shadows and hit areas to our decorations */
void setframeextentswin(Window w, int bw, int top) {
  long ext[4] = { bw, bw, bw + top, bw };

  XChangeProperty(dpy, w, netatom[NetFrameExtents], XA_CARDINAL, 32,
                  PropModeReplace, (unsigned char *)ext, 4);
}

void setframeextents(Client *c) {
  if (!c)
    return;
  setframeextentswin(c->win, c->bw, titleh(c));
}

/* title_btns is configured in config.h; index 0 = minimize, 1 = maximize, 2 = close */
#define NTITLEBTNS (LENGTH(title_btns))

/* index of the titlebar button at frame-relative (x, y), -1 for none */
int titlebtnsat(Client *c, int x, int y) {
  int btnw;

  if (!c || titleh(c) <= 0 || y >= th)
    return -1;
  btnw = NTITLEBTNS * th;
  if (c->w < btnw + lrpad || x < c->w - btnw)
    return -1;
  return MIN((x - (c->w - btnw)) / th, (int)NTITLEBTNS - 1);
}

/* draw the title + buttons onto c->frame's top strip.
   The icon (if shown) stays at the left; title layout follows
   title_align (0 = left, 1 = true center of the full strip width,
   2 = right against the button area). */
void drawtitle(Client *c) {
  int scm, i, btnw, titlew, bx, lp, tx, txtw, hasicon, iconw;
  int iiw, iih;
  Picture ipic;
  char text[256];
  Drw *td = drw;

  if (!c || c->frame == None || titleh(c) <= 0)
    return;
  if (!ISVISIBLE(c) || HIDDEN(c))
    return;
  if (opaqueactive) {
    if (!framedrw) {
      framedrw = drw_create(dpy, screen, root, sw, (unsigned int)MAX(th, 1),
                            opaquevisual, opaquedepth, opaquecmap);
      drw_setfontset(framedrw, fonts_set);
    }
    td = framedrw;
  }
  scm = (c == c->mon->sel) ? SchemeSel : SchemeNorm;
  updateicon(c);
  drw_setscheme(td, winscheme[scm]);
  btnw = (c->w >= (int)(NTITLEBTNS * th + lrpad)) ? NTITLEBTNS * th : 0;
  titlew = c->w - btnw;
  template_expand(title_text, tab_placeholder, c, text, sizeof(text));
  txtw = drw_fontset_getwidth(td, text);
  ipic = titleicon_get(c, &iiw, &iih);
  hasicon = title_show_icon && ipic != None && titlew >= iiw + ICONSPACING + (int)lrpad;
  iconw = hasicon ? iiw + ICONSPACING : 0;
  if (title_align == 2)
    tx = MAX((int)lpad + iconw, titlew - txtw);
  else if (title_align == 1)
    tx = MAX((int)lpad + iconw, (c->w - txtw) / 2);
  else
    tx = lpad + iconw;

  drw_text(td, 0, 0, titlew, th, tx, text, 0, 0);
  if (hasicon)
    drw_pic(td, (int)lpad, (th - iih) / 2, (unsigned int)iiw, (unsigned int)iih, ipic);
  for (i = 0; i < (int)NTITLEBTNS && btnw; i++) {
    bx = titlew + i * th;
    lp = MAX((th - (int)drw_fontset_getwidth(td, title_btns[i])) / 2, 0);
    drw_text(td, bx, 0, th, th, lp, title_btns[i], 0, 0);
  }
  drw_map(td, c->frame, 0, 0, c->w, th);
}

void drawtitles(void) {
  Monitor *m;
  Client *c;

  if (th <= 0)
    return;
  for (m = mons; m; m = m->next)
    for (c = m->clients; c; c = c->next)
      if (ISVISIBLE(c) && !HIDDEN(c))
        drawtitle(c);
}

Client *frameclient(Window w) {
  Monitor *m;
  Client *c;

  if (w == None)
    return NULL;
  for (m = mons; m; m = m->next)
    for (c = m->clients; c; c = c->next)
      if (c->frame != None && c->frame == w)
        return c;
  return NULL;
}

/* 1 if s is an "#RRGGBB" color string */
static int ishexcolor(const char *s) {
  int i;

  if (!s || s[0] != '#' || strnlen(s, 8) != 7)
    return 0;
  for (i = 1; i < 7; i++)
    if (!isxdigit((unsigned char)s[i]))
      return 0;
  return 1;
}

/* Paint a pill's body and its left cap in the colours that are current once
   the pill's own leading codes (the writer's ^b pane background) have been
   applied, so cap, body and text match. The cap corner is cleared first so
   the bar background shows through outside the arc. */
static void drawpillcap(Clr *work, int capx, int pillw) {
  if (capx < 0)
    return;
  drw_setscheme(drw, work);
  if (pillw > 0)
    drw_rect(drw, capx, 0, (unsigned int)pillw, bh, 1, 1);
  if (drawr > 0) {
    drw_setscheme(drw, scheme[SchemeEmpty]);
    drw_rect(drw, capx, 0, drawr, bh, 1, 0);
    drw_setscheme(drw, work);
    drw_rounded(drw, capx, 0, bh, drawr, RoundedLeft);
  }
}

/* 1 if the drawn cell's block carries a ^s^ row break and stacking is on */
static int cell_stacked(int ci) {
  int off, end, save, top, bot, found;

  if (ci < 0 || ci >= nscells || !stacked_rows || !fonts_stacked_set)
    return 0;
  off = stblocks[scells[ci].blk].off;
  end = stblocks[scells[ci].blk].end;
  save = stbuf[end];
  stbuf[end] = '\0';
  found = bar_rowsplit(stbuf + off, &top, &bot);
  stbuf[end] = (char)save;
  return found;
}

/* paint a stacked cell's full-height body strip once, with the colours in
   force at its first text run (like drawpillcap for the pill itself). When
   the cell opens the pill its left cap already paints [rowx0, pillr): start
   after the cap so the rounded corner survives. */
static void rowfill(int ci, int rowx0, int pillstart) {
  int bw = scells[ci].w;
  int fx = rowx0;

  if (pillstart >= 0 && rowx0 == pillstart && drawr > 0) {
    if (bw <= drawr)
      return;
    fx += drawr;
    bw -= drawr;
  }
  if (bw > 0)
    drw_rect(drw, fx, 0, (unsigned int)bw, (unsigned int)bh, 1, 1);
}

/* interpreter state for one drawstatusseg run: the open pill's pending cap
   plus the stacked-cell tracker. x/text flow stays in the caller so the
   ^-code loop keeps its pointer-reset shape. */
typedef struct {
  Clr *work;
  Clr pillbase[3];
  int capx, pillw, pillprologue;
  int ci, row, ry, rh, pillstart, rowx0, needfill, origin;
} SegState;

/* reset a pill's base colours to the configured status colours; ^d restores
   to this, the pill's own leading ^b refines it */
static void seg_reset_pillbase(SegState *s) {
  s->pillbase[ColFg] = scheme[SchemeStatus][ColFg];
  s->pillbase[ColBg] = scheme[SchemeStatus][ColBg];
  s->pillbase[ColBorder] = scheme[SchemeStatus][ColBorder];
}

/* paint the pending left cap with the pill's first run */
static void seg_flush_cap(SegState *s) {
  if (s->capx >= 0) {
    drw_unclip(drw);
    drawpillcap(s->work, s->capx, s->pillw);
    s->pillprologue = 0;
    s->capx = -1;
  }
}

/* clip drawing to the current status cell's animated content width */
static void seg_cellclip(SegState *s) {
  if (s->ci >= 0 && s->ci < nscells && scells[s->ci].w > 0)
    drw_clip(drw, s->origin + scells[s->ci].x, 0,
             (unsigned int)scells[s->ci].w, bh);
  else
    drw_unclip(drw);
}

/* level x to the stacked cell's layout width; caller guards rowx0/ci >= 0 */
static void seg_level_x(int *x, SegState *s) {
  int fix = s->rowx0 + scells[s->ci].w;

  if (*x < fix)
    *x = fix;
  s->rowx0 = -1;
  s->needfill = 0;
}

/* draw consecutive status items [k, k + n) as one joined segment of the
   open pill and record a slot per drawn block so a click resolves to that
   block's INDEX; returns the x after the segment. Only the selected monitor
   carries status. first draws the pill's left cap (with the segment's own
   leading colours, like a lone status pill); last paints the right cap over
   the last runs. The run outline is always the caller's: a middle segment
   draws neither cap, so tags, layout and status flow across blocks in one
   shared pill. A segment whose blocks are all absent draws nothing. */
static int drawstatusseg(Monitor *m, int x, const BarItem *items, size_t k,
                         size_t n, int first, int last) {
  int i, w, roww;
  short iscode = 0;
  /* 1 = the next text run draws right after a PILL_OPEN cap, so its left
     padding must be skipped to keep the rounded corner visible */
  int skip_pad = 0;
  char *text;
  SegState s;

  s.work = scheme[LENGTH(colors)];
  s.capx = -1;   /* pending left cap of the open pill, -1 when none */
  s.pillw = 0;   /* its body width, from the layout pass */
  s.pillprologue = 0; /* 1 while the pill's leading codes are applied */
  s.ci = -1;     /* drawn cell the parse pointer sits in, -1 before the first */
  s.row = 0;     /* 1 while drawing the bottom row of a stacked cell */
  s.ry = 0, s.rh = bh; /* text geometry: full height, or one half when stacked */
  s.pillstart = -1; /* x where the open pill started, -1 when unknown */
  s.rowx0 = -1;  /* block start of the open stacked cell, -1 when none */
  s.needfill = 0; /* 1 while the open stacked cell's body strip is unpainted */

  if (m != selmon)
    return x;

  /* one shared parse for drawing and click resolution: stbuf holds the
     visible text (control characters dropped), stblocks the block ids, and
     pbuf the segment's blocks with cap markers injected */
  statusparse(stext);
  statuspills_buildrun(m, items, k, n);
  if (pbuf[0] == '\0')
    return x; /* every block absent: no segment, no gap */
  text = pbuf;

  /* width of the segment; kept apart from `w`, which the interpreter reuses */
  roww = stpills_w;
  s.origin = x;

  /* draw on the working scheme, reset to the configured status colours so
     ^c/^b from an earlier pill or the previous frame cannot leak */
  drw_setscheme(drw, s.work);
  s.work[ColFg] = scheme[SchemeStatus][ColFg];
  s.work[ColBg] = scheme[SchemeStatus][ColBg];
  s.work[ColBorder] = scheme[SchemeStatus][ColBorder];
  seg_reset_pillbase(&s);

  /* process status text */
  i = -1;
  while (text[++i]) {
    if (text[i] == '^' && !iscode) {
      iscode = 1;

      text[i] = '\0';
      if (strlen(text) > 0) {
        seg_flush_cap(&s);
        seg_cellclip(&s);
        if (s.needfill && s.rowx0 >= 0 && s.ci >= 0) {
          rowfill(s.ci, s.rowx0, s.pillstart);
          s.needfill = 0;
        }
        w = TEXTW(text);
        if (s.ci < 0 || (s.ci < nscells && scells[s.ci].w > 0))
          drw_text(drw, x, s.ry, w, s.rh, lpad, text, 0, skip_pad);
        skip_pad = 0;
        x += w;
      }

      /* process code; stop at the closing '^' or at the end of the
       * string (an unterminated code must not read past the buffer) */
      while (text[++i] && text[i] != '^') {
        if (text[i] == 'c' || text[i] == 'b') {
          char buf[8];
          int n = 0, isbg = (text[i] == 'b');
          while (n < 7 && (text + i + 1)[n] && (text + i + 1)[n] != '^')
            n++;
          memcpy(buf, (char *)text + i + 1, n);
          buf[n] = '\0';
          if (ishexcolor(buf)) {
            drw_clr_create(drw, &drw->scheme[isbg ? ColBg : ColFg], buf,
                           alphas[SchemeStatus][isbg ? 1 : 0]);
            /* the pill's leading ^b is its pane background: remember it as
               the colour ^d resets to */
            if (isbg && s.pillprologue)
              s.pillbase[ColBg] = drw->scheme[ColBg];
          }
          i += n;
        } else if (text[i] == 'd') {
          drw->scheme[ColFg] = s.pillbase[ColFg];
          drw->scheme[ColBg] = s.pillbase[ColBg];
        } else if (text[i] == 'r') {
          int rx, ry, rw, rh;

          /* graphics are content too: paint the pending pill body first, or
             the close-time flush paints it over the rects and a graphics-only
             block (the battery ^r/^f icon) loses its pixels. The flush is a
             no-op once the pill's body is down. */
          seg_flush_cap(&s);
          seg_cellclip(&s);
          rx = atoi(text + ++i);
          while (text[i] && text[i] != ',')
            i++;
          ry = text[i] ? atoi(text + ++i) : 0;
          while (text[i] && text[i] != ',')
            i++;
          rw = text[i] ? atoi(text + ++i) : 0;
          while (text[i] && text[i] != ',')
            i++;
          rh = text[i] ? atoi(text + ++i) : 0;

          if (s.ci < 0 || (s.ci < nscells && scells[s.ci].w > 0))
            drw_rect(drw, rx + x, ry, rw, rh, 1, 0);
        } else if (text[i] == 'f')
          x += atoi(text + ++i);
        else if (text[i] == 's' && text[i + 1] == '^' && !s.row && s.ci >= 0 &&
                 cell_stacked(s.ci)) {
          /* row break: the bottom row starts at the block's left edge in
             the bar's bottom half, clearing the rounded corner like the
             top row does when this cell opens the pill. Only the first
             break counts, like the width pass. */
          x = s.origin + scells[s.ci].x;
          s.row = 1;
          s.ry = bh / 2;
          skip_pad = (s.pillstart >= 0 &&
                      s.origin + scells[s.ci].x == s.pillstart && drawr > 0);
        } else if (text[i] == PILL_OPEN) {
          /* remember the cap and draw it with the pill's first run instead:
             the pill's own ^b must apply first so cap, body and text agree,
             and the body width is known from the layout pass. Mid-pill the
             cap is skipped and the text just continues (the base-colour
             tracking still applies for ^d). The body fill matters even when
             pillr == 0: graphics-only blocks (battery ^r/^f icon, no text)
             never call drw_text, so without it their ^f spacing shows the
             bare bar background instead of the pane colour. Only the rounded
             corner itself is gated on pillr. */
          if (!first) {
            seg_reset_pillbase(&s);
            s.pillprologue = 1;
            continue;
          }
          s.capx = x;
          s.pillw = (spillidx < nspills) ? spills[spillidx].w : 0;
          spillidx++;
          s.pillstart = s.capx;
          /* reset the pill base to the configured colours; the pill's own
             leading ^b then refines its background */
          seg_reset_pillbase(&s);
          s.pillprologue = 1;
          skip_pad = (drawr > 0);
        } else if (text[i] == PILL_CLOSE) {
          if (s.rowx0 >= 0 && s.ci >= 0)
            seg_level_x(&x, &s);
          s.pillstart = -1;
          if (!last)
            continue; /* a following segment continues the pill */
          seg_flush_cap(&s);
          drw_unclip(drw);
          if (drawr <= 0)
            continue; /* square pill: no right cap to paint */
          /* the right cap overlaps the last runs; the caller draws the one
             outline around the whole pill, so no border and no gap here */
          drw_setscheme(drw, scheme[SchemeEmpty]);
          drw_rect(drw, s.origin + roww - drawr, 0, drawr, bh, 1, 0);
          drw_setscheme(drw, s.work);
          drw_rounded(drw, s.origin + roww - drawr, 0, bh, drawr,
                      RoundedRight);
        }
      }

      if (!text[i])
        break; /* unterminated code: drop the rest of the text */

      text = text + i + 1;
      i = -1;
      iscode = 0;

      /* track the drawn cell across codes; entering a stacked cell switches
         to the small font for two half-height rows, leaving one levels x
         to the layout width and restores the normal font */
      while (s.ci + 1 < nscells && text - pbuf >= scells[s.ci + 1].poff) {
        if (s.rowx0 >= 0 && s.ci >= 0)
          seg_level_x(&x, &s);
        drw_unclip(drw);
        s.ci++;
        x = s.origin + scells[s.ci].x;
        if (cell_stacked(s.ci)) {
          s.rowx0 = s.origin + scells[s.ci].x;
          s.needfill = 1;
          drw_setfontset(drw, fonts_stacked_set);
          s.row = 0;
          s.ry = 0;
          s.rh = bh / 2;
        } else if (s.row) {
          drw_setfontset(drw, fonts_set);
          s.row = 0;
          s.ry = 0;
          s.rh = bh;
        }
      }
    }
  }

  if (!iscode) {
    seg_flush_cap(&s);
    /* an empty trailing run must not be drawn: drw_text() would fill
       TEXTW("") = lrpad pixels in the scheme's background, leaving a stray
       block-coloured rectangle after the last pill */
    if (*text) {
      seg_cellclip(&s);
      if (s.needfill && s.rowx0 >= 0 && s.ci >= 0) {
        rowfill(s.ci, s.rowx0, s.pillstart);
        s.needfill = 0;
      }
      w = TEXTW(text);
      if (s.ci < 0 || (s.ci < nscells && scells[s.ci].w > 0))
        drw_text(drw, x, s.ry, w, s.rh, lpad, text, 0, 0);
    }
  }

  drw_unclip(drw);
  drw_setfontset(drw, fonts_set);
  drw_setscheme(drw, scheme[SchemeNorm]);

  /* record the drawn blocks; a click resolves to the block's id, which is
     the INDEX the writer's click command expects */
  for (i = 0; i < nscells; i++)
    addslot(m, s.origin + scells[i].x, scells[i].w, ClkStatusText,
            (Arg){.ui = scells[i].id});

  return s.origin + roww;
}

/* expand a template string ({name}, {icon}, ...) into buf */
static void template_expand(const char *fmt, template_resolve resolve, void *ctx, char *buf, size_t len) {
  size_t n = 0;

  while (*fmt && n < len - 1) {
    const char *val;
    size_t plen;

    if (*fmt == '{' && (val = resolve(fmt, &plen, ctx))) {
      size_t vlen = MIN(strlen(val), len - n - 1);
      strncpy(buf + n, val, vlen);
      n += vlen;
      fmt += plen;
    } else {
      buf[n++] = *fmt++;
    }
  }
  buf[n] = '\0';
}

/* resolve {title}, {class} against a client */
static const char *tab_placeholder(const char *f, size_t *plen, void *ctx) {
  Client *c = ctx;

  if (!strncmp(f, "{title}", 7)) {
    *plen = 7;
    return c->name;
  }
  if (!strncmp(f, "{class}", 7)) {
    *plen = 7;
    return c->class;
  }
  return NULL;
}

/* resolve {name}, {icon}, {index} against a 0-based tag index */
static const char *tag_placeholder(const char *f, size_t *plen, void *ctx) {
  unsigned int i = *(unsigned int *)ctx;

  if (!strncmp(f, "{name}", 6)) {
    *plen = 6;
    return tag_names[i];
  }
  if (!strncmp(f, "{icon}", 6)) {
    *plen = 6;
    return tags[i];
  }
  if (!strncmp(f, "{index}", 7)) {
    static char buf[16];
    *plen = 7;
    snprintf(buf, sizeof buf, "%u", i + 1);
    return buf;
  }
  return NULL;
}

#if TAG_PILL_COMPACT
/* resolve {count} against a selected-tag count, for the combo label */
static const char *tagcombo_placeholder(const char *f, size_t *plen, void *ctx) {
  unsigned int n = *(unsigned int *)ctx;

  if (!strncmp(f, "{count}", 7)) {
    static char buf[16];
    *plen = 7;
    snprintf(buf, sizeof buf, "%u", n);
    return buf;
  }
  return NULL;
}
#endif

/* rendered width of tag i, shared by drawtags and tagswidth */
static int tagtextw(unsigned int i) {
  char text[64];
  template_expand(tag_text, tag_placeholder, &i, text, sizeof(text));
  return TEXTW(text);
}

/* index of the single tag in a 1 << i mask, -1 when it is not one tag */
static int tagindex(unsigned int mask) {
  int i;

  for (i = 0; i < (int)LENGTH(tags); i++)
    if (mask & 1u << i)
      return i;
  return -1;
}

/* width of an icon-only inactive pill: a centred icon cell with lpad sides */
static int tabiconw(Client *c) {
  int iw, ih;

  tabicon_size(c, &iw, &ih);
  return 2 * lpad + MAX(iw, MAX(tabiconsize(), 1));
}

/* width of the active pill: fixed at tab_width characters */
static int tabactivew(void) {
  return tab_width * drw_fontset_getwidth(drw, " ") + lrpad;
}

/* settled width of a tab pill: active = fixed tab_width, inactive = icon */
static int tabcellw(Monitor *m, Client *c) {
  return c == m->sel ? tabactivew() : tabiconw(c);
}

/* lay the tab row out inside avail. Target widths decide membership and
   gaps; each client's current animated width and gap then place the cells,
   keeping dropped clients as shrinking tails until they reach zero. */
static int tablayout(Monitor *m, int avail, TabCell *cells, int max,
                     int *ncells) {
  Client *vcl[TAB_CELLS];
  int vw[TAB_CELLS], tgap[TAB_CELLS], end[TAB_CELLS];
  int i, j, n = 0, want, total = 0, x, g, any = 0, nc = 0;
  BarCellsMode mode;
  Client *c;

  if (ncells)
    *ncells = 0;
  tab_targetw = 0;

  if (tab_mode == TabModeIconTitleActive) {
    for (c = m->clients; c && n < TAB_CELLS; c = c->next) {
      if (!ISVISIBLE(c))
        continue;
      vcl[n] = c;
      vw[n] = tabcellw(m, c);
      n++;
    }
    if (n > 0 && avail > 0) {
      for (g = (int)pill_gap;; g--) {
        total = -g;
        for (i = 0; i < n; i++)
          total += vw[i] + g;
        if (total <= avail || g <= 0)
          break;
      }
      while (total > avail) {
        for (i = n - 1; i >= 0 && vcl[i] == m->sel; i--)
          ;
        if (i < 0)
          break;
        for (x = i; x < n - 1; x++) {
          vcl[x] = vcl[x + 1];
          vw[x] = vw[x + 1];
        }
        n--;
        total = 0;
        for (x = 0; x < n; x++)
          total += vw[x] + g;
      }
      if (total > avail) {
        if (n != 1 || vcl[0] != m->sel)
          n = 0;
        else {
          vw[0] = avail;
          total = avail;
        }
      }
      if (n > 0) {
        tab_targetw = total;
        for (i = 0; i < n; i++)
          tgap[i] = i + 1 < n ? g : 0;
      }
    } else
      n = 0;
  } else if (tab_mode == TabModeIcons) {
    for (c = m->clients; c && n < TAB_CELLS; c = c->next) {
      int iw, ih;

      if (!ISVISIBLE(c))
        continue;
      tabicon_size(c, &iw, &ih);
      vcl[n] = c;
      vw[n] = iw ? iw : 1;
      n++;
    }
    if (n > 0 && avail > 0) {
      for (g = (int)tab_icon_gap;; g--) {
        x = lpad;
        for (i = 0; i < n; i++) {
          x += vw[i];
          end[i] = x;
          x += g;
        }
        total = end[n - 1] + lpad;
        if (total <= avail || g <= 0)
          break;
      }
      while (n > 0 && end[n - 1] + lpad > avail)
        n--;
      if (n > 0) {
        tab_targetw = end[n - 1] + lpad;
        for (i = 0; i < n; i++)
          tgap[i] = i + 1 < n ? g : 0;
      }
    } else
      n = 0;
  } else {
    for (c = m->clients; c && n < TAB_CELLS; c = c->next)
      if (ISVISIBLE(c))
        vcl[n++] = c;
    if (n > 0 && avail > 0) {
      int n0 = n, ttotal;

      want = tab_width * drw_fontset_getwidth(drw, " ") + lrpad;
      mode = tab_size == TabFill    ? BarCellsFill
             : tab_size == TabFixed ? BarCellsFixed
                                    : BarCellsFit;
      ttotal = bar_cells(want, n0, avail, (int)pill_gap, mode, vw, TAB_CELLS);
      x = 0;
      for (i = 0; i < n0; i++) {
        if (x + vw[i] > avail)
          break;
        x += vw[i] + (int)pill_gap;
      }
      n = i;
      tab_targetw = i < n0 ? x : ttotal;
      if (n == 0)
        tab_targetw = 0;
      for (i = 0; i < n; i++)
        tgap[i] = (int)pill_gap;
    } else
      n = 0;
  }

  {
    TabEnt ents[PILL_RECS + TAB_CELLS];
    int ne = 0;

    for (i = 0; i < n; i++) {
      PillRec *r = pillrec_get(m, PW_TAB, vcl[i], 0, vw[i], tgap[i]);

      r->order = i;
      ents[ne].r = r;
      ents[ne].ghost = 0;
      ents[ne].blank = 0;
      ents[ne].order = i;
      ne++;
    }
    for (c = m->clients; c; c = c->next) {
      PillRec *r;
      int in = 0;

      for (i = 0; i < n; i++)
        if (vcl[i] == c) {
          in = 1;
          break;
        }
      if (in || !(r = pillrec_find(m, PW_TAB, c, 0)))
        continue;
      pillrec_update(m, r, 0, 0);
      if (ne < (int)LENGTH(ents)) {
        ents[ne].r = r;
        ents[ne].ghost = 1;
        ents[ne].blank = 0;
        ents[ne].order = r->order;
        ne++;
      }
    }
    /* closing clients keep a blank shrinking tail in their old tab order */
    for (j = 0; j < PILL_RECS; j++) {
      PillRec *r = &m->pills[j];
      int alive = 0;

      if (!r->used || r->kind != PW_TAB)
        continue;
      for (c = m->clients; c; c = c->next)
        if (r->ptr == c) {
          alive = 1;
          break;
        }
      if (alive || (r->pw.cur <= 0 && r->pw.gap_cur <= 0))
        continue;
      pillrec_update(m, r, 0, 0);
      if (ne < (int)LENGTH(ents)) {
        ents[ne].r = r;
        ents[ne].ghost = 1;
        ents[ne].blank = 1;
        ents[ne].order = r->order;
        ne++;
      }
    }
    for (i = 1; i < ne; i++) {
      TabEnt tmp = ents[i];
      int k = i;

      while (k > 0 &&
             (ents[k - 1].order > tmp.order ||
              (ents[k - 1].order == tmp.order &&
               ents[k - 1].ghost < tmp.ghost))) {
        ents[k] = ents[k - 1];
        k--;
      }
      ents[k] = tmp;
    }
    x = tab_mode == TabModeIcons ? lpad : 0;
    any = 0;
    for (i = 0; i < ne; i++) {
      PillW *pw = &ents[i].r->pw;

      if (pw->cur > 0) {
        if (!ents[i].blank) {
          if (cells && nc < max) {
            cells[nc].x = x;
            cells[nc].w = pw->cur;
            cells[nc].c = (Client *)ents[i].r->ptr;
            nc++;
          }
        }
      }
      if (pw->cur > 0 || pw->gap_cur > 0)
        any = 1;
      x += pw->cur + pw->gap_cur;
    }
  }
  if (ncells)
    *ncells = nc;
  if (tab_mode == TabModeIcons)
    return any ? x + lpad : 0;
  return x;
}
/* ---- tab icon ----------------------------------------------------------
 * Clients without _NET_WM_ICON have no picture to show. The PNG named by
 * tab_icon_path is loaded once as a coverage mask and tinted with the scheme's
 * foreground, then modulated by that scheme's alpha exactly like a real icon
 * (both end up going through prealpha()). A missing file simply means
 * "no icon", never an error.
 *
 * TabModeIcons reserves the dot zone under the icon only in TabMarkDot; then a
 * client carries a second picture at that size (c->tabicon). */

/* radius of the dots drawn under a TabModeIcons icon: the selection dot or the
   hidden hollow dot. Only TabMarkDot uses that zone, so the dots and their room
   disappear in the other modes; tabiconsize() and tabdraw() both go through
   here so they always agree (0 = no dot zone). */
static int tabmarkr(void) {
  return tab_mode == TabModeIcons && tab_mark == TabMarkDot ? (int)tab_dot : 0;
}

/* icon size the tab row uses; TabModeIcons reserves the dot's room, sharing
   the same arithmetic bar_tabdotroom() the painter uses */
static int tabiconsize(void) {
  return bar_tabiconsize(ICONSIZE, tabmarkr());
}

/* icon size the titlebar uses: strips at least 4px taller than ICONSIZE reuse
   the shared bar-sized picture (0); thinner strips get
   their own smaller picture with the same 4px breathing room ICONSIZE keeps;
   a non-positive size means not even that fits, so drawtitle shows no icon */
static int titleiconsize(void) {
  return th >= (int)(ICONSIZE + 4) ? 0 : th - 4;
}

/* the icon drawtitle shows, at the titlebar's own size. Fills the picture
   and its size; None when there is nothing to show */
static Picture titleicon_get(Client *c, int *w, int *h) {
  if (c->titleicon) {
    *w = (int)c->titleicw;
    *h = (int)c->titleich;
    return c->titleicon;
  }
  if (titleiconsize() == 0 && c->icon) {
    *w = (int)c->icw;
    *h = (int)c->ich;
    return c->icon;
  }
  *w = *h = 0;
  return None;
}

/* tab_icon_path with "$HOME/" or "~/" expanded */
static const char *tabiconfile(void) {
  static char path[512];
  const char *home = getenv("HOME");
  const char *rel = tab_icon_path;

  if (!home)
    home = "";
  if (!strncmp(rel, "$HOME/", 6))
    rel += 6;
  else if (rel[0] == '~' && rel[1] == '/')
    rel += 2;
  else
    return rel;
  snprintf(path, sizeof path, "%s/%s", home, rel);
  return path;
}

/* coverage mask at the file's own resolution, loaded once; NULL if unusable */
static unsigned char *tabfal_mask;
static int tabfal_sw, tabfal_sh;

static int tabfal_load(void) {
  static int tried;
  Imlib_Image im;
  DATA32 *src;
  int i, iw, ih, n;

  if (tried)
    return tabfal_mask != NULL;
  tried = 1;
  im = imlib_load_image(tabiconfile());
  if (!im)
    return 0;
  imlib_context_set_image(im);
  iw = imlib_image_get_width();
  ih = imlib_image_get_height();
  src = (iw > 0 && ih > 0) ? imlib_image_get_data_for_reading_only() : NULL;
  if (!src) {
    imlib_free_image();
    return 0;
  }
  tabfal_sw = iw;
  tabfal_sh = ih;
  tabfal_mask = ecalloc((size_t)iw * ih, 1);
  for (n = iw * ih, i = 0; i < n; i++)
    tabfal_mask[i] = (unsigned char)(src[i] >> 24u);
  imlib_free_image();
  return 1;
}

/* bilinear coverage sample, in source pixels */
static unsigned int tabfal_cov(double fx, double fy) {
  int x0 = (int)fx, y0 = (int)fy, x1, y1;
  double dx = fx - x0, dy = fy - y0, top, bot;

  if (x0 < 0)
    x0 = 0;
  if (y0 < 0)
    y0 = 0;
  if (x0 > tabfal_sw - 1)
    x0 = tabfal_sw - 1;
  if (y0 > tabfal_sh - 1)
    y0 = tabfal_sh - 1;
  x1 = MIN(x0 + 1, tabfal_sw - 1);
  y1 = MIN(y0 + 1, tabfal_sh - 1);
  top = tabfal_mask[y0 * tabfal_sw + x0] +
        (tabfal_mask[y0 * tabfal_sw + x1] - tabfal_mask[y0 * tabfal_sw + x0]) * dx;
  bot = tabfal_mask[y1 * tabfal_sw + x0] +
        (tabfal_mask[y1 * tabfal_sw + x1] - tabfal_mask[y1 * tabfal_sw + x0]) * dx;
  return (unsigned int)(top + (bot - top) * dy + 0.5);
}

/* size the fallback takes at the given target size: longest side to `size`,
   like geticonprop does for real icons */
static int tabfal_size(int size, int *w, int *h) {
  if (!tabfal_load())
    return 0;
  if (tabfal_sw <= tabfal_sh) {
    *h = size;
    *w = MAX(1, tabfal_sw * size / tabfal_sh);
  } else {
    *w = size;
    *h = MAX(1, tabfal_sh * size / tabfal_sw);
  }
  return 1;
}

/* fallback picture for a scheme at the given target size, built on first use */
static Picture tabfal_pic(int scm, int size, int *w, int *h) {
  static Picture pic[3];
  static int pic_size[3], state[3];
  unsigned int fg;
  DATA32 *buf;
  int dw, dh, x, y;

  if (scm != SchemeNorm && scm != SchemeSel && scm != SchemeHid)
    return None;
  if (!tabfal_size(size, &dw, &dh))
    return None;
  if (state[scm] == 1 && pic_size[scm] == size) {
    if (w)
      *w = dw;
    if (h)
      *h = dh;
    return pic[scm];
  }
  if (pic[scm]) {
    XRenderFreePicture(drw->dpy, pic[scm]);
    pic[scm] = None;
  }
  state[scm] = -1;

  fg = scheme[scm][ColFg].pixel;
  buf = ecalloc((size_t)dw * dh, sizeof(DATA32));
  for (y = 0; y < dh; y++)
    for (x = 0; x < dw; x++) {
      /* the mask's coverage becomes the pixel alpha, the scheme's foreground
         its colour, and prealpha() modulates both like a real icon */
      unsigned int cov = tabfal_cov((double)x * tabfal_sw / dw,
                                    (double)y * tabfal_sh / dh);
      uint32_t p = ((uint32_t)cov << 24u) | (fg & 0x00FFFFFFu);

      buf[(size_t)y * dw + x] = prealpha(p, fg >> 24u);
    }
  pic[scm] = drw_picture_create_resized(drw, (char *)buf, dw, dh, dw, dh);
  free(buf);
  if (!pic[scm])
    return None;
  state[scm] = 1;
  pic_size[scm] = size;
  if (w)
    *w = dw;
  if (h)
    *h = dh;
  return pic[scm];
}

/* size of the icon c's tab will show, without building anything */
static void tabicon_size(Client *c, int *w, int *h) {
  if (c->tabicon) {
    *w = (int)c->tabicw;
    *h = (int)c->tabich;
    return;
  }
  if (c->icon) {
    *w = (int)c->icw;
    *h = (int)c->ich;
    return;
  }
  if (!tabfal_size(tabiconsize(), w, h))
    *w = *h = 0;
}

/* the icon c's tab shows, at the tab's own size: the client's picture or the
   fallback. Fills the picture and its size; 0 when there is nothing to show */
static int tabicon_get(Client *c, int scm, Picture *pic, unsigned int *w,
                       unsigned int *h) {
  int iw, ih;

  if (c->tabicon) {
    *pic = c->tabicon;
    iw = (int)c->tabicw;
    ih = (int)c->tabich;
  } else if (c->icon) {
    *pic = c->icon;
    iw = (int)c->icw;
    ih = (int)c->ich;
  } else if ((*pic = tabfal_pic(scm, tabiconsize(), &iw, &ih)) == None) {
    return 0;
  }
  *w = (unsigned int)iw;
  *h = (unsigned int)ih;
  return 1;
}

/* a filled disc of diameter d at (x, y) in the scheme's background colour:
   two pill caps of radius d/2 back to back */
static void drawdisc(int x, int y, int d) {
  int r = d / 2;

  if (r <= 0)
    return;
  drw_rounded(drw, x, y, (unsigned int)(2 * r), r, RoundedLeft);
  drw_rounded(drw, x + r, y, (unsigned int)(2 * r), r, RoundedRight);
}

/* the TabModeIcons selection mark: a filled circle of radius r in the scheme's
   foreground, centred under the selected icon. drw_rounded paints in ColBg, so
   it is handed a scratch scheme whose background is that foreground. */
static void tabseldot_paint(int scm, int cx, int cy, int r) {
  dotfill_paint(scm, scheme[scm][ColFg], cx, cy, r);
}

/* the TabModeIcons hidden mark: a hollow circle of radius r in SchemeTabIcons
   foreground, centred under a hidden client's icon. Same geometry as the
   selection dot so the two read as a pair: filled = selected, hollow = hidden.
   Hidden wins when both apply. */
static void tabhiddot_paint(int cx, int cy, int r) {
  if (r <= 0)
    return;
  drw_setscheme(drw, scheme[SchemeTabIcons]);
  drw_circle_empty(drw, cx, cy, r);
}

/* 0..ANIM_SCALE blend toward the selected scheme for client c */
static int tabselmix(Monitor *m, Client *c) {
  int from, to;

  to = m->sel == c ? ANIM_SCALE : 0;
  if (tab_mode != TabModeIconTitleActive || !m->tabanim_from ||
      m->tabanim.pct >= ANIM_SCALE)
    return to;
  from = m->tabanim_from == c ? ANIM_SCALE : 0;
  return anim_mix(from, to, m->tabanim.pct);
}

/* 0..ANIM_SCALE halo strength for client c in TabModeIcons */
static int tabhalo(Monitor *m, Client *c) {
  int from, to;

  to = m->sel == c ? ANIM_SCALE : 0;
  if (tab_mode != TabModeIcons || tab_mark != TabMarkStroke ||
      !m->tabanim_from || m->tabanim.pct >= ANIM_SCALE)
    return to;
  from = m->tabanim_from == c ? ANIM_SCALE : 0;
  return anim_mix(from, to, m->tabanim.pct);
}

static void clrmix(Clr *dst, const Clr *a, const Clr *b, int pct) {
  dst->pixel = anim_mixbyte(a->pixel >> 24, b->pixel >> 24, pct) << 24 |
               anim_mixbyte(a->pixel >> 16, b->pixel >> 16, pct) << 16 |
               anim_mixbyte(a->pixel >> 8, b->pixel >> 8, pct) << 8 |
               anim_mixbyte(a->pixel, b->pixel, pct);
  dst->color.red = (unsigned short)((a->color.red * (ANIM_SCALE - pct) +
                                     b->color.red * pct) / ANIM_SCALE);
  dst->color.green = (unsigned short)((a->color.green * (ANIM_SCALE - pct) +
                                       b->color.green * pct) / ANIM_SCALE);
  dst->color.blue = (unsigned short)((a->color.blue * (ANIM_SCALE - pct) +
                                      b->color.blue * pct) / ANIM_SCALE);
  dst->color.alpha = (unsigned short)((a->color.alpha * (ANIM_SCALE - pct) +
                                       b->color.alpha * pct) / ANIM_SCALE);
}

static Clr *tabpaint_scheme(Client *c, int selw, int *scm) {
  static Clr blend[3];
  int base = HIDDEN(c) ? SchemeHid : SchemeNorm;

  if (selw <= 0) {
    *scm = base;
    return scheme[base];
  }
  if (selw >= ANIM_SCALE) {
    *scm = SchemeSel;
    return scheme[SchemeSel];
  }
  *scm = base;
  clrmix(&blend[ColFg], &scheme[base][ColFg], &scheme[SchemeSel][ColFg],
         selw);
  clrmix(&blend[ColBg], &scheme[base][ColBg], &scheme[SchemeSel][ColBg],
         selw);
  clrmix(&blend[ColBorder], &scheme[SchemeTabIcons][ColBorder],
         &scheme[SchemeSel][ColBorder], selw);
  return blend;
}

/* paint one tab pill of width w at x for client c, and record its slot */
static void tabpaint(Monitor *m, int x, int w, Client *c) {
  int scm, selw, tw = 0, cx;
  int boxw = drw->fonts->h / 6 + 2;
  int icononly, cap;
  char text[256];

  if (w <= 0)
    return;
  selw = tabselmix(m, c);
  icononly = tab_mode == TabModeIconTitleActive && selw < ANIM_SCALE / 2;
  drw_setscheme(drw, tabpaint_scheme(c, selw, &scm));
  if (!icononly) {
    template_expand(tab_text, tab_placeholder, c, text, sizeof(text));
    tw = TEXTW(text) - lrpad;
  }
  drawr = (!flatbar && pillr > 0 && w > 2 * pillr) ? pillr : 0;
  cap = drawr > 0;
  drw_clip(drw, x, 0, (unsigned int)w, bh);
  {
    int cxx = x + (cap ? drawr : 0);
    int contentw = MAX(w - (cap ? drawr * 2 : 0), 0);
    int minpad = cap ? 0 : (int)lpad;

    if (cap)
      drw_rounded(drw, x, 0, bh, drawr, RoundedLeft);
    Picture ic = None;
    unsigned int iw = 0, ih = 0;

    if (icononly) {
      drw_rect(drw, cxx, 0, (unsigned int)contentw, bh, 1, 1);
      if (tabicon_get(c, scm, &ic, &iw, &ih) && iw)
        drw_pic(drw, cxx + MAX((contentw - (int)iw) / 2, 0),
                (bh - (int)ih) / 2, iw, ih, ic);
    } else if (tabicon_get(c, scm, &ic, &iw, &ih) &&
        contentw - minpad >= (int)(iw + ICONSPACING)) {
      cx = MAX(minpad, (contentw - tw - (int)(iw + ICONSPACING)) / 2);
      drw_text(drw, cxx, 0, contentw, bh, cx + iw + ICONSPACING, text, 0, 0);
      drw_pic(drw, cxx + cx, (bh - (int)ih) / 2, iw, ih, ic);
    } else {
      cx = MAX(minpad, (contentw - tw) / 2);
      drw_text(drw, cxx, 0, contentw, bh, cx, text, 0, 0);
    }
    if (cap)
      drw_rounded(drw, x + w - drawr, 0, bh, drawr, RoundedRight);
  }
  if (c->isfloating)
    drw_rect(drw, x + w - (cap ? drawr : 0) - boxw, (int)bar_borderpx + 1,
             boxw, boxw, c->isfixed, 0);
  drw_unclip(drw);
  if (!flatbar) {
    if (selw > 0)
      drawtabborder(x, w, NULL);
    else
      drawtabborder(x, w, scheme[SchemeTabIcons]);
  }

  addslot(m, x, w, ClkWinTitle, (Arg){.v = c});
}

/* paint a row laid out by tablayout() at x0 */
static void tabdraw(Monitor *m, int x0, const TabCell *cells, int ncells,
                    int roww) {
  int i;

  if (ncells <= 0 && tab_mode != TabModeIcons)
    return;

  if (tab_mode != TabModeIcons) { /* one pill per client */
    for (i = 0; i < ncells; i++)
      tabpaint(m, x0 + cells[i].x, cells[i].w, cells[i].c);
    return;
  }

  /* one pill shared by every icon, painted in SchemeTabIcons: tab_mark decides
     what marks the current window (a stroke, the dots, or nothing). Edge pads
     are lpad like the text pills; the border is drawn for square pills too,
     only the rounded caps are gated on drawr. */
  {
    int pillw = roww;

    drawr = (!flatbar && pillr > 0 && pillw > 2 * pillr) ? pillr : 0;
    drw_setscheme(drw, scheme[SchemeTabIcons]);
    drw_rect(drw, x0, 0, (unsigned int)pillw, bh, 1, 1);
    if (!flatbar) {
      if (drawr > 0) {
        drw_setscheme(drw, scheme[SchemeEmpty]);
        drw_rect(drw, x0, 0, drawr, bh, 1, 0);
        drw_rect(drw, x0 + pillw - drawr, 0, drawr, bh, 1, 0);
        drw_setscheme(drw, scheme[SchemeTabIcons]);
        drw_rounded(drw, x0, 0, bh, drawr, RoundedLeft);
        drw_rounded(drw, x0 + pillw - drawr, 0, bh, drawr, RoundedRight);
      }
      drawtabborder(x0, pillw, NULL);
    }
  }

  for (i = 0; i < ncells; i++) {
    Client *c = cells[i].c;
    Picture ic = None;
    unsigned int iw = 0, ih = 0;
    int scm = (m->sel == c) ? SchemeSel : (HIDDEN(c) ? SchemeHid : SchemeNorm);
    int cx = x0 + cells[i].x;
    int rmax = tabmarkr();
    int gap = rmax > 0 ? 1 : 0;
    int halo = tab_mark == TabMarkStroke ? tabhalo(m, c) : 0;
    int total, top, sw;

    tabicon_get(c, scm, &ic, &iw, &ih);
    total = (int)ih + bar_tabdotroom(rmax);
    top = (bh - total) / 2;
    if (top < 0)
      top = 0;
    drw_clip(drw, cx, 0, (unsigned int)MAX(cells[i].w, 0), bh);

    if (tab_mark == TabMarkDot) {
      int dotx = cx + cells[i].w / 2;
      int doty = top + (int)ih + gap + rmax;
      if (HIDDEN(c) && tab_dot > 0)
        tabhiddot_paint(dotx, doty, (int)tab_dot);
      else if (scm == SchemeSel && tab_dot > 0)
        tabseldot_paint(SchemeTabIcons, dotx, doty, (int)tab_dot);
    }
    if (ic) {
      int ix = cx + ((int)cells[i].w - (int)iw) / 2;

      if (halo > 0)
        drw_icon_stroke(drw, ix, top, iw, ih, ic, (int)tab_icon_stroke,
                        tab_icon_stroke_mix,
                        (unsigned int)(halo * 0xff / ANIM_SCALE));
      drw_pic(drw, ix, top, iw, ih, ic);
    }
    drw_unclip(drw);
    sw = (i + 1 < ncells) ? cells[i + 1].x - cells[i].x
                          : cells[i].w + lpad;
    addslot(m, cx, sw, ClkWinTitle, (Arg){.v = c});
  }
}
#if HOVER_PREVIEWS
/* re-arm or dismiss the hover state from the pointer position: a client
   tab; called from enter- and motion-notify */
static void hoverupdate(Monitor *m, int x) {
  const BarSlot *s;
  Client *tc;

  s = barslotat(m, x);
  if (s && s->click == ClkWinTitle && (tc = (Client *)s->arg.v)) {
    if (tc != hoverc) {
      hoverhide();
      hoverarm = 1;
      hoverc = tc;
      hoverx = s->x;
      hoverw = s->w;
      hoverstart = hovernow();
    }
  } else {
    hoverhide();
  }
}
#endif

static uint64_t hovernow(void) {
  struct timespec ts;

  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

#if HOVER_PREVIEWS
static void hoverfire(void) {
  if (!hoverarm)
    return;
  hoverarm = 0;
  if (hoverc)
    hovershow(hoverc, hoverx);
}

static void hoverhide(void) {
  if (hoverc)
    freestage(hoverc); /* drop the 1:1 staging copy this tooltip needed */
  hoverarm = 0;
  hoverc = NULL;
  if (toolwin != None)
    XUnmapWindow(dpy, toolwin);
}
#endif

/* largest byte index <= n that ends a complete UTF-8 character */
static int utf8boundary(const char *s, int n) {
  int i = n;
  while (i > 0) {
    unsigned char c = (unsigned char)s[i - 1];
    int len;

    if (c < 0x80)
      return i;
    if ((c & 0xE0) == 0xC0)
      len = 2;
    else if ((c & 0xF0) == 0xE0)
      len = 3;
    else if ((c & 0xF8) == 0xF0)
      len = 4;
    else { /* continuation byte: keep walking back */
      i--;
      continue;
    }
    if (i - 1 + len <= n) /* lead byte with all its bytes within [0, n) */
      return i - 1 + len;
    i--; /* truncated lead byte: drop the whole character */
  }
  return 0;
}

/* shorten src to fit maxw, appending an ellipsis; never splits UTF-8 */
static void hoverellipsize(const char *src, char *buf, size_t bufsz, int maxw) {
  char t[512];
  int n = MIN((int)strlen(src), (int)sizeof(t) - 4); /* room for ellipsis */

  if (drw_fontset_getwidth(drw, src) <= maxw) {
    strncpy(buf, src, bufsz - 1);
    buf[bufsz - 1] = '\0';
    return;
  }
  for (; n > 1; n = utf8boundary(src, n - 1)) {
    int w;

    strncpy(t, src, n);
    t[n] = '\0';
    strcat(t, "…");
    w = drw_fontset_getwidth(drw, t);
    if (w <= maxw) {
      strncpy(buf, t, bufsz - 1);
      buf[bufsz - 1] = '\0';
      return;
    }
  }
  strncpy(buf, src, bufsz - 1);
  buf[bufsz - 1] = '\0';
}

#if HOVER_PREVIEWS
/* scale factor fitting a sw x sh region into the preview area: inside a
   hover_preview_w-wide box with the monitor's aspect ratio, at most 1:1,
   and never beyond the monitor width or height minus hover_pad */
static double previewscale(Monitor *m, int sw, int sh) {
  double scale = MIN((double)hover_preview_w / MAX(sw, 1), 1.0);
  double maxh = (double)hover_preview_w * MAX(m->mh, 1) / MAX(m->mw, 1);

  scale = MIN(scale, maxh / MAX(sh, 1));
  scale = MIN(scale, (double)(m->mw - (int)hover_pad * 2) / MAX(sw, 1));
  return MIN(scale, (double)(m->mh - (int)hover_pad * 2) / MAX(sh, 1));
}

/* preview area size for a sw x sh source, using the live-tooltip scale */
static void previewsize(Monitor *m, int sw, int sh, int *pw, int *ph) {
  double scale = previewscale(m, sw, sh);

  *pw = MAX(1, (int)(sw * scale));
  *ph = MAX(1, (int)(sh * scale));
}
#endif

/* content size actually sampled by hoverpreview/takesnapshot: c->w/h describe
   the frame, the client window lives below the titlebar at c->w x c->h-th */
static void clientcontentsize(Client *c, int *cw, int *ch) {
  *cw = MAX(1, c->w);
  *ch = MAX(1, c->h - titleh(c));
}

#if HOVER_PREVIEWS
/* show the hover tooltip for client c, centered above/below the tab at tx */
static void hovershow(Client *c, int tx) {
  int iw, lh, y, gx, gy, pw, ph;
  unsigned int tw, th;
  char titlebuf[512];
  const char *title;
  Monitor *m = c->mon;
  XSetWindowAttributes wa = {.override_redirect = True,
                             .background_pixel = 0,
                             .border_pixel = 0,
                             .colormap = opaquecmap,
                             .event_mask = NoEventMask};

  if (!m->showbar)
    return;
  lh = drw->fonts->h;
  title = c->name;

  /* preview area: the same scale for visible and hidden clients, so the
     tooltip is the same size either way; a hidden client shows the snapshot
     cached at hide time. Fit into a hover_preview_w-wide box shaped like
     the monitor and never exceed it.
     Size from the sampled client contents, not the frame: hoverpreview
     samples c->win (below the titlebar), so sizing from c->w/h would
     stretch the image whenever a titlebar is shown (e.g. Firefox with
     the system titlebar) */
  {
    int cw, ch;

    clientcontentsize(c, &cw, &ch);
    previewsize(m, cw, ch, &pw, &ph);
  }

  /* width follows the preview; a long title is ellipsized to fit */
  tw = pw + hover_pad * 2;
  th = hover_pad * 2 + ph + hover_gap + lh;

  gx = m->wx + sp + tx + hoverw / 2 - (int)tw / 2;
  if (gx < m->mx) /* left overflow: anchor to the tab's right edge instead */
    gx = MIN(m->wx + sp + tx + hoverw, m->mx + m->mw - (int)tw);
  gx = MAX(m->mx, MIN(gx, m->mx + m->mw - (int)tw));
  gy = m->topbar ? m->by + vp + bh + 2 : m->by + vp - (int)th - 2;
  gy = MAX(0, MIN(gy, sh - (int)th));

  if (!toolwin) {
    toolwin = XCreateWindow(dpy, root, gx, gy, tw, th, 0, opaquedepth, InputOutput,
                            opaquevisual, CWOverrideRedirect | CWBackPixel |
                                CWBorderPixel | CWColormap | CWEventMask,
                            &wa);
    XStoreName(dpy, toolwin, "dwm-tooltip");
    XChangeProperty(dpy, toolwin, netatom[NetWMWindowType], XA_ATOM, 32,
                    PropModeReplace,
                    (unsigned char *)&netatom[NetWMWindowTypeTooltip], 1);
    tooldrw = drw_create(dpy, screen, toolwin, tw, th, opaquevisual, opaquedepth, opaquecmap);
  }

  drw_resize(tooldrw, tw, th);
  XMoveResizeWindow(dpy, toolwin, gx, gy, tw, th);
  drw_setscheme(tooldrw, winscheme[SchemeTooltip]);
  drw_rect(tooldrw, 0, 0, tw, th, 1, 1); /* solid background */

  iw = tw - hover_pad * 2;
  hoverellipsize(title, titlebuf, sizeof(titlebuf), iw);
  y = hover_pad;
  drw_setfontset(tooldrw, fonts_set);
  drw_text(tooldrw, hover_pad, y, iw, lh, 0, titlebuf, 0, 0);

  prevpx = hover_pad;
  prevpy = hover_pad + lh + hover_gap;
  prevw = pw;
  prevh = ph;
  hoverpreview(tooldrw, c, prevpx, prevpy, prevw, prevh);

  /* map before copying: draws on an unmapped window are discarded on the
     first map, which would show an empty tooltip; the server processes
     map + copy in order, so no flash */
  XMapRaised(dpy, toolwin);
  drw_map(tooldrw, toolwin, 0, 0, tw, th);
  XFlush(dpy);
}
#endif

/* build the XRender scale transform; destination coords map to source
   coords (verified empirically: dst pixel p samples src pixel T(p)), so
   the scale is source/destination, not destination/source */
static void scaletransform(XTransform *tr, int sw, int dw, int sh, int dh) {
  tr->matrix[0][0] = XDoubleToFixed((double)sw / dw);
  tr->matrix[0][1] = 0;
  tr->matrix[0][2] = 0;
  tr->matrix[1][0] = 0;
  tr->matrix[1][1] = XDoubleToFixed((double)sh / dh);
  tr->matrix[1][2] = 0;
  tr->matrix[2][0] = 0;
  tr->matrix[2][1] = 0;
  tr->matrix[2][2] = 1 << 16;
}

#if HOVER_PREVIEWS
/* set while a snapshot capture runs; the handler only records, XSync
   collects */
static int snapfail;

static int snaperror(Display *d, XErrorEvent *e) {
  (void)d; (void)e;
  snapfail = 1;
  return 0;
}
#endif

/* free the 1:1 staging copy stageclient keeps for c */
static void freestage(Client *c) {
  if (c->stagepic) {
    XRenderFreePicture(dpy, c->stagepic);
    c->stagepic = None;
  }
  if (c->stagepm) {
    XFreePixmap(dpy, c->stagepm);
    c->stagepm = None;
  }
  c->stagew = c->stageh = 0;
  c->stagedepth = 0;
}

/* Copy c's window contents into a cached 1:1 pixmap and return a picture of
   that copy, ready to be scaled. A scaled preview must not sample the window
   picture directly: with a transform set, the server starts sampling at
   (window offset inside its frame) x scale instead of (0,0), so a titled
   client loses its top - dwm keeps c->win at y = titleh(c), which cut
   titleh x scale rows off the thumbnail (a 2540x1360 Firefox in a 192x103
   card lost ~345 rows, a quarter of the window, and the rest was stretched
   to fill). A client without a titlebar (GTK CSD, y = 0) was unaffected,
   which is why the same window looked right in CSD mode. A pixmap scales
   from (0,0) correctly on every server. The pixmap is rebuilt only when the
   window size or depth changes; its contents are refreshed on every call.
   Returns None when c holds nothing to sample. Callers own the error
   handling. */
static Picture stageclient(Client *c, int *sw, int *sh) {
  XWindowAttributes wa;
  XRenderPictFormat *fmt;
  Picture winsrc;

  if (!c || !XGetWindowAttributes(dpy, c->win, &wa) || wa.class != InputOutput ||
      !(fmt = XRenderFindVisualFormat(dpy, wa.visual)))
    return None;
  if (!c->stagepic || c->stagew != (unsigned int)wa.width ||
      c->stageh != (unsigned int)wa.height || c->stagedepth != wa.depth) {
    freestage(c);
    c->stagepm = XCreatePixmap(dpy, root, wa.width, wa.height, wa.depth);
    if (!c->stagepm)
      return None;
    c->stagepic = XRenderCreatePicture(dpy, c->stagepm, fmt, 0, NULL);
    if (!c->stagepic) {
      XFreePixmap(dpy, c->stagepm);
      c->stagepm = None;
      return None;
    }
    c->stagew = wa.width;
    c->stageh = wa.height;
    c->stagedepth = wa.depth;
  }
  winsrc = XRenderCreatePicture(dpy, c->win, fmt, 0, NULL);
  if (!winsrc)
    return None;
  /* a plain 1:1 copy: no transform here, so nothing is cropped */
  XRenderComposite(dpy, PictOpSrc, winsrc, None, c->stagepic, 0, 0, 0, 0, 0, 0,
                   wa.width, wa.height);
  XRenderFreePicture(dpy, winsrc);
  *sw = wa.width;
  *sh = wa.height;
  return c->stagepic;
}

#if HOVER_PREVIEWS
/* capture c's visible contents into the hidden-snapshot cache, scaled to
   the live-tooltip size so it exactly fills its box; the frame is still
   mapped at this point (hidewin calls this before unmapping). A failed
   capture is discarded and the previous snapshot is kept. */
static void takesnapshot(Client *c) {
  XWindowAttributes wa, fwa;
  XRenderPictFormat *fmt;
  int pw, ph, sw, sh;
  Pixmap pm;
  Picture src, dst;
  XTransform tr;

  if (!c || !c->mon)
    return;
  /* only a currently viewable frame holds readable contents */
  if (!XGetWindowAttributes(dpy, c->frame, &fwa) ||
      fwa.map_state != IsViewable)
    return;
  if (!XGetWindowAttributes(dpy, c->win, &wa) || wa.class != InputOutput ||
      !(fmt = XRenderFindVisualFormat(dpy, wa.visual)))
    return;

  /* same size as the live tooltip, so the snapshot exactly fills its box;
     size from the sampled client window itself (wa), not the frame, or the
     image stretches whenever a titlebar is shown. The client itself is the
     source, scaled to fit, just like the live path */
  previewsize(c->mon, wa.width, wa.height, &pw, &ph);

  snapfail = 0;
  XSetErrorHandler(snaperror);
  /* sample the staged 1:1 copy, not the window picture: a transformed
     window sample cuts the top off */
  src = stageclient(c, &sw, &sh);
  if (!src) {
    XSetErrorHandler(xerror);
    return;
  }
  pm = XCreatePixmap(dpy, root, pw, ph, wa.depth);
  dst = XRenderCreatePicture(dpy, pm, fmt, 0, NULL);
  XRenderSetPictureFilter(dpy, src, FilterGood, NULL, 0);
  scaletransform(&tr, sw, pw, sh, ph);
  XRenderSetPictureTransform(dpy, src, &tr);
  XRenderComposite(dpy, PictOpSrc, src, None, dst, 0, 0, sw, sh, 0, 0, pw, ph);
  XSync(dpy, False);
  if (snapfail) { /* keep the old snapshot; drop the broken attempt */
    XRenderFreePicture(dpy, dst);
    XFreePixmap(dpy, pm);
    freestage(c);
  }
  XSetErrorHandler(xerror);
  if (snapfail)
    return;
  freehspic(c);
  c->hspm = pm;
  c->hspic = dst;
  c->hspw = pw;
  c->hsph = ph;
  /* the staged copy only served this capture: a hidden client shows the
     scaled snapshot, never a live preview, so do not keep a full-size
     pixmap per hidden window around */
  freestage(c);
}
#endif

/* composite a live scaled snapshot of c into the preview area (x, y, w, h)
   on d; hidden clients show the snapshot cached at hide time, then fall back
   to an icon or a placeholder */
static void hoverpreview(Drw *d, Client *c, int x, int y, int w, int h) {
  if (!c || !d)
    return;

  if (HIDDEN(c)) {
#if HOVER_PREVIEWS
    if (c->hspic && c->hspw && c->hsph) {
      if ((unsigned int)w >= c->hspw && (unsigned int)h >= c->hsph) {
        /* last visible frame, cached at hide time, centered */
        drw_pic(d, x + (w - (int)c->hspw) / 2, y + (h - (int)c->hsph) / 2,
                c->hspw, c->hsph, c->hspic);
        return;
      }
      /* cached at tooltip size; scale it down into a smaller box (e.g. a
         switcher thumbnail), then restore the picture's identity state so a
         later tooltip draw of the same cached frame is not stretched */
      int sw = (int)c->hspw, sh = (int)c->hsph;
      double scale = MIN((double)w / sw, (double)h / sh);
      int tw = MAX(1, (int)(sw * scale));
      int th = MAX(1, (int)(sh * scale));
      XTransform tr, id;

      XSetErrorHandler(xerrordummy);
      XRenderSetPictureFilter(dpy, c->hspic, FilterGood, NULL, 0);
      scaletransform(&tr, sw, tw, sh, th);
      XRenderSetPictureTransform(dpy, c->hspic, &tr);
      XRenderComposite(dpy, PictOpOver, c->hspic, None, d->picture, 0, 0, sw,
                       sh, x + (w - tw) / 2, y + (h - th) / 2, tw, th);
      scaletransform(&id, 1, 1, 1, 1);
      XRenderSetPictureTransform(dpy, c->hspic, &id);
      XRenderSetPictureFilter(dpy, c->hspic, FilterNearest, NULL, 0);
      XSync(dpy, False);
      XSetErrorHandler(xerror);
      return;
    }
#endif
    if (c->icon && w >= c->icw + 8 && h >= c->ich + 8) {
      drw_pic(d, x + (w - c->icw) / 2, y + (h - c->ich) / 2, c->icw,
              c->ich, c->icon);
      return;
    }
    drw_text(d, x, y + (h - drw->fonts->h) / 2, w, drw->fonts->h, 0,
             "no preview", 0, 0);
    return;
  }

  /* inset the snapshot by previewborder so the highlight border drawn
     around the preview area sits on the background, not over the image */
  int ix = x + (int)hover_preview_borderpx, iy = y + (int)hover_preview_borderpx,
      iw2 = MAX(1, w - (int)hover_preview_borderpx * 2),
      ih2 = MAX(1, h - (int)hover_preview_borderpx * 2), i, sw, sh;
  Picture pic;
  XTransform tr;

  /* Sample the staged 1:1 copy of the client window: sampling the window
     picture through a scale transform makes the server read from an offset
     region and cut the window's top off. The window picture covers the whole
     tree (XCompositeNameWindowPixmap needs the compositor to have redirected
     that exact window, which picom may skip, and misses GTK child contents).
     A preview is cosmetic, so swallow any error instead of letting it take
     down the WM. */
  XSetErrorHandler(xerrordummy);
  pic = stageclient(c, &sw, &sh);
  if (!pic) {
    XSetErrorHandler(xerror);
    drw_text(d, x, y + (h - drw->fonts->h) / 2, w, drw->fonts->h, 0,
             "no preview", 0, 0);
    return;
  }
  XRenderSetPictureFilter(dpy, pic, FilterGood, NULL, 0);
  scaletransform(&tr, sw, iw2, sh, ih2);
  XRenderSetPictureTransform(dpy, pic, &tr);
  /* the source rect must be the full source image (sw x sh); the transform
     maps it onto the destination rect (iw2 x ih2).
     PictOpOver blends over the black background: PictOpSrc would copy
     the client's alpha channel straight through, so a translucent client
     (e.g. a semi-transparent terminal) would punch a hole through the
     tooltip instead of showing against it */
  XRenderComposite(dpy, PictOpOver, pic, None, d->picture, 0, 0,
                   sw, sh, ix, iy, iw2, ih2);
  XSync(dpy, False);
  XSetErrorHandler(xerror);
  /* highlight border in colors[x][2]; drw_rect has no border channel
     (filled=0 draws with the fg color), so draw it directly */
  XSetForeground(dpy, d->gc, winscheme[SchemeSel][ColBorder].pixel);
  for (i = 0; i < (int)hover_preview_borderpx && w - i * 2 > 0 && h - i * 2 > 0; i++)
    XDrawRectangle(dpy, d->drawable, d->gc, x + i, y + i,
                   w - 1 - i * 2, h - 1 - i * 2);
}

#if HOVER_PREVIEWS
/* refresh the live preview while the tooltip is shown */
static void hoverrefresh(void) {
  Client *c = hoverc;

  if (!c || toolwin == None)
    return;
  hoverpreview(tooldrw, c, prevpx, prevpy, prevw, prevh);
  drw_map(tooldrw, toolwin, 0, 0, tooldrw->w, tooldrw->h);
}

#endif

void enternotify(XEvent *e) {
  Client *c;
  Monitor *m;
  XCrossingEvent *ev = &e->xcrossing;

  if (ev->mode != NotifyNormal && ev->window != root)
    return;
  c = wintoclient(ev->window);
  m = c ? c->mon : wintomon(ev->window);
  /* entering a sub-window of a client on the current monitor must not
   * steal focus, but a pointer crossing into another monitor must follow */
  if (ev->detail == NotifyInferior && ev->window != root && m == selmon)
    return;
  if (m != selmon) {
    unfocus(selmon->sel, 1);
    selmon = m;
    focus(c);
  }
#if HOVER_PREVIEWS
  if (ev->window == selmon->barwin)
    hoverupdate(selmon, ev->x);
#endif
}

void leavenotify(XEvent *e) {
#if HOVER_PREVIEWS
  XCrossingEvent *ev = &e->xcrossing;

  if (ev->window == selmon->barwin)
    hoverhide();
#else
  (void)e;
#endif
}

void expose(XEvent *e) {
  Monitor *m;
  Client *c;
  XExposeEvent *ev = &e->xexpose;

  if (tray_show && systray && systray->btn && ev->window == systray->btn) {
    systraybtnredraw();
    return;
  }
  if (tray_show && systray && ev->window == systray->pane)
    return; /* pane background is server-filled; icons repaint themselves */
  if (ev->count == 0 && (c = frameclient(ev->window))) {
    drawtitle(c);
    return;
  }
  if (ev->count == 0 && (m = wintomon(ev->window))) {
    drawbar(m);

    if (tray_show && m == systraytomon(m))
      updatesystray(0);
  }
}

static void focus_(Client *c, int quiet) {
  Client *p = selmon->sel;
  Monitor *oldsel = selmon;
  int clearedurgent = 0, hidsel = 0, rearranged = 0;

  if (!c || !ISVISIBLE(c))
    for (c = selmon->stack; c && (!ISVISIBLE(c) || HIDDEN(c)); c = c->snext);
  if (selmon->sel && selmon->sel != c) {
    unfocus(selmon->sel, 0);

    if (selmon->hidsel) {
      hidewin(selmon->sel);
      if (c)
        arrange(c->mon);
      selmon->hidsel = 0;
      hidsel = 1;
    }
  }
  if (c) {
    if (c->mon != selmon)
      selmon = c->mon;
    if (c->isurgent) {
      seturgent(c, 0);
      clearattention(c); /* EWMH counterpart: WM unsets it once attended */
      clearedurgent = 1;
    }
    detachstack(c);
    attachstack(c);
    grabbuttons(c, 1);
    systraygrabdismiss(c);
    if (c->frame != None)
      XSetWindowBorder(dpy, c->frame, winscheme[SchemeSel][ColBorder].pixel);
    setfocus(c);
  } else {
    XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
    XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
  }
  if (p && p != c)
    updateicon(p); /* tab icon alpha follows the selection */
  selmon->sel = c;
  if (c)
    updateicon(c);
  if (c && focusclient(c->mon)) {
    arrange_(c->mon, 0); /* keep the focused window in the single master slot */
    rearranged = 1;
  }
  /* The switcher commit only changes the selection on the current monitor
     and tag: the bar selection marker may change, and only the old and new
     focused titlebars change scheme. */
  if (quiet && !hidsel && !rearranged && selmon == oldsel && c &&
      ISVISIBLE(c) && !HIDDEN(c)) {
    if (clearedurgent || p != c)
      drawbar(selmon);
    if (p && p != c && ISVISIBLE(p) && !HIDDEN(p))
      drawtitle(p);
    drawtitle(c);
  } else {
    drawbars();
    drawtitles();
  }
}

void focus(Client *c) {
  focus_(c, 0);
}

/* there are some broken focus acquiring clients needing extra handling */
void focusin(XEvent *e) {
  XFocusChangeEvent *ev = &e->xfocus;

#if HOVER_PREVIEWS
  hoverhide(); /* focus left the bar: dismiss any open tooltip */
#endif
  if (selmon->sel && ev->window != selmon->sel->win)
    setfocus(selmon->sel);
}

void setcurrentmon(Monitor *m) {
  Window root_return, child_return;
  int root_x, root_y, win_x, win_y;
  unsigned int mask;

  if (m == selmon)
    return;
  unfocus(selmon->sel, 0);

  if (XQueryPointer(dpy, root, &root_return, &child_return, &root_x,
                      &root_y, &win_x, &win_y, &mask)) {
    /* remember old monitor pointer position */
    if (INMON(selmon, root_x, root_y)) {
      selmon->last_mouse_pos[0] = root_x;
      selmon->last_mouse_pos[1] = root_y;
    } else {
      selmon->last_mouse_pos[0] = selmon->mx + selmon->mw/2;
      selmon->last_mouse_pos[1] = selmon->my + selmon->mh/2;
    }
    /* warp when pointer is outside target monitor */
    if (!INMON(m, root_x, root_y)) {
      int tx = m->last_mouse_pos[0];
      int ty = m->last_mouse_pos[1];
      if (!INMON(m, tx, ty)) {
        tx = m->mx + m->mw/2;
        ty = m->my + m->mh/2;
      }
      XWarpPointer(dpy, None, root, 0, 0, 0, 0, tx, ty);
    }
  }
  selmon = m;
  focus(NULL);
  updatecurrentdesktop();
}

void focusmon(const Arg *arg, unsigned int event) {
  setcurrentmon(dirtomon(arg->i));
}

void focusstackvis(const Arg *arg, unsigned int event) { focusstack(arg->i, 0); }

void focusstackhid(const Arg *arg, unsigned int event) { focusstack(arg->i, 1); }

void focusstack(int inc, int hid) {
  Client *c = NULL, *i;

  if ((!selmon->sel && !hid) ||
      (selmon->sel && selmon->sel->isfullscreen && lockfullscreen))
    return;
  if (!selmon->clients)
    return;

  if (inc > 0) {
    if (selmon->sel)
      for (c = selmon->sel->next; c && (!ISVISIBLE(c) || (!hid && HIDDEN(c)));
           c = c->next)
        ;
    if (!c)
      for (c = selmon->clients; c && (!ISVISIBLE(c) || (!hid && HIDDEN(c)));
           c = c->next)
        ;
  } else {
    if (selmon->sel) {
      for (i = selmon->clients; i != selmon->sel; i = i->next)
        if (ISVISIBLE(i) && !(!hid && HIDDEN(i)))
          c = i;
    } else
      c = selmon->clients;
    if (!c)
      for (; i; i = i->next)
        if (ISVISIBLE(i) && !(!hid && HIDDEN(i)))
          c = i;
  }
  if (c) {
    focus(c);
    restack_(selmon, 0); /* focus() already repainted the bar and titles */

    if (HIDDEN(c)) {
      showwin(c);
      if (!policy_show_hidden)
        c->mon->hidsel = 1;
    }
  }
}

Atom getatomprop(Client *c, Atom prop) {
  int format;
  unsigned long nitems,dl;
  unsigned char *p = NULL;
  Atom da, atom = None;

  /* FIXME getatomprop should return the number of items and a pointer to
   * the stored data instead of this workaround */
  Atom req = XA_ATOM;
  if (prop == xatom[XembedInfo])
    req = xatom[XembedInfo];

  if (XGetWindowProperty(dpy, c->win, prop, 0L, sizeof atom, False, req,
                         &da, &format, &nitems, &dl, &p) == Success && p) {
    if (nitems > 0 && format == 32)
      atom = *(long *)p;
    if (da == xatom[XembedInfo] && dl == 2)
      atom = ((Atom *)p)[1];
    XFree(p);
  }
  return atom;
}

/* read an ATOM-list property into out (at most max items); returns count */
static int getatomlist(Client *c, Atom prop, Atom *out, int max) {
  Atom actual;
  int fmt;
  unsigned long i, nitems, extra, n = 0;
  unsigned char *p = NULL;

  if (XGetWindowProperty(dpy, c->win, prop, 0L, max, False, XA_ATOM,
                         &actual, &fmt, &nitems, &extra, &p) != Success || !p)
    return 0;
  if (fmt == 32) {
    n = MIN(nitems, (unsigned long)max);
    for (i = 0; i < n; i++)
      out[i] = ((Atom *)p)[i];
  }
  XFree(p);
  return (int)n;
}

/* 1 if the ATOM-list property prop on c->win contains val. Non-destructive:
   getatomprop reads the first item only, getstateprop deletes after reading */
int hasatomprop(Client *c, Atom prop, Atom val) {
  Atom list[64];
  int i, n = getatomlist(c, prop, list, LENGTH(list));

  for (i = 0; i < n; i++)
    if (list[i] == val)
      return 1;
  return 0;
}

/* add or remove one _NET_WM_STATE atom, keeping every other entry: a client
   may be fullscreen and hidden at the same time, so a set of one state must
   never overwrite the list. No X request when the flag already matches. */
void setwmstate(Client *c, Atom state, int on) {
  Atom list[64], keep[64];
  int i, n, m = 0, had = 0;

  if (!c)
    return;
  n = getatomlist(c, netatom[NetWMState], list, LENGTH(list));
  for (i = 0; i < n; i++) {
    if (list[i] == state) {
      had = 1;
      continue;
    }
    if (m < (int)LENGTH(keep))
      keep[m++] = list[i];
  }
  if (had == !!on)
    return;
  if (on && m < (int)LENGTH(keep))
    keep[m++] = state;
  if (m)
    XChangeProperty(dpy, c->win, netatom[NetWMState], XA_ATOM, 32,
                    PropModeReplace, (unsigned char *)keep, m);
  else
    XDeleteProperty(dpy, c->win, netatom[NetWMState]);
}

static uint32_t prealpha(uint32_t p, uint32_t custom_alpha) {
  // min(pixel alpha, custom alpha); keep a 32-bit so the shift below is
  // unsigned (uint8_t would promote to int and overflow for a >= 128)
  uint32_t a = MIN(p >> 24u, custom_alpha);
  uint32_t rb = (a * (p & 0xFF00FFu)) >> 8u;
  uint32_t g = (a * (p & 0x00FF00u)) >> 8u;
  return (rb & 0xFF00FFu) | (g & 0x00FF00u) | (a << 24u);
}

/* fit w x h into target preserving the aspect ratio, never returning 0 */
static void iconscale(uint32_t w, uint32_t h, uint32_t target, uint32_t *cw,
                      uint32_t *ch) {
  if (w <= h) {
    *ch = target;
    *cw = w * target / h;
    if (*cw == 0)
      *cw = 1;
  } else {
    *cw = target;
    *ch = h * target / w;
    if (*ch == 0)
      *ch = 1;
  }
}

Picture geticonprop(Window win, unsigned int *picw, unsigned int *pich,
                    unsigned int alpha, int target) {
  int format;
  unsigned long n, extra, *p = NULL;
  Atom real;

  *picw = *pich = 0;
  if (XGetWindowProperty(dpy, win, netatom[NetWMIcon], 0L, LONG_MAX, False, AnyPropertyType,
               &real, &format, &n, &extra, (unsigned char **)&p) != Success)
    return None;
  if (n == 0 || format != 32) { XFree(p); return None; }

  unsigned long *bstp = NULL;
  uint32_t w, h, sz;
  {
    unsigned long *i; const unsigned long *end = p + n;
    uint32_t bstd = UINT32_MAX, d, m;
    for (i = p; i < end - 1; i += sz) {
      if ((w = *i++) >= 16384 || (h = *i++) >= 16384) { XFree(p); return None; }
      if ((sz = w * h) > end - i) break;
      if ((m = w > h ? w : h) >= (uint32_t)target && (d = m - target) < bstd) {
        bstd = d;
        bstp = i;
      }
    }
    if (!bstp) {
      for (i = p; i < end - 1; i += sz) {
        if ((w = *i++) >= 16384 || (h = *i++) >= 16384) { XFree(p); return None; }
        if ((sz = w * h) > end - i) break;
        if ((d = target - (w > h ? w : h)) < bstd) {
          bstd = d;
          bstp = i;
        }
      }
    }
    if (!bstp) { XFree(p); return None; }
  }

  if ((w = *(bstp - 2)) == 0 || (h = *(bstp - 1)) == 0) { XFree(p); return None; }

  uint32_t icw, ich;
  iconscale(w, h, (uint32_t)target, &icw, &ich);
  *picw = icw; *pich = ich;

  uint32_t i, *bstp32 = (uint32_t *)bstp;
  for (sz = w * h, i = 0; i < sz; ++i) bstp32[i] = prealpha(bstp[i], alpha);

  Picture ret = drw_picture_create_resized(drw, (char *)bstp, w, h, icw, ich);
  XFree(p);

  return ret;
}

/* turn an Imlib image into a client icon at the target size, in the same
   premultiplied ARGB form geticonprop() builds, and free the image. None when
   the image is unusable. */
static Picture loadiconimage(Imlib_Image im, unsigned int alpha, int target,
                             unsigned int *icw, unsigned int *ich) {
  Imlib_Image scaled;
  DATA32 *src, *buf;
  uint32_t w, h, cw, ch, i, sz;
  Picture pic;

  *icw = *ich = 0;
  if (!im)
    return None;
  if (target <= 0) {
    imlib_context_set_image(im);
    imlib_free_image_and_decache();
    return None;
  }
  imlib_context_set_image(im);
  imlib_image_set_has_alpha(1);
  w = (uint32_t)imlib_image_get_width();
  h = (uint32_t)imlib_image_get_height();
  if (w == 0 || h == 0) {
    imlib_free_image();
    return None;
  }
  iconscale(w, h, (uint32_t)target, &cw, &ch);
  /* scale first so an oversized source never turns into a full-resolution
     temporary buffer; the final picture is built from the target-sized data */
  scaled = imlib_create_cropped_scaled_image(0, 0, (int)w, (int)h, (int)cw,
                                             (int)ch);
  imlib_context_set_image(im);
  imlib_free_image_and_decache();
  if (!scaled)
    return None;
  imlib_context_set_image(scaled);
  imlib_image_set_has_alpha(1);
  src = imlib_image_get_data_for_reading_only();
  if (!src) {
    imlib_free_image_and_decache();
    return None;
  }
  sz = cw * ch;
  buf = ecalloc(sz, sizeof(DATA32));
  for (i = 0; i < sz; i++)
    buf[i] = prealpha(src[i], alpha);
  imlib_free_image_and_decache();
  pic = drw_picture_create_resized(drw, (char *)buf, cw, ch, cw, ch);
  free(buf);
  if (!pic)
    return None;
  *icw = cw;
  *ich = ch;
  return pic;
}

/* the .desktop fallback: load a client icon from an image file at the target
   size. None when the file is missing, unreadable or not an image Imlib2
   understands. */
static Picture loadiconfile(const char *path, unsigned int alpha, int target,
                            unsigned int *icw, unsigned int *ich) {
  Imlib_Image im;

  *icw = *ich = 0;
  if (!path || !*path || target <= 0)
    return None;
  im = imlib_load_image(path);
  if (!im)
    return None;
  return loadiconimage(im, alpha, target, icw, ich);
}

/* Net/IconThemeName from the _XSETTINGS_SETTINGS property on the XSettings
   manager's selection owner window. Read once after a successful lookup, so
   an xsettingsd that starts late is still picked up; empty means "fall back
   to the GTK settings files". */
static const char *xsetting_theme(void) {
  static Atom xs, sel;
  static char theme[256];
  static int loaded;
  int format;
  unsigned long n, extra;
  unsigned char *data = NULL;
  Atom actual;
  Window owner;

  if (loaded)
    return theme;
  if (!xs) {
    xs = XInternAtom(dpy, "_XSETTINGS_SETTINGS", False);
    sel = XInternAtom(dpy, "_XSETTINGS_S0", False);
  }
  owner = XGetSelectionOwner(dpy, sel);
  if (owner != None &&
      XGetWindowProperty(dpy, owner, xs, 0L, LONG_MAX, False, AnyPropertyType,
                         &actual, &format, &n, &extra, &data) == Success &&
      data && format == 8) {
    if (xsettings_string(data, n, "Net/IconThemeName", theme, sizeof theme))
      loaded = 1;
  }
  if (data)
    XFree(data);
  return loaded ? theme : "";
}

/* the .desktop icon for c at one target size: resolve the entry's Icon=
   (absolute path or a themed name) and load it. None when the class has no
   usable entry or the file cannot be decoded. */
static Picture getdesktopicon(Client *c, unsigned int alpha, int target,
                              unsigned int *icw, unsigned int *ich) {
  char path[1024];

  if (!deskicon_lookup(c->class, c->instance, target, xsetting_theme(), path,
                       sizeof path))
    return None;
  return loadiconfile(path, alpha, target, icw, ich);
}

/* ICCCM WM_HINTS icon: older clients publish icon_pixmap/icon_mask instead of
   _NET_WM_ICON. The pixmap is copied through Imlib2's drawable path and then
   goes through the same scaling/premultiply step as every other source. */
static Picture geticonhints(Client *c, unsigned int alpha, int target,
                            unsigned int *icw, unsigned int *ich) {
  XWMHints *hints;
  Picture pic = None;

  *icw = *ich = 0;
  hints = XGetWMHints(dpy, c->win);
  if (!hints)
    return None;
  if ((hints->flags & IconPixmapHint) && hints->icon_pixmap != None) {
    Window r;
    int x, y;
    unsigned int w, h, bw, depth;
    Imlib_Image im;

    if (XGetGeometry(dpy, hints->icon_pixmap, &r, &x, &y, &w, &h, &bw,
                     &depth) &&
        w > 0 && h > 0 && w < 4096 && h < 4096) {
      imlib_context_set_drawable(hints->icon_pixmap);
      im = imlib_create_image_from_drawable(hints->icon_mask, 0, 0, (int)w,
                                            (int)h, 0);
      if (im)
        pic = loadiconimage(im, alpha, target, icw, ich);
    }
  }
  XFree(hints);
  return pic;
}

/* a client icon at one target size: the themed .desktop icon first for
   consistency across a themed desktop, then the window's own _NET_WM_ICON,
   then the older ICCCM WM_HINTS icon. None when every source has nothing. */
static Picture geticon(Client *c, unsigned int alpha, int target,
                       unsigned int *icw, unsigned int *ich) {
  Picture pic = getdesktopicon(c, alpha, target, icw, ich);

  if (pic)
    return pic;
  pic = geticonprop(c->win, icw, ich, alpha, target);
  if (pic)
    return pic;
  return geticonhints(c, alpha, target, icw, ich);
}

int getrootptr(int *x, int *y) {
  int di;
  unsigned int dui;
  Window dummy;

  return XQueryPointer(dpy, root, &dummy, &dummy, x, y, &di, &di, &dui);
}

long getstate(Window w) {
  int format;
  long result = -1;
  unsigned char *p = NULL;
  unsigned long n, extra;
  Atom real;

  if (XGetWindowProperty(dpy, w, wmatom[WMState], 0L, 2L, False,
                         wmatom[WMState], &real, &format, &n, &extra, &p) != Success)
    return -1;
  if (n != 0 && format == 32)
    result = *(long *)p;
  XFree(p);
  return result;
}

/* read a saved hot-restart state property (list of longs) and remove it */
long getstateprop(Window w, const char *name, long *out, long maxvals) {
  Atom a = XInternAtom(dpy, name, False);
  Atom actual;
  int fmt;
  unsigned long n, extra;
  unsigned char *data = NULL;
  long i, nread = 0;

  if (XGetWindowProperty(dpy, w, a, 0, maxvals, False, XA_CARDINAL,
                         &actual, &fmt, &n, &extra, &data) != Success || !data || fmt != 32)
    goto cleanup;
  nread = MIN(n, maxvals);
  for (i = 0; i < nread; i++)
    out[i] = (long)((long *)data)[i];
cleanup:
  if (data)
    XFree(data);
  XDeleteProperty(dpy, w, a);
  return nread;
}

/* the one gap rule for the tray row: the bar-facing edge uses pill_gap,
   every later item uses tray_spacing */
static unsigned int systrayrowgap(int *first) {
  unsigned int gap = *first ? pill_gap : tray_spacing;

  *first = 0;
  return gap;
}

/* one trailing tray_spacing keeps the tray window and the bar reservation
   identical; empty rows reserve nothing */
static unsigned int systrayrowend(unsigned int w) {
  return w ? w + tray_spacing : 0;
}

/* width of the ordered tray row: pill_gap + visible icons + the fold
   chevron + spacing + the trailing tray_spacing. This is exactly the width
   the layout reserves, so the bar and the tray window agree. */
static unsigned int systrayrowwidth(void) {
  Client *i;
  unsigned int w = 0;
  int first = 1;
  int btnw = systraybtnw();

  if (!tray_show || !systray)
    return 0;
  for (i = systray->icons; i; i = i->next) {
    if (i->folded)
      continue;
    w += systrayrowgap(&first);
    w += i->w > 0 ? (unsigned int)i->w : 1;
  }
  if (btnw > 0) {
    w += systrayrowgap(&first);
    w += (unsigned int)btnw;
  }
  return systrayrowend(w);
}

unsigned int getsystraywidth() {
  return systrayrowwidth();
}

/* a tray icon folds unless its class is explicitly listed in tray_inline */
static int systrayfolded(Client *i) {
  unsigned int k;

  if (!tray_fold || !i)
    return 0;
  for (k = 0; tray_inline[k]; k++)
    if (strcasecmp(tray_inline[k], i->class) == 0)
      return 0;
  return 1;
}

static int systrayfoldcount(void) {
  Client *i;
  int n = 0;

  if (!tray_show || !systray)
    return 0;
  for (i = systray->icons; i; i = i->next)
    if (i->folded)
      n++;
  return n;
}

/* index of the dedicated "fold" entry: the chevron sits at that rank among
   the visible icons. The "..." entry stays a client wildcard/fallback. If
   the marker is absent, the chevron goes to the right end. */
static int systrayfoldrank(void) {
  unsigned int i;

  for (i = 0; tray_order[i]; i++)
    if (strcmp(tray_order[i], "fold") == 0)
      return (int)i;
  return -1;
}

/* icon-row height/width: the same square the tray gives its icons */
static int systraybtnw(void) {
  int w = bh - 2 * tray_pad;

  if (systrayfoldcount() <= 0)
    return 0;
  return w > 0 ? w : 1;
}

static int systrayicony(void) {
  int h = bh - 2 * tray_pad;

  if (h < 1)
    h = 1;
  return (bh - 2 * (int)bar_borderpx - h) / 2;
}

/* the chevron is a tray child, not a bar slot: create it on the same parent
   and visual as the icons so it scrolls and hides with the tray */
static int systraybtnvalid(void) {
  XWindowAttributes wa;

  if (!systray || !systray->btn)
    return 0;
  if (!XGetWindowAttributes(dpy, systray->btn, &wa)) {
    if (systray->btn_gc)
      XFreeGC(dpy, systray->btn_gc);
    systray->btn = None;
    systray->btn_gc = NULL;
    return 0;
  }
  return 1;
}

static void systraybtncreate(void) {
  XSetWindowAttributes wa;
  XClassHint ch = {"dwm-systray-fold", "dwm-systray-fold"};
  Visual *pv;
  unsigned int pd;
  Colormap pcm;
  Window parent;
  int w = systraybtnw();

  if (!tray_show || !systray || systray->btn || w <= 0)
    return;
  if (!(parent = traywin()))
    return;
  if (flatbar) {
    pv = visual;
    pd = depth;
    pcm = cmap;
  } else {
    pv = DefaultVisual(dpy, screen);
    pd = (unsigned int)DefaultDepth(dpy, screen);
    pcm = DefaultColormap(dpy, screen);
  }
  wa.background_pixmap = ParentRelative;
  wa.event_mask = ButtonPressMask | ExposureMask;
  wa.colormap = pcm;
  systray->btn = XCreateWindow(dpy, parent, 0, 0, (unsigned int)w,
                               (unsigned int)w, 0, pd, InputOutput, pv,
                               CWBackPixmap | CWEventMask | CWColormap, &wa);
  XSetClassHint(dpy, systray->btn, &ch);
  systray->btn_gc = XCreateGC(dpy, systray->btn, 0, NULL);
  systraybtnredraw();
}

static void systraybtnredraw(void) {
  XPoint p[3];
  Monitor *m;
  int w = systraybtnw();
  int cx, cy, half, dir;

  if (!systray || !systray->btn || !systray->btn_gc || w <= 0)
    return;
  cx = w / 2;
  cy = w / 2;
  half = w / 4;
  if (half < 2)
    half = 2;
  dir = systray->paneopen ? -1 : 1;
  if ((m = systraytomon(NULL)) && !m->topbar)
    dir = -dir;
  p[0].x = cx - half;
  p[0].y = cy - dir * 2;
  p[1].x = cx;
  p[1].y = cy + dir * 2;
  p[2].x = cx + half;
  p[2].y = cy - dir * 2;
  XClearWindow(dpy, systray->btn);
  XSetForeground(dpy, systray->btn_gc, scheme[SchemeSystray][ColFg].pixel);
  XSetLineAttributes(dpy, systray->btn_gc, 2, LineSolid, CapButt, JoinMiter);
  XDrawLines(dpy, systray->btn, systray->btn_gc, p, 3, CoordModeOrigin);
  XSetLineAttributes(dpy, systray->btn_gc, 1, LineSolid, CapButt, JoinMiter);
}

/* place visible icons and the fold chevron in tray_order order. x0 is the
   parent-relative start; returns the same total width systrayrowwidth()
   reserved. */
static unsigned int systrayrowplace(Monitor *m, int x0, int y, int mapall,
                                    int refresh) {
  XSetWindowAttributes wa;
  Client *i;
  unsigned int w = 0;
  int first = 1, placed = 0, btnw = systraybtnw();
  int foldrank = systrayfoldrank();

  if (!tray_show || !systray || !m)
    return 0;
  if (systray->btn)
    systraybtnvalid();
  if (btnw > 0 && !systray->btn) {
    systraybtncreate();
    if (!systray->btn)
      btnw = 0;
  }
  if (btnw == 0 && systray->btn) {
    XUnmapWindow(dpy, systray->btn);
    placed = 1;
  }
  for (i = systray->icons; i; i = i->next) {
    if (i->folded)
      continue;
    if (!placed && btnw > 0 &&
        (foldrank < 0 || trayrank(i->class) >= foldrank)) {
      w += systrayrowgap(&first);
      XMoveResizeWindow(dpy, systray->btn, x0 + (int)w, y,
                        (unsigned int)btnw, (unsigned int)btnw);
      if (mapall)
        XMapRaised(dpy, systray->btn);
      w += (unsigned int)btnw;
      placed = 1;
    }
    wa.background_pixel = scheme[SchemeSystray][ColBg].pixel;
    XChangeWindowAttributes(dpy, i->win, CWBackPixel, &wa);
    XSetWindowBackgroundPixmap(dpy, i->win, ParentRelative);
    if (mapall) {
      if (i->tags)
        XMapRaised(dpy, i->win);
      else
        XUnmapWindow(dpy, i->win);
    }
    w += systrayrowgap(&first);
    i->x = x0 + (int)w;
    i->y = y;
    XMoveResizeWindow(dpy, i->win, i->x, i->y,
                      i->w > 0 ? (unsigned int)i->w : 1,
                      i->h > 0 ? (unsigned int)i->h : 1);
    if (refresh)
      XClearArea(dpy, i->win, 0, 0, 0, 0, True);
    w += i->w > 0 ? (unsigned int)i->w : 1;
    if (i->mon != m)
      i->mon = m;
  }
  if (!placed && btnw > 0) {
    w += systrayrowgap(&first);
    XMoveResizeWindow(dpy, systray->btn, x0 + (int)w, y,
                      (unsigned int)btnw, (unsigned int)btnw);
    if (mapall)
      XMapRaised(dpy, systray->btn);
    w += (unsigned int)btnw;
  }
  if (systray->btn)
    systraybtnredraw();
  return systrayrowend(w);
}

/* folded icons keep a stable pane parent; toggling only maps the pane */
static Window systrayiconparent(Client *i) {
  if (i && i->folded) {
    systraypanecreate();
    if (systray && systray->pane)
      return systray->pane;
  }
  return traywin();
}

static int trayrank(const char *class) {
  unsigned int i;
  int fallback = -1;

  for (i = 0; tray_order[i]; i++) {
    if (strcmp(tray_order[i], "fold") == 0)
      continue; /* the chevron marker, not a client class */
    if (strcmp(tray_order[i], "...") == 0 && fallback < 0)
      fallback = (int)i;
    if (strcasecmp(class, tray_order[i]) == 0)
      return (int)i;
  }
  /* unlisted: use the "..." wildcard slot, otherwise the end */
  return fallback >= 0 ? fallback : (int)i;
}

int gettextprop(Window w, Atom atom, char *text, unsigned int size) {
  char **list = NULL;
  int n;
  XTextProperty name;

  if (!text || size == 0)
    return 0;
  text[0] = '\0';
  if (!XGetTextProperty(dpy, w, &name, atom) || !name.nitems)
    return 0;
  if (name.encoding == XA_STRING)
    strncpy(text, (char *)name.value, size - 1);
  else {
    if (XmbTextPropertyToTextList(dpy, &name, &list, &n) >= Success && n > 0 &&
        *list) {
      strncpy(text, *list, size - 1);
      XFreeStringList(list);
    }
  }
  text[size - 1] = '\0';
  XFree(name.value);
  return 1;
}

void grabbuttons(Client *c, int focused) {
  updatenumlockmask();
  {
    unsigned int i, j;
    unsigned int modifiers[] = {0, LockMask, numlockmask,
                                numlockmask | LockMask};
    XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
    /* NOTE: never grab on c->frame. The frame is our own window, so title
       clicks already reach us via its ButtonPressMask; a passive grab there
       would also swallow every click inside the client (ancestor grabs
       intercept descendant presses) and break all in-client mouse input. */
    if (!focused)
      XGrabButton(dpy, AnyButton, AnyModifier, c->win, False, BUTTONMASK,
                  GrabModeSync, GrabModeSync, None, None);
    for (i = 0; i < LENGTH(buttons); i++)
      if (buttons[i].click == ClkClientWin)
        for (j = 0; j < LENGTH(modifiers); j++)
          XGrabButton(dpy, buttons[i].button, buttons[i].mask | modifiers[j],
                      c->win, False, BUTTONMASK, GrabModeAsync, GrabModeSync,
                      None, None);
  }
}

void grabkeys(void) {
  updatenumlockmask();
  {
    unsigned int i, j;
    unsigned int modifiers[] = {0, LockMask, numlockmask,
                                numlockmask | LockMask};
    KeyCode code;

    XUngrabKey(dpy, AnyKey, AnyModifier, root);
    /* one table: a grab covers both the press and the release of a key */
    for (i = 0; i < LENGTH(keys); i++)
      if ((code = XKeysymToKeycode(dpy, keys[i].keysym)))
        for (j = 0; j < LENGTH(modifiers); j++)
          XGrabKey(dpy, code, keys[i].mod | modifiers[j], root, True,
                   GrabModeAsync, GrabModeAsync);
  }
}

void hideclient(Client *c) {
  int wassel;

  if (!c || HIDDEN(c))
    return;

  wassel = c == c->mon->sel;
  hidewin(c);
  if (wassel)
    focus(NULL);
  /* a non-selected client's tab and the occupancy counters still change, and
     no focus() ran to repaint the bar for it */
  arrange_(c->mon, wassel ? DRAW_TITLES : (DRAW_BAR | DRAW_TITLES));
}

void hide(const Arg *arg, unsigned int event) {
  (void)arg;
  hideclient(selmon->sel);
}

void hidewin(Client *c) {
  if (!c || HIDDEN(c))
    return;

#if HOVER_PREVIEWS
  takesnapshot(c);
#endif
  /* hiding unmaps the frame only; the client stays mapped inside it.
     Frame unmaps are ignored by unmapnotify, so no event juggling needed. */
  XUnmapWindow(dpy, c->frame);
  c->hidden = 1;
  setclientstate(c, IconicState);
  setwmstate(c, netatom[NetWMStateHidden], 1);
  // refresh tab icon after IconicState; alpha follows client state
  updateicon(c);
}

/* Desktop mode hides every client on one monitor; desktop_hidden marks
   exactly the clients it hid, so clients hidden by hand stay hidden. */
/* 1 if c is still managed on m */
static int managedon(Client *c, Monitor *m) {
  Client *i;

  if (!c || !m)
    return 0;
  for (i = m->clients; i && i != c; i = i->next)
    ;
  return i != NULL;
}

/* 1 if any monitor is in desktop mode; _NET_SHOWING_DESKTOP is a root-wide
   property while the mode itself is per-monitor */
static void updateshowingdesktop(void) {
  Monitor *m;
  unsigned long showing = 0;

  for (m = mons; m; m = m->next)
    if (m->desktop_mode) {
      showing = 1;
      break;
    }
  setstateprop(root, netatom[NetShowingDesktop], &showing, 1);
}

/* enter: hide every client on m, including the other tags, so a tag switch
   cannot reveal anything while the wallpaper is up. Clients hidden by hand
   before the mode started carry no marker and stay hidden on exit. */
static void desktopon(Monitor *m) {
  Client *c;

  if (m->desktop_mode)
    return;
  m->desktop_mode = 1;
  m->desktop_alert = 0;
  /* hidewin() refocuses/rearranges when it hides the selected client; drop
     the selection first and do the focus/arrange once after the loop */
  if (m->sel)
    unfocus(m->sel, 1);
  m->sel = NULL;
  for (c = m->clients; c; c = c->next)
    if (!HIDDEN(c)) {
      hidewin(c);
      c->desktop_hidden = 1;
    }
  focus(NULL);
  arrange_(m, DRAW_BAR | DRAW_TITLES);
  updateshowingdesktop();
}

/* leave: restore only the clients this mode hid, then let the current tagset
   decide what is visible. */
static void desktopoff(Monitor *m) {
  Client *c;

  if (!m->desktop_mode)
    return;
  m->desktop_mode = 0;
  m->desktop_alert = 0;
  for (c = m->clients; c; c = c->next) {
    if (!c->desktop_hidden)
      continue;
    c->desktop_hidden = 0;
    XMapWindow(dpy, c->frame);
    XMapWindow(dpy, c->win);
    c->hidden = 0;
    setclientstate(c, NormalState);
    setwmstate(c, netatom[NetWMStateHidden], 0);
    updateicon(c);
  }
  arrange_(m, DRAW_BAR | DRAW_TITLES);
  focus(NULL);
  restack_(m, 0);
  updateshowingdesktop();
}

/* shared client activation for EWMH, desktop mode and the switcher:
   jump to the client's monitor and tag, revive it when hidden, then focus
   and restack. Returns 0 when c is no longer managed. */
static int activateclient(Client *c, int quiet) {
  Monitor *m, *oldsel = selmon;
  int tag, plain;

  if (!c)
    return 0;
  for (m = mons; m && !managedon(c, m); m = m->next)
    ;
  if (!m)
    return 0;
  setcurrentmon(m);
  plain = quiet && m == oldsel;
  tag = tagindex(c->tags);
  if (tag >= 0 && !(c->tags & selmon->tagset[selmon->seltags])) {
    Arg a = {.ui = 1u << tag};

    view(&a, KeyPressMask);
    plain = 0;
  }
  if (HIDDEN(c)) {
    showwin(c);
    plain = 0;
  }
  if (plain && c->mon == selmon && ISVISIBLE(c))
    focus_(c, 1);
  else
    focus(c);
  restack_(selmon, 0);
  return 1;
}

/* toggle desktop mode on the selected monitor; grab-free, press only */
void desktoptoggle(const Arg *arg, unsigned int event) {
  (void)arg; (void)event;
  if (selmon->desktop_mode)
    desktopoff(selmon);
  else
    desktopon(selmon);
}

/* Window switcher {{{ */
/* Window switcher overlay: press grabs the keyboard and opens a centred
   list of every managed client (all monitors, all tags, MRU first with
   selmon's stack leading); grave cycles the highlight (Shift+grave goes
   back), releasing either Super commits to the highlighted client, Escape
   cancels.
   The list is a snapshot taken on entry, so windows opened or closed
   mid-hold never move the highlight; the commit target is re-validated. */
#define SWITCHER_MAX 256
static Window switchwin = None;
static Drw *switchdrw = NULL;
static Client *switcherlist[SWITCHER_MAX];
static int switchern = 0;
static int switchersel = 0;
static int switcheroff = 0;

static void switchercollect(void) {
  Monitor *m;
  Client *c;
  int i;

  switchern = 0;
  switchersel = 0;
  switcheroff = 0;
  /* selmon's stack leads, so the initial highlight (index 1) is the
     most-recently-used window next to the current one */
  for (i = 0; i < 2; i++)
    for (m = mons; m; m = m->next) {
      if ((i == 0) != (m == selmon))
        continue;
      for (c = m->stack; c && switchern < SWITCHER_MAX; c = c->snext) {
        updateicon(c);
        switcherlist[switchern++] = c;
      }
    }
}

static void switcherhide(void) {
  int i;

  if (switchwin != None)
    XUnmapWindow(dpy, switchwin);
  /* the switcher is the only place that previews a whole batch of windows at
     once, so drop the staging copies as soon as the overlay closes instead of
     keeping one full-size pixmap per window alive */
  for (i = 0; i < switchern; i++)
    if (switcherlist[i])
      freestage(switcherlist[i]);
}

/* centre the overlay on selmon and (re)create it at w x h */
static void switcherwin_prepare(unsigned int w, unsigned int h) {
  Monitor *m = selmon;
  XSetWindowAttributes wa = {.override_redirect = True,
                             .background_pixel = 0,
                             .border_pixel = 0,
                             .colormap = opaquecmap,
                             .event_mask = NoEventMask};
  int x = m->mx + (m->mw - (int)w) / 2;
  int y = m->my + (m->mh - (int)h) / 2;

  if (!switchwin) {
    switchwin = XCreateWindow(dpy, root, x, y, w, h, 0, opaquedepth, InputOutput,
                              opaquevisual,
                              CWOverrideRedirect | CWBackPixel |
                                  CWBorderPixel | CWColormap | CWEventMask,
                              &wa);
    XStoreName(dpy, switchwin, "dwm-switcher");
    XChangeProperty(dpy, switchwin, netatom[NetWMWindowType], XA_ATOM, 32,
                    PropModeReplace,
                    (unsigned char *)&netatom[NetWMWindowTypeTooltip], 1);
    switchdrw = drw_create(dpy, screen, switchwin, w, h, opaquevisual, opaquedepth, opaquecmap);
    drw_setfontset(switchdrw, fonts_set);
  }
  drw_resize(switchdrw, w, h);
  XMoveResizeWindow(dpy, switchwin, x, y, w, h);
}

/* keep the selected row inside the visible rows */
static void switcherclamp(int cols, int rows) {
  int totalrows = (switchern + cols - 1) / cols;
  int selrow = switchersel / cols;

  if (selrow < switcheroff)
    switcheroff = selrow;
  if (selrow >= switcheroff + rows)
    switcheroff = selrow - rows + 1;
  if (switcheroff > totalrows - rows)
    switcheroff = totalrows - rows;
  if (switcheroff < 0)
    switcheroff = 0;
}

/* Windows-style thumbnail cards in a grid: cards wrap to the next row when
   they no longer fit the monitor width; rows scroll only when they exceed the
   monitor height. Always thumbnails (with hoverpreview's own icon/placeholder
   fallback); the window icon shares the title row below each card. */
static void switcherdraw(void) {
  Monitor *m = selmon;
  Client *c;
  Picture ic = None;
  unsigned int w, h, iw = 0, ih = 0;
  int lh, pad, gap, previeww, cardw, cardh, thumbh, cols, totalrows, maxrows;
  int rows, r, col, idx, cx, cy;
  int avail, ty, tw2, th2, isz, trow;
  unsigned int tw;
  char titlebuf[512];

  if (switchern <= 0)
    return;
  lh = (int)drw->fonts->h;
  pad = 12;
  gap = 10;
  previeww = MAX((int)switcher_preview_w, 112);
  cardw = previeww + 8;
  thumbh = previeww * 9 / 16;
  /* title row: icon + title share one line; the row fits the icon box
     so a taller icon never bleeds into the thumbnail */
  isz = (int)ICONSIZE;
  trow = MAX(lh, isz + 2);
  cardh = thumbh + trow + 12;
  cols = (m->mw - 160) / (cardw + gap);
  if (cols < 1)
    cols = 1;
  if (cols > switchern)
    cols = switchern;
  totalrows = (switchern + cols - 1) / cols;
  maxrows = (m->mh - 80) / (cardh + gap);
  if (maxrows < 1)
    maxrows = 1;
  rows = MIN(totalrows, maxrows);
  switcherclamp(cols, rows);
  w = (unsigned int)(cols * (cardw + gap) - gap + pad * 2);
  h = (unsigned int)(rows * cardh + (rows - 1) * gap + pad * 2);
  switcherwin_prepare(w, h);
  drw_setscheme(switchdrw, winscheme[SchemeTooltip]);
  drw_rect(switchdrw, 0, 0, w, h, 1, 1); /* solid background */
  for (r = 0; r < rows; r++) {
    for (col = 0; col < cols; col++) {
      int scm, tx;

      idx = (switcheroff + r) * cols + col;
      if (idx >= switchern)
        break;
      c = switcherlist[idx];
      if (!c)
        continue;
      cx = pad + col * (cardw + gap);
      cy = pad + r * (cardh + gap);
      scm = (idx == switchersel) ? SchemeSel : (HIDDEN(c) ? SchemeHid : SchemeNorm);
      drw_setscheme(switchdrw, winscheme[scm]);
      drw_rect(switchdrw, (unsigned int)cx, (unsigned int)cy,
               (unsigned int)cardw, (unsigned int)cardh, 1, 1);
      /* keep the aspect ratio: fit the sampled client contents into the thumb
         box and centre the result (letterbox), never stretch. c->w/h describe
         the frame; hoverpreview samples c->win below the titlebar, so use the
         contents here or the image stretches when a titlebar is shown */
      tw2 = previeww;
      th2 = thumbh;
      {
        int cw, ch;

        clientcontentsize(c, &cw, &ch);
        if ((long)cw * th2 > (long)ch * tw2)
          th2 = (ch * tw2 + cw / 2) / cw;
        else
          tw2 = (cw * th2 + ch / 2) / ch;
      }
      if (tw2 < 1)
        tw2 = 1;
      if (th2 < 1)
        th2 = 1;
      hoverpreview(switchdrw, c, cx + 4 + (previeww - tw2) / 2,
                   cy + 4 + (thumbh - th2) / 2, tw2, th2);
      /* title row: the window icon left of the title, so same-titled
         windows stay identifiable; the icon+title group is centred as
         one block, so the gap between them stays ICONSPACING */
      ty = cy + 4 + thumbh + 4;
      if (tabicon_get(c, scm, &ic, &iw, &ih) && ic != None) {
        avail = previeww - isz - ICONSPACING;
      } else {
        iw = 0;
        avail = previeww;
      }
      hoverellipsize(c->name, titlebuf, sizeof titlebuf, avail);
      tw = drw_fontset_getwidth(switchdrw, titlebuf);
      if ((int)tw > avail)
        tw = (unsigned int)avail;
      tx = cx + 4 + (avail - (int)tw) / 2;
      if (iw) {
        drw_pic(switchdrw, tx + (isz - (int)iw) / 2,
                ty + (trow - (int)ih) / 2, iw, ih, ic);
        tx += isz + ICONSPACING;
      }
      drw_text(switchdrw, tx, ty, tw, (unsigned int)trow, 0, titlebuf, 0, 0);
    }
  }
  /* map before copying: draws on an unmapped window are discarded on the
     first map, so the server processes map + copy in order, no flash */
  XMapRaised(dpy, switchwin);
  drw_map(switchdrw, switchwin, 0, 0, w, h);
  XFlush(dpy);
}

static void switchercommit(Client *c) {
  activateclient(c, 1);
}

/* the switcher row in keys[] is the single source of truth: its key
   cycles the highlight, its modifiers are the hold that commits. */
static const Key *switcherkey(void) {
  unsigned int i;

  for (i = 0; i < LENGTH(keys); i++)
    if (keys[i].func == switcher)
      return &keys[i];
  return NULL;
}

void switcher(const Arg *arg, unsigned int event) {
  XEvent ev;
  KeySym keysym;
  const Key *row;
  int commit = 0;

  (void)arg;
  if (event != KeyPressMask)
    return;
  row = switcherkey();
  if (!row)
    return;
  switchercollect();
  if (switchern < 2)
    return;
  if (XGrabKeyboard(dpy, root, False, GrabModeAsync, GrabModeAsync,
                    CurrentTime) != GrabSuccess)
    return;
  switchersel = 1;
  switcherdraw();
  for (;;) {
    XMaskEvent(dpy, KeyPressMask | KeyReleaseMask | ExposureMask |
                        SubstructureRedirectMask, &ev);
    if (ev.type == KeyPress) {
      keysym = XKeycodeToKeysym(dpy, (KeyCode)ev.xkey.keycode, 0);
      if (keysym == XK_Escape) {
        break;
      } else if (keysym == row->keysym) {
        if (ev.xkey.state & ShiftMask)
          switchersel--;
        else
          switchersel++;
        switchersel = (switchersel + switchern) % switchern;
        switcherdraw();
      }
    } else if (ev.type == KeyRelease) {
      /* the hold ends once none of the row's modifiers remain held, so
         stray releases (Shift taps while cycling) never commit early */
      keysym = XKeycodeToKeysym(dpy, (KeyCode)ev.xkey.keycode, 0);
      if (IsModifierKey(keysym)) {
        Window ro, ch;
        int rx, ry, wx, wy;
        unsigned int mask;
        if (XQueryPointer(dpy, root, &ro, &ch, &rx, &ry, &wx, &wy, &mask) &&
            !(CLEANMASK(mask) & CLEANMASK(row->mod))) {
          commit = 1;
          break;
        }
      }
    } else if (ev.type == ConfigureRequest || ev.type == Expose ||
               ev.type == MapRequest || ev.type == ClientMessage) {
      handler[ev.type](&ev);
    }
  }
  XUngrabKeyboard(dpy, CurrentTime);
  switcherhide();
  if (commit && switchersel < switchern && switcherlist[switchersel])
    switchercommit(switcherlist[switchersel]);
}
/* Window switcher }}} */

void incnmaster(const Arg *arg, unsigned int event) {
  selmon->nmaster = selmon->pertag->nmasters[selmon->pertag->curtag] =
      MAX(selmon->nmaster + arg->i, 0);
  arrange(selmon);
}

#ifdef XINERAMA
static int isuniquegeom(XineramaScreenInfo *unique, size_t n,
                        XineramaScreenInfo *info) {
  while (n--)
    if (unique[n].x_org == info->x_org && unique[n].y_org == info->y_org &&
        unique[n].width == info->width && unique[n].height == info->height)
      return 0;
  return 1;
}
#endif /* XINERAMA */

/* press dispatch: the row matches the modifier mask exactly. Release
   handling belongs to the switcher, which grabs the device and waits for
   the release itself, so keys[] is press-only and needs no per-row event
   column. */
void keyevent(XEvent *e) {
  unsigned int i;
  KeySym keysym;
  XKeyEvent *kev = &e->xkey;

  keysym = XKeycodeToKeysym(dpy, (KeyCode)kev->keycode, 0);
  for (i = 0; i < LENGTH(keys); i++)
    if (keysym == keys[i].keysym &&
        CLEANMASK(keys[i].mod) == CLEANMASK(kev->state))
      keys[i].func(&(keys[i].arg), KeyPressMask);
}

/* ask c to close (WM_DELETE_WINDOW), killing it as a fallback. Does not
   touch focus/selmon, so it is safe for background clients too. */
void closeclient(Client *c) {
  if (!c)
    return;
  if (!sendevent(c->win, wmatom[WMDelete], NoEventMask,
                 wmatom[WMDelete], CurrentTime, 0, 0, 0)) {
    XGrabServer(dpy);
    XSetErrorHandler(xerrordummy);
    XSetCloseDownMode(dpy, DestroyAll);
    XKillClient(dpy, c->win);
    XSync(dpy, False);
    XSetErrorHandler(xerror);
    XUngrabServer(dpy);
  }
}

void killclient(const Arg *arg, unsigned int event) {
  if (!selmon->sel)
    return;

  if (selmon->hidsel) selmon->hidsel = 0;
  closeclient(selmon->sel);
}

/* copy an "#RRGGBB" resource value into dest; invalid values are ignored */
static void xrdb_color(XrmDatabase xrdb, const char *name, char *dest) {
  char *type;
  XrmValue value;

  if (XrmGetResource(xrdb, name, NULL, &type, &value) != True ||
      !ishexcolor(value.addr))
    return;
  strncpy(dest, value.addr, 7);
  dest[7] = '\0';
}

/* read the root RESOURCE_MANAGER property directly; XResourceManagerString
   caches the value from XOpenDisplay and would return the startup palette */
static char *rootresourcemanager(void) {
  Atom type;
  int format;
  unsigned long n, after;
  unsigned char *prop = NULL;
  char *res;

  if (XGetWindowProperty(dpy, DefaultRootWindow(dpy), XA_RESOURCE_MANAGER, 0,
                         0x1fffffffL, False, XA_STRING, &type, &format, &n,
                         &after, &prop) != Success)
    return NULL;
  if (!prop || type != XA_STRING || format != 8 || n == 0) {
    if (prop)
      XFree(prop);
    return NULL;
  }
  res = ecalloc(n + 1, 1);
  memcpy(res, prop, n);
  XFree(prop);
  return res;
}

void loadxrdb(void) {
  XrmDatabase xrdb;
  char *resm = rootresourcemanager();

  if (resm == NULL)
    return;
  xrdb = XrmGetStringDatabase(resm);
  free(resm);
  if (xrdb == NULL)
    return;
  xrdb_color(xrdb, "palette.color0", col_black);
  xrdb_color(xrdb, "palette.color1", col_red);
  xrdb_color(xrdb, "palette.color2", col_green);
  xrdb_color(xrdb, "palette.color3", col_yellow);
  xrdb_color(xrdb, "palette.color4", col_blue);
  xrdb_color(xrdb, "palette.color5", col_magenta);
  xrdb_color(xrdb, "palette.color6", col_cyan);
  xrdb_color(xrdb, "palette.color7", col_white);
  XrmDestroyDatabase(xrdb);
}

static char *xrdb_string(XrmDatabase xrdb, const char *name) {
  char *type, *s;
  XrmValue value;
  size_t len;

  if (!XrmGetResource(xrdb, name, NULL, &type, &value) || !value.addr)
    return NULL;
  len = 0;
  while (len < value.size && value.addr[len])
    len++;
  while (len > 0 && (value.addr[len - 1] == ' ' || value.addr[len - 1] == '\t'))
    len--;
  if (len == 0)
    return NULL;
  s = ecalloc(len + 1, 1);
  memcpy(s, value.addr, len);
  return s;
}

static void loadcursorresources(void) {
  XrmDatabase xrdb;
  XrmValue value;
  char *resm, *theme = NULL, *type, *s;
  const char *env;
  int size = 0;

  if ((env = getenv("XCURSOR_THEME")) && *env) {
    theme = ecalloc(strlen(env) + 1, 1);
    strcpy(theme, env);
  }
  if ((env = getenv("XCURSOR_SIZE")) && atoi(env) > 0)
    size = atoi(env);
  if (!theme || size <= 0) {
    resm = rootresourcemanager();
    if (resm) {
      xrdb = XrmGetStringDatabase(resm);
      free(resm);
      if (xrdb) {
        if (!theme)
          theme = xrdb_string(xrdb, "Xcursor.theme");
        if (size <= 0 && XrmGetResource(xrdb, "Xcursor.size", NULL, &type, &value) && value.addr) {
          s = ecalloc(value.size + 1, 1);
          memcpy(s, value.addr, value.size);
          size = atoi(s);
          free(s);
          if (size <= 0 || size > 1024)
            size = 0;
        }
        XrmDestroyDatabase(xrdb);
      }
    }
  }
  if (!theme) {
    env = cursortheme ? cursortheme : XcursorGetTheme(dpy);
    if (!env || !*env)
      env = "default";
    theme = ecalloc(strlen(env) + 1, 1);
    strcpy(theme, env);
  }
  if (size <= 0)
    size = cursorsize > 0 ? cursorsize : XcursorGetDefaultSize(dpy);
  if (!cursortheme || cursorsize != size || strcmp(cursortheme, theme) != 0)
    cursorsdirty = 1;
  free(cursortheme);
  cursortheme = theme;
  cursorsize = size;
}


void layoutmenu(const Arg *arg, unsigned int event) {
  FILE *p;
  char c[16], *s;
  int i;

  if (!(p = popen(layoutmenu_cmd, "r")))
    return;
  s = fgets(c, sizeof(c), p);
  pclose(p);

  if (!s || *s == '\0' || c[0] == '\0')
    return;

  i = atoi(c);
  if (i < 0 || i >= (int)LENGTH(layouts))
    return;
  setlayout(&((Arg){.v = &layouts[i]}), KeyPressMask);
}

/* shrink a floating frame proportionally until it fits the monitor, so an
   oversized request (e.g. a huge video) stays fully visible and grabbable.
   Only the client area scales, keeping its aspect; the titlebar stays on top
   at full height. No-op when the frame already fits. */
static void fitmonitor(Client *c) {
  int th = titleh(c);
  int cw = c->w, ch = c->h - th;
  int maxw = c->mon->mw - 2 * c->bw;
  int maxh = c->mon->mh - 2 * c->bw - th;

  if (cw <= 0 || ch <= 0 || maxw <= 0 || maxh <= 0)
    return;
  if (cw <= maxw && ch <= maxh)
    return;
  /* binding constraint in pure integer arithmetic */
  if ((long)maxw * ch <= (long)maxh * cw) {
    c->w = maxw;
    c->h = (int)((long)ch * maxw / cw) + th;
  } else {
    c->w = (int)((long)cw * maxh / ch);
    c->h = maxh + th;
  }
  c->w = MAX(c->w, 1);
  c->h = MAX(c->h - th, 1) + th;
}

void manage(Window w, XWindowAttributes *wa, int mapped) {
  Client *c, *t = NULL;
  Window trans = None;

  /* InputOnly windows have no drawable contents and must never become
     clients: there is nothing to frame, tab or sample from them */
  if (!wa || wa->class == InputOnly)
    return;

  c = ecalloc(1, sizeof(Client));
  c->win = w;
  /* geometry */
  c->x = c->oldx = wa->x;
  c->y = c->oldy = wa->y;
  c->w = c->oldw = wa->width;
  c->h = c->oldh = wa->height;
  c->oldbw = wa->border_width;
  c->cfact = 1.0;
  c->icon_alpha = 0;
  /* hidden state is only meaningful when adopting a pre-existing window (scan):
     a MapRequest is explicit intent to be visible, and unmanage() writes
     WithdrawnState itself, so trusting it there would leave the client hidden */
  c->hidden = !mapped && ISHIDDENSTATE(getstate(w));

  updatetitle(c);
  if (XGetTransientForHint(dpy, w, &trans) && (t = wintoclient(trans))) {
    c->mon = t->mon;
    c->tags = t->tags;
    applyrules(c);   /* match class/border rules (e.g. borderrule bw) */
    c->mon = t->mon; /* ...but stay with the parent window */
    c->tags = t->tags;
  } else {
    c->mon = selmon;
    {
      long monnum;
      if (getstateprop(w, "_DWM_MONITOR", &monnum, 1)) {
        Monitor *m;
        for (m = mons; m && m->num != (int)monnum; m = m->next);
        if (m)
          c->mon = m;
      }
    }
    applyrules(c);
    {
      long tag;
      if (getstateprop(w, "_DWM_TAG", &tag, 1))
        c->tags = (unsigned int)tag;
    }
  }

  /* a client born while the monitor shows the desktop must not appear: the
     HIDDEN branch below writes Iconic/_NET_WM_STATE_HIDDEN, the map block
     skips it and focus(NULL) will not pick it */
  if (c->mon->desktop_mode) {
    c->hidden = 1;
    c->desktop_hidden = 1;
  }

  c->x = MAX(MIN(c->x ,c->mon->mx + c->mon->mw - WIDTH(c)), c->mon->mx);
  c->y = MAX(MIN(c->y, c->mon->my + c->mon->mh - HEIGHT(c)), c->mon->my);

  /* resolve titlebar opt-out (rule override + motif/gtk hints) first:
     the frame grows by titleh() below only when a title is wanted */
  updatenodecor(c);

  /* wa->width/height is the size the client asked for; the frame wraps it
     and the titlebar (when enabled) comes on top inside the frame */
  c->h = c->oldh = c->h + titleh(c);
  createframe(c);
  XSetWindowBorder(dpy, c->frame, winscheme[SchemeNorm][ColBorder].pixel);
  updatewindowtype(c);
  updatesizehints(c);
  updatewmhints(c);
  setframeextents(c);
  syncattention(c);
  XSelectInput(dpy, w, EnterWindowMask | FocusChangeMask |
               PropertyChangeMask | StructureNotifyMask);
  grabbuttons(c, 0);
  if (!c->isfloating)
    c->isfloating = c->oldstate = trans != None || c->isfixed;
  {
    long fl;
    if (getstateprop(w, "_DWM_FLOATING", &fl, 1))
      c->isfloating = c->oldstate = (int)fl;
  }
  /* _DWM_FULLSCREEN layout: [isfullscreen, oldx, oldy, oldw, oldh,
     oldstate, oldbw] — pre-fullscreen geometry lost on hot-restart,
     needed by setfullscreen() to restore the client on exit. */
  {
    long fstate[7];
    long n = getstateprop(w, "_DWM_FULLSCREEN", fstate, 7);
    if (n > 0 && fstate[0]) {
      c->isfullscreen = 1;
      if (n >= 5) {
        c->oldx = (int)fstate[1];
        c->oldy = (int)fstate[2];
        c->oldw = (int)fstate[3];
        c->oldh = (int)fstate[4];
      }
      if (n >= 6)
        c->oldstate = (int)fstate[5];
      if (n >= 7)
        c->oldbw = (int)fstate[6];
    }
  }
  if (c->isfloating && !c->isfullscreen)
    fitmonitor(c); /* first: right/bottom below need the fitted size */
  if (c->isfloating) {
    /* c->x/y/w describe the frame now (c->h already grew by titleh above),
       but the client's request was for its own area: keep that area where it
       was asked to be. An edge request means "no position", so centre the
       client area instead of the frame. The clamp above parks an off-monitor
       request at the border, borders included (WIDTH/HEIGHT): test that parked
       geometry, or a window shoved into the corner by clamping would stick
       there instead of being centred. */
    int th = titleh(c);
    int right = c->mon->mx + c->mon->mw - WIDTH(c);
    /* HEIGHT grew by th after the clamp ran, so the clamp-time bottom edge
       sits th higher */
    int bottom = c->mon->my + c->mon->mh - (HEIGHT(c) - th);

    if (c->x == c->mon->mx || c->x == right)
      c->x = c->mon->mx + (c->mon->mw - c->w) / 2;
    if (c->y == c->mon->my + bh || c->y == c->mon->my || c->y == bottom)
      c->y = c->mon->my + (c->mon->mh - c->h) / 2 - th / 2;
    else {
      /* explicit position: grow the frame upward so the client area stays
         where it was asked to be */
      c->y -= th;
      if (c->y < c->mon->my)
        c->y = c->mon->my; /* keep the titlebar on screen */
    }
  }
  configure(c); /* propagates border_width, if size doesn't change */
  policy_attach_top ? attach(c) : attachbottom(c);
  attachstack(c);
  updatewmdesktop(c);
  updateclientlist();
  if (HIDDEN(c)) {
    setclientstate(c, IconicState);
    setwmstate(c, netatom[NetWMStateHidden], 1);
  } else {
    setclientstate(c, NormalState);
    setwmstate(c, netatom[NetWMStateHidden], 0);
  }
  if (c->mon == selmon)
    unfocus(selmon->sel, 0);
  c->mon->sel = c;
  arrange(c->mon);
  if (!HIDDEN(c)) {
    XMapWindow(dpy, c->frame);
    XMapWindow(dpy, c->win);
    drawtitle(c);
  }
  focus(NULL);
  runwindowhook(c, "open");
}

void mappingnotify(XEvent *e) {
  XMappingEvent *ev = &e->xmapping;

  XRefreshKeyboardMapping(ev);
  if (ev->request == MappingKeyboard)
    grabkeys();
}

void maprequest(XEvent *e) {
  static XWindowAttributes wa;
  XMapRequestEvent *ev = &e->xmaprequest;

  Client *i, *c;
  if (tray_show && (i = wintosystrayicon(ev->window))) {
    sendevent(i->win, netatom[Xembed], StructureNotifyMask, CurrentTime,
              XEMBED_WINDOW_ACTIVATE, 0, systrayiconparent(i),
              XEMBED_EMBEDDED_VERSION);
    updatesystray(1);
    return; /* docked icons are not regular clients; never manage them,
               or a self-mapping icon would be stolen into a frame */
  }

  if (!XGetWindowAttributes(dpy, ev->window, &wa) || wa.override_redirect)
    return;
  if (wa.class == InputOnly) {
    /* InputOnly windows carry no contents: there is nothing to frame, tab
       or preview, so just let them be mapped */
    XMapWindow(dpy, ev->window);
    return;
  }
  if ((c = wintoclient(ev->window))) {
    /* desktop mode keeps a remapped client hidden; a client already hidden
       by hand stays unmarked so it does not reappear on toggle off */
    if (c->mon->desktop_mode) {
      if (!HIDDEN(c)) {
        hidewin(c);
        c->desktop_hidden = 1;
      }
      return;
    }
    /* remap request for a managed client (e.g. tray show after Withdrawn) */
    if (!HIDDEN(c) && getstate(c->win) == NormalState)
      return;
    XMapWindow(dpy, c->frame);
    XMapWindow(dpy, ev->window);
    drawtitle(c);
    c->hidden = 0;
    setclientstate(c, NormalState);
    setwmstate(c, netatom[NetWMStateHidden], 0);
    updateicon(c);
    arrange(c->mon);
    drawbars();
    return;
  }
  manage(ev->window, &wa, 1);
}

void monocle(Monitor *m) {
  unsigned int n = 0;
  int oh = 0, ov = 0, ih = 0, iv = 0;
  Client *c;
  /* inset by the outer gaps only when acting as the maximize (mode 2) host
     layout; plain [M] and fullscreen also run this layout but at mode 0 and
     should stay edge-to-edge */
  int gaps = (m->pertag->focusmaster[m->pertag->curtag] == 2);

  for (c = m->clients; c; c = c->next)
    if (ISVISIBLE(c))
      n++;
  if (n > 0) /* override layout symbol */
    snprintf(m->ltsymbol, sizeof m->ltsymbol, "[%d]", n);
  if (gaps)
    getgaps(m, &oh, &ov, &ih, &iv, &n);
  for (c = nexttiled(m->clients); c; c = nexttiled(c->next))
    resize(c, m->wx + ov, m->wy + oh, m->ww - 2 * ov - 2 * c->bw,
           m->wh - 2 * oh - 2 * c->bw, 0);
}

void motionnotify(XEvent *e) {
  static Monitor *mon = NULL;
  Monitor *m;
  XMotionEvent *ev = &e->xmotion;

#if HOVER_PREVIEWS
  if (ev->window == selmon->barwin) {
    /* moving between tabs while hovering */
    hoverupdate(selmon, ev->x);
    return;
  }
#endif
  if (ev->window != root)
    return;
  if ((m = recttomon(ev->x_root, ev->y_root, 1, 1)) != mon && mon) {
    unfocus(selmon->sel, 1);
    selmon = m;
    focus(NULL);
  }
  mon = m;
}

void movemouse(const Arg *arg, unsigned int event) {
  int x, y, ocx, ocy, nx, ny;
  Client *c;
  Monitor *m;
  XEvent ev;
  Time lasttime = 0;

  if (!(c = selmon->sel))
    return;
  if (c->isfullscreen) /* no support moving fullscreen windows by mouse */
    return;
  restack(selmon);
  ocx = c->x;
  ocy = c->y;
  if (XGrabPointer(dpy, root, False, MOUSEMASK, GrabModeAsync, GrabModeAsync,
                   None, cursor[CurMove]->cursor, CurrentTime) != GrabSuccess)
    return;
  if (!getrootptr(&x, &y))
    return;
  do {
    XMaskEvent(dpy, MOUSEMASK | ExposureMask | SubstructureRedirectMask, &ev);
    switch (ev.type) {
    case ConfigureRequest:
    case Expose:
    case MapRequest:
      handler[ev.type](&ev);
      break;
    case MotionNotify:
      if ((ev.xmotion.time - lasttime) <= (1000 / refreshrate))
        continue;
      lasttime = ev.xmotion.time;

      nx = ocx + (ev.xmotion.x - x);
      ny = ocy + (ev.xmotion.y - y);
      if (abs(selmon->wx - nx) < snap)
        nx = selmon->wx;
      else if (abs((selmon->wx + selmon->ww) - (nx + WIDTH(c))) < snap)
        nx = selmon->wx + selmon->ww - WIDTH(c);
      if (abs(selmon->wy - ny) < snap)
        ny = selmon->wy;
      else if (abs((selmon->wy + selmon->wh) - (ny + HEIGHT(c))) < snap)
        ny = selmon->wy + selmon->wh - HEIGHT(c);
      if (!c->isfloating && selmon->lt[selmon->sellt]->arrange &&
          (abs(nx - c->x) > snap || abs(ny - c->y) > snap))
        togglefloatingclient(c);
      if (!selmon->lt[selmon->sellt]->arrange || c->isfloating)
        resize(c, nx, ny, c->w, c->h, 1);
      break;
    }
  } while (ev.type != ButtonRelease);
  XUngrabPointer(dpy, CurrentTime);
  if ((m = recttomon(c->x, c->y, c->w, c->h)) != selmon) {
    sendmon(c, m);
    selmon = m;
    focus(NULL);
  }
}

Client *nexttiled(Client *c) {
  for (; c && (c->isfloating || !ISVISIBLE(c) || HIDDEN(c)); c = c->next)
    ;
  return c;
}

void pop(Client *c) {
  if (!c || !c->mon)
    return;
  detach(c);
  attach(c);
  focus(c);
  arrange_(c->mon, DRAW_TITLES);
}

void propertynotify(XEvent *e) {
  Client *c;
  Window trans;
  XPropertyEvent *ev = &e->xproperty;

  if (tray_show && (c = wintosystrayicon(ev->window))) {
    int dirty = 0;
    if (ev->atom == XA_WM_NORMAL_HINTS) {
      updatesizehints(c);
      updatesystrayicongeom(c, c->w, c->h);
      dirty = 1;
    } else if (ev->atom == xatom[XembedInfo]) {
      updatesystrayiconstate(c, ev);
      dirty = 1;
    }
    if (dirty)
      updatesystray(3);
  }

  if ((ev->window == root) && (ev->atom == XA_WM_NAME))
    updatestatus();
  else if (ev->state == PropertyDelete && ev->atom != wmatom[WMState] &&
           ev->atom != netatom[NetWMState] &&
           ev->atom != motifwmhints && ev->atom != gtkframeextents)
    return; /* ignore (but decor-hint removal must re-resolve the title) */
  else if ((c = wintoclient(ev->window))) {
    if (ev->atom == wmatom[WMState]) {
      /* WM_STATE can be rewritten by the client or external tools
         (e.g. tray clients hiding with Withdrawn);
         re-sync the cached hidden flag so HIDDEN() stays accurate */
      int hid = ISHIDDENSTATE(getstate(c->win));
      if (hid != c->hidden) {
        if (hid) {
          hidewin(c);
          arrange(c->mon);
        } else
          showwin(c);
        drawbars();
      }
    }
    switch (ev->atom) {
    default:
      break;
    case XA_WM_TRANSIENT_FOR:
      if (!c->isfloating && (XGetTransientForHint(dpy, c->win, &trans)) &&
          (c->isfloating = (wintoclient(trans)) != NULL))
        arrange(c->mon);
      break;
    case XA_WM_NORMAL_HINTS: {
      float mina = c->mina, maxa = c->maxa;
      int minw = c->minw, minh = c->minh, maxw = c->maxw, maxh = c->maxh;
      int basew = c->basew, baseh = c->baseh;
      int incw = c->incw, inch = c->inch;

      c->hintsvalid = 0;
      updatesizehints(c);
      /* Aspect-locked clients (scrcpy by default) rewrite
         WM_NORMAL_HINTS to the new orientation's ratio right before
         resizing themselves.  Re-applying a swapped aspect to the old
         geometry squeezes one dimension, so only honour other changes
         (e.g. a raised minimum size) immediately; the client's own
         ConfigureRequest follows for the aspect case. */
      if (c->isfloating && !c->isfullscreen && ISVISIBLE(c) &&
          ((c->mina == mina && c->maxa == maxa) ||
           c->minw != minw || c->minh != minh ||
           c->maxw != maxw || c->maxh != maxh ||
           c->basew != basew || c->baseh != baseh ||
           c->incw != incw || c->inch != inch))
        resize(c, c->x, c->y, c->w, c->h, 1);
      break;
    }
    case XA_WM_HINTS:
      updatewmhints(c);
      /* the hint may carry a new ICCCM icon, so rebuild it and repaint */
      c->icon_alpha = 0;
      updateicon(c);
      drawbars();
      drawtitle(c);
      break;
    }
    if (ev->atom == XA_WM_NAME || ev->atom == netatom[NetWMName]) {
      updatetitle(c);
      if (c == c->mon->sel && !c->isfullscreen && strstr(tab_text, "{title}"))
        drawbar(c->mon);
    } else if (ev->atom == netatom[NetWMIcon]) {
      c->icon_alpha = 0;
      updateicon(c);
      if (c == c->mon->sel && !c->isfullscreen)
        drawbar(c->mon);
      drawtitle(c);
    } else if (ev->atom == netatom[NetWMState]) {
      /* EWMH attention flag set/unset at runtime: mirror into urgency */
      syncattention(c);
      drawbars();
    } else if (ev->atom == motifwmhints || ev->atom == gtkframeextents) {
      /* self-decoration hints (un)set at runtime: grow/shrink the frame */
      int old = c->notitle;
      updatenodecor(c);
      if (old != c->notitle && !c->isfullscreen) {
        c->h += c->notitle ? -th : th;
        c->oldh = c->h;
        arrange(c->mon);
      }
    }
    if (ev->atom == netatom[NetWMWindowType]) {
      int old = c->isfloating;

      updatewindowtype(c);
      if (old != c->isfloating)
        arrange(c->mon); /* re-flow so the new float state takes effect */
    }
  }
}

void quit(const Arg *arg, unsigned int event) {
  if(arg->i) restart = 1;
  running = 0;
}

Monitor *recttomon(int x, int y, int w, int h) {
  Monitor *m, *r = selmon;
  int a, area = 0;

  for (m = mons; m; m = m->next)
    if ((a = INTERSECT(x, y, w, h, m)) > area) {
      area = a;
      r = m;
    }
  return r;
}

void removesystrayicon(Client *i) {
  Client **ii;

  if (!tray_show || !i || !systray)
    return;
  for (ii = &systray->icons; *ii && *ii != i; ii = &(*ii)->next)
    ;
  if (*ii)
    *ii = i->next;
  free(i);
}

void resize(Client *c, int x, int y, int w, int h, int interact) {
  if (applysizehints(c, &x, &y, &w, &h, interact))
    resizeclient(c, x, y, w, h);
}

/* Inner width of a bar window: the bar rect minus its side padding and the
   flat-mode X border on both sides (flatborder is 0 in 32-bit mode, so that
   term drops out there). The systray is reserved inside this width. */
static unsigned int barwininnerw(Monitor *m) {
  unsigned int w = m->ww > 2 * sp ? m->ww - 2 * sp : 1;

  return w > 2 * flatborder ? w - 2 * flatborder : 1;
}

/* Inner size of a bar window. Flat mode's barwin carries a real X border
   (picom can round it) that lives inside the bar rect, like the 32-bit
   systray window's, so one border comes off the inner height as well; the
   outer footprint stays ww - 2 * sp wide and bh tall. 32-bit mode instead
   keeps the pinned monitor's right end free for its separate systray
   window. */
static void barwininnersize(Monitor *m, unsigned int *w, unsigned int *h) {
  unsigned int tw;

  *w = barwininnerw(m);
  *h = bh > 2 * flatborder ? bh - 2 * flatborder : 1;
  if (!flatbar && tray_show && m == systraytomon(m)) {
    tw = getsystraywidth();
    *w = *w > tw ? *w - tw : 1;
  }
}

void resizebarwin(Monitor *m) {
  unsigned int w, h;

  barwininnersize(m, &w, &h);
  XMoveResizeWindow(dpy, m->barwin, m->wx + sp, m->by + vp, w, h);
}

void resizeclient(Client *c, int x, int y, int w, int h) {
  XWindowChanges wc;

  w = MAX(1, MIN(w, 65535));
  h = MAX(1, MIN(h, 65535));
  c->oldx = c->x;
  c->x = wc.x = x;
  c->oldy = c->y;
  c->y = wc.y = y;
  c->oldw = c->w;
  c->w = wc.width = w;
  c->oldh = c->h;
  c->h = wc.height = h;
  wc.border_width = c->bw;
  /* x, y, w, h describe the frame; the client fills it below the title */
  XConfigureWindow(dpy, c->frame, CWX | CWY | CWWidth | CWHeight | CWBorderWidth,
                   &wc);
  placeclient(c);
  configure(c);
  drawtitle(c);
  XSync(dpy, False);
}

void resizemouse(const Arg *arg, unsigned int event) {
  int ocx, ocy, ow, oh, ox, oy, dx, dy, nx, ny, nw, nh, dir, wx, wy;
  Client *c;
  Monitor *m;
  XEvent ev;
  Time lasttime = 0;

  if (!(c = selmon->sel))
    return;
  if (c->isfullscreen) /* no support resizing fullscreen windows by mouse */
    return;
  dir = arg ? arg->i : 4;
  if (dir < 0 || dir > 7)
    dir = 4;
  restack(selmon);
  ocx = c->x;
  ocy = c->y;
  ow = c->w;
  oh = c->h;
  if (XGrabPointer(dpy, root, False, MOUSEMASK, GrabModeAsync, GrabModeAsync,
                   None, sizecursor[dir]->cursor, CurrentTime) != GrabSuccess)
    return;
  /* warp to the dragged corner/edge: west = 0, east = far edge, mid = center */
  wx = (dir == 0 || dir == 6 || dir == 7) ? 0 : (dir == 1 || dir == 5) ? ow / 2 : ow + c->bw - 1;
  wy = (dir == 0 || dir == 1 || dir == 2) ? 0 : (dir == 7 || dir == 3) ? oh / 2 : oh + c->bw - 1;
  XWarpPointer(dpy, None, c->frame, 0, 0, 0, 0, wx, wy);
  if (!getrootptr(&ox, &oy)) {
    XUngrabPointer(dpy, CurrentTime);
    return;
  }
  do {
    XMaskEvent(dpy, MOUSEMASK | ExposureMask | SubstructureRedirectMask, &ev);
    switch (ev.type) {
    case ConfigureRequest:
    case Expose:
    case MapRequest:
      handler[ev.type](&ev);
      break;
    case MotionNotify:
      if ((ev.xmotion.time - lasttime) <= (1000 / refreshrate))
        continue;
      lasttime = ev.xmotion.time;

      dx = ev.xmotion.x - ox;
      dy = ev.xmotion.y - oy;
      if (dir == 0 || dir == 6 || dir == 7) {
        nw = ow - dx;
        nx = ocx + dx;
      } else if (dir == 2 || dir == 3 || dir == 4) {
        nw = MAX(ow + dx, 1);
        nx = ocx;
      } else {
        nw = ow;
        nx = ocx;
      }
      if (dir == 0 || dir == 1 || dir == 2) {
        nh = oh - dy;
        ny = ocy + dy;
      } else if (dir == 4 || dir == 5 || dir == 6) {
        nh = MAX(oh + dy, 1);
        ny = ocy;
      } else {
        nh = oh;
        ny = ocy;
      }
      /* hints (min/inc/max) clamp the size inside resize(); learn the
         applied size first and re-anchor the dragged edge so the
         opposite edge stays fixed instead of drifting along */
      if (dir == 0 || dir == 1 || dir == 2 || dir == 6 || dir == 7) {
        int fx = nx, fy = ny, fw = nw, fh = nh;

        applysizehints(c, &fx, &fy, &fw, &fh, 1);
        if (dir == 0 || dir == 6 || dir == 7)
          nx = ocx + ow - fw;
        if (dir == 0 || dir == 1 || dir == 2)
          ny = ocy + oh - fh;
      }
      if (c->mon->wx + nw >= selmon->wx &&
          c->mon->wx + nw <= selmon->wx + selmon->ww &&
          c->mon->wy + nh >= selmon->wy &&
          c->mon->wy + nh <= selmon->wy + selmon->wh) {
        if (!c->isfloating && selmon->lt[selmon->sellt]->arrange &&
            (abs(nw - c->w) > snap || abs(nh - c->h) > snap))
          togglefloatingclient(c);
      }
      if (!selmon->lt[selmon->sellt]->arrange || c->isfloating)
        resize(c, nx, ny, nw, nh, 1);
      break;
    }
  } while (ev.type != ButtonRelease);
  /* no warp-back: the pointer stays where the user released it, so a
     clamped edge (min/inc/max) never causes a release-time jump */
  XUngrabPointer(dpy, CurrentTime);
  while (XCheckMaskEvent(dpy, EnterWindowMask, &ev))
    ;
  if ((m = recttomon(c->x, c->y, c->w, c->h)) != selmon) {
    sendmon(c, m);
    selmon = m;
    focus(NULL);
  }
}

void resizerequest(XEvent *e) {
  XResizeRequestEvent *ev = &e->xresizerequest;
  Client *i;

  if ((i = wintosystrayicon(ev->window))) {
    updatesystrayicongeom(i, ev->width, ev->height);
    updatesystray(3);
  }
}

void restack(Monitor *m) {
  restack_(m, DRAW_BAR | DRAW_TITLES);
}

void restack_(Monitor *m, unsigned int draw) {
  Client *c;
  XEvent ev;
  XWindowChanges wc;

  if (draw & DRAW_BAR)
    drawbar(m);
  if (draw & DRAW_TITLES)
    drawtitles();
  if (!m->sel)
    return;
  if (m->sel->isfloating || !m->lt[m->sellt]->arrange)
    XRaiseWindow(dpy, m->sel->frame);
  if (m->lt[m->sellt]->arrange) {
    wc.stack_mode = Below;
    wc.sibling = m->barwin;
    for (c = m->stack; c; c = c->snext)
      if (!c->isfloating && ISVISIBLE(c)) {
        XConfigureWindow(dpy, c->frame, CWSibling | CWStackMode, &wc);
        wc.sibling = c->frame;
      }
  }
  if (tray_show && systray && systray->paneopen &&
      systraytomon(NULL) == m) {
    if (m->sel && m->sel->isfullscreen)
      systraypaneclose();
    else
      XRaiseWindow(dpy, systray->pane);
  }
  XSync(dpy, False);
  while (XCheckMaskEvent(dpy, EnterWindowMask, &ev))
    ;
}

void run(void) {
  XEvent ev;
  /* main event loop */
  XSync(dpy, False);
  while (running) {
    /* poll is the single blocking point: it wakes on X events, on the tray
       timers, or (with previews enabled) on the hover delay or preview
       refresh interval; timeout -1 blocks indefinitely when nothing waits */
    struct pollfd pfd[2] = {
      {.fd = ConnectionNumber(dpy), .events = POLLIN},
      {.fd = reloadpipe[0], .events = POLLIN},
    };
    int timeout = -1;
    uint64_t anow = hovernow();

    if (baranim_active() && anow >= baranim_next) {
      baranim_next = anow + ANIM_FRAME_MS;
      drawbars();
    }
#if HOVER_PREVIEWS
    if (hoverarm)
      timeout = MAX((int)(hoverstart + hover_delay - hovernow()), 0);
    else if (hoverc && !HIDDEN(hoverc) && hover_preview_refresh)
      timeout = hover_preview_refresh;
#endif
    if (traytimer) {
      int64_t rem = (int64_t)(traytimer - hovernow());
      int t = rem > 0 ? (int)rem : 0;
      timeout = (timeout < 0) ? t : MIN(timeout, t);
    }
    if (systraytimer) {
      int64_t rem = (int64_t)(systraytimer - hovernow());
      int t = rem > 0 ? (int)rem : 0;
      timeout = (timeout < 0) ? t : MIN(timeout, t);
    }
    if (baranim_active()) {
      uint64_t tnow = hovernow();
      int64_t rem = baranim_next > tnow ? (int64_t)(baranim_next - tnow) : 0;
      int t = (int)rem;
      timeout = (timeout < 0) ? t : MIN(timeout, t);
    }
    int r = poll(pfd, 2, timeout);
    /* drain before reading the flag: a signal racing the read leaves the flag
       set for this pass or a fresh byte for the next one, never both lost */
    if (reloadpending || (pfd[1].revents & POLLIN)) {
      char buf[64];

      while (read(reloadpipe[0], buf, sizeof buf) > 0)
        ;
      if (reloadpending) {
        reloadpending = 0;
        reloadtheme();
      }
    }
    /* service the tray re-broadcast on every wakeup, not only on a poll
       timeout: a busy X connection (status updates, exposes) would otherwise
       keep poll returning events and the deadline would never be reached */
    if (traytimer && (int64_t)(traytimer - hovernow()) <= 0)
      traymanagerfire();
    if (systraytimer && (int64_t)(systraytimer - hovernow()) <= 0) {
      systraytimer = 0;
      if (tray_show && systray)
        updatesystray(3);
    }
    if (r == 0) {
#if HOVER_PREVIEWS
      if (hoverarm) {
        if (hovernow() >= hoverstart + hover_delay)
          hoverfire();
      } else
        hoverrefresh();
#endif
      continue;
    }
    if (r < 0 && errno == EINTR)
      continue;
    while (running && XPending(dpy) && !XNextEvent(dpy, &ev)) {
      /* flood guard: skip redundant draw events when queue backs up */
      if (XPending(dpy) > 50 &&
          (ev.type == PropertyNotify || ev.type == Expose || ev.type == NoExpose)) {
        continue;
      }
      if (handler[ev.type])
        handler[ev.type](&ev); /* call handler */
    }
  }
}

void runautostart(void) {
  char *pathpfx;
  char *path;
  char *xdgdatahome;
  char *home;
  struct stat sb;

  if ((home = getenv("HOME")) == NULL)
    /* this is almost impossible */
    return;

  /* if $XDG_DATA_HOME is set and not empty, use $XDG_DATA_HOME/dwm,
   * otherwise use ~/.local/share/dwm as autostart script directory
   */
  xdgdatahome = getenv("XDG_DATA_HOME");
  if (xdgdatahome != NULL && *xdgdatahome != '\0') {
    /* space for path segments, separators and nul */
    pathpfx = ecalloc(1, strlen(xdgdatahome) + strlen(dwmdir) + 2);

    if (sprintf(pathpfx, "%s/%s", xdgdatahome, dwmdir) <= 0) {
      free(pathpfx);
      return;
    }
  } else {
    /* space for path segments, separators and nul */
    pathpfx =
        ecalloc(1, strlen(home) + strlen(localshare) + strlen(dwmdir) + 3);

    if (sprintf(pathpfx, "%s/%s/%s", home, localshare, dwmdir) < 0) {
      free(pathpfx);
      return;
    }
  }

  /* check if the autostart script directory exists */
  if (!(stat(pathpfx, &sb) == 0 && S_ISDIR(sb.st_mode))) {
    /* the XDG conformant path does not exist or is no directory
     * so we try ~/.dwm instead
     */
    char *pathpfx_new = realloc(pathpfx, strlen(home) + strlen(dwmdir) + 3);
    if (pathpfx_new == NULL) {
      free(pathpfx);
      return;
    }
    pathpfx = pathpfx_new;

    if (sprintf(pathpfx, "%s/.%s", home, dwmdir) <= 0) {
      free(pathpfx);
      return;
    }
  }

  /* try the blocking script first */
  path = ecalloc(1, strlen(pathpfx) + strlen(autostartblocksh) + 4);
  if (sprintf(path, "%s/%s", pathpfx, autostartblocksh) <= 0) {
    free(path);
    free(pathpfx);
    return;
  }

  if (access(path, X_OK) == 0)
    system(path);

  /* now the non-blocking script */
  if (sprintf(path, "%s/%s", pathpfx, autostartsh) <= 0) {
    free(path);
    free(pathpfx);
    return;
  }

  if (access(path, X_OK) == 0)
    system(strcat(path, " &"));

  free(pathpfx);
  free(path);
}

void scan(void) {
  unsigned int i, num;
  Window d1, d2, *wins = NULL;
  XWindowAttributes wa;

  /* a hot restart can race the previous connection's tray-selection release;
     retry once before adopting icons so they are not managed as clients */
  if (tray_show && !systray)
    updatesystray(0);

  if (XQueryTree(dpy, root, &d1, &d2, &wins, &num)) {
    for (i = 0; i < num; i++) {
      if (!XGetWindowAttributes(dpy, wins[i], &wa) || wa.override_redirect ||
          XGetTransientForHint(dpy, wins[i], &d1))
        continue;
      /* tray icons are re-docked in any map state; anything else is only
         adopted while it is on screen */
      if (systrayredock(wins[i]))
        continue;
      if (wa.map_state == IsViewable || getstate(wins[i]) == IconicState)
        manage(wins[i], &wa, 0);
    }
    for (i = 0; i < num; i++) { /* now the transients */
      if (!XGetWindowAttributes(dpy, wins[i], &wa))
        continue;
      if (XGetTransientForHint(dpy, wins[i], &d1) &&
          (wa.map_state == IsViewable || getstate(wins[i]) == IconicState))
        manage(wins[i], &wa, 0);
    }
    if (tray_show && systray)
      updatesystray(1);
    if (wins)
      XFree(wins);
  }
}

void sendmon(Client *c, Monitor *m) {
  if (c->mon == m)
    return;
  unfocus(c, 1);
  detach(c);
  detachstack(c);
  c->mon = m;
  c->tags = m->tagset[m->seltags]; /* assign tags of target monitor */
  attach(c);
  attachstack(c);
  updatewmdesktop(c);
  updateclientlist();
  if (c->isfullscreen)
    resizeclient(c, m->mx, m->my, m->mw, m->mh);
  focus(NULL);
  arrange(NULL);
}

void setclientstate(Client *c, long state) {
  long data[] = {state, None};

  XChangeProperty(dpy, c->win, wmatom[WMState], wmatom[WMState], 32,
                  PropModeReplace, (unsigned char *)data, 2);
}

int sendevent(Window w, Atom proto, int mask, long d0, long d1, long d2,
              long d3, long d4) {
  int n;
  Atom *protocols, mt;
  int exists = 0;
  XEvent ev;

  if (proto == wmatom[WMTakeFocus] || proto == wmatom[WMDelete]) {
    mt = wmatom[WMProtocols];
    if (XGetWMProtocols(dpy, w, &protocols, &n)) {
      while (!exists && n--)
        exists = protocols[n] == proto;
      XFree(protocols);
    }
  } else {
    exists = True;
    mt = proto;
  }

  if (exists) {
    ev.type = ClientMessage;
    ev.xclient.window = w;
    ev.xclient.message_type = mt;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = d0;
    ev.xclient.data.l[1] = d1;
    ev.xclient.data.l[2] = d2;
    ev.xclient.data.l[3] = d3;
    ev.xclient.data.l[4] = d4;
    XSendEvent(dpy, w, False, mask, &ev);
  }
  return exists;
}

void setfocus(Client *c) {
  if (!c->neverfocus)
    XSetInputFocus(dpy, c->win, RevertToPointerRoot, CurrentTime);
  XChangeProperty(dpy, root, netatom[NetActiveWindow], XA_WINDOW, 32,
                  PropModeReplace, (unsigned char *)&(c->win), 1);
  sendevent(c->win, wmatom[WMTakeFocus], NoEventMask, wmatom[WMTakeFocus],
            CurrentTime, 0, 0, 0);
}

void fullscreen(const Arg *arg, unsigned int event) {
  unsigned int tag = selmon->pertag->curtag;

  if (selmon->showbar) {
    selmon->pertag->fslast[tag] = selmon->lt[selmon->sellt];
    selmon->pertag->fslast_set[tag] = 1;
    setlayout(&((Arg){.v = &layouts[2]}), KeyPressMask);
  } else if (selmon->pertag->fslast_set[tag]) {
    setlayout(&((Arg){.v = selmon->pertag->fslast[tag]}), KeyPressMask);
    selmon->pertag->fslast_set[tag] = 0;
  }
  togglebar(arg, event);
}

void setfullscreen(Client *c, int fullscreen) {
  if (fullscreen && !c->isfullscreen) {
    setwmstate(c, netatom[NetWMFullscreen], 1);
    c->isfullscreen = 1;
    c->oldstate = c->isfloating;
    c->oldbw = c->bw;
    c->bw = 0;
    c->isfloating = 1;
    resizeclient(c, c->mon->mx, c->mon->my, c->mon->mw, c->mon->mh);
    setframeextents(c);
    XRaiseWindow(dpy, c->frame);
  } else if (!fullscreen && c->isfullscreen) {
    setwmstate(c, netatom[NetWMFullscreen], 0);
    c->isfullscreen = 0;
    c->isfloating = c->oldstate;
    c->bw = c->oldbw;
    c->x = c->oldx;
    c->y = c->oldy;
    c->w = c->oldw;
    c->h = c->oldh;
    resizeclient(c, c->x, c->y, c->w, c->h);
    setframeextents(c);
    arrange(c->mon);
  }
}

void setlayout(const Arg *arg, unsigned int event) {
  if (!arg || !arg->v || arg->v != selmon->lt[selmon->sellt])
    selmon->sellt = selmon->pertag->sellts[selmon->pertag->curtag] ^= 1;
  if (arg && arg->v)
    selmon->lt[selmon->sellt] =
        selmon->pertag->ltidxs[selmon->pertag->curtag][selmon->sellt] =
            (Layout *)arg->v;
  strncpy(selmon->ltsymbol, selmon->lt[selmon->sellt]->symbol,
          sizeof selmon->ltsymbol);
  if (selmon->sel)
    arrange(selmon);
  else
    drawbar(selmon);
}

/* smallest preset strictly greater than cur, wrapping to the first */
static float nextpreset(const float *presets, unsigned int n, float cur) {
  unsigned int i;
  for (i = 0; i < n; i++)
    if (presets[i] > cur)
      return presets[i];
  return presets[0];
}

/* niri-style preset cycling: step forward through cfact_presets (wrap-around) */
void cyclecfact(const Arg *arg, unsigned int event) {
  Client *c;

  c = selmon->sel;
  if (!c || !selmon->lt[selmon->sellt]->arrange)
    return;
  c->cfact = nextpreset(cfact_presets, LENGTH(cfact_presets), c->cfact);
  arrange(selmon);
}

/* niri-style preset cycling: step forward through mfact_presets (wrap-around) */
void cyclemfact(const Arg *arg, unsigned int event) {
  if (!selmon->lt[selmon->sellt]->arrange)
    return;
  selmon->mfact = selmon->pertag->mfacts[selmon->pertag->curtag] =
      nextpreset(mfact_presets, LENGTH(mfact_presets), selmon->mfact);
  arrange(selmon);
}

/* persist a state property for the next hot-restart; nvals == 0 deletes it */
void setstateprop(Window w, Atom a, unsigned long *vals, int nvals) {
  if (nvals > 0)
    XChangeProperty(dpy, w, a, XA_CARDINAL, 32, PropModeReplace,
                    (unsigned char *)vals, nvals);
  else
    XDeleteProperty(dpy, w, a);
}

/* 1-based index of the first selected tag, 0 when no tag is selected */
static unsigned int firsttag(unsigned int set) {
  unsigned int i;

  for (i = 0; i < LENGTH(tags); i++)
    if (set & 1u << i)
      return i + 1;
  return 0;
}

/* apply the per-tag layout state for m's current tag */
static void applypertag(Monitor *m) {
  unsigned int t = m->pertag->curtag;

  m->nmaster = m->pertag->nmasters[t];
  m->mfact = m->pertag->mfacts[t];
  m->sellt = m->pertag->sellts[t];
  m->lt[m->sellt] = m->pertag->ltidxs[t][m->sellt];
  m->lt[m->sellt ^ 1] = m->pertag->ltidxs[t][m->sellt ^ 1];
}

/* init screen, root window and the drawing context */
static void initscreen(void) {
  screen = DefaultScreen(dpy);
  sw = DisplayWidth(dpy, screen);
  sh = DisplayHeight(dpy, screen);
  root = RootWindow(dpy, screen);
  xinitvisual();
  /* WM_HINTS icon pixmaps are copied through Imlib2's drawable path, which
     needs the X connection and the default visual/colormap */
  imlib_context_set_display(dpy);
  imlib_context_set_visual(DefaultVisual(dpy, screen));
  imlib_context_set_colormap(DefaultColormap(dpy, screen));
  /* flat bar only on a real 24-bit visual; anything else keeps the
     separate-systray path even with the switch on */
  flatbar = bar_mode == BarModeFlat && depth == 24;
  flatborder = flatbar ? (int)bar_borderpx : 0;
  drw = drw_create(dpy, screen, root, sw, sh, visual, depth, cmap);
}

/* load the bar fonts; the stacked rows reuse the main families at a smaller
   size, so Nerd Font coverage and the CJK fallback order match the bar */
static void initfonts(void) {
  char sbuf[LENGTH(fonts)][128];
  const char *snames[LENGTH(fonts)];
  unsigned int i;

  if (!(fonts_set = drw_fontset_create(drw, fonts, LENGTH(fonts))))
    die("no fonts could be loaded.");
  for (i = 0; i < LENGTH(fonts); i++) {
    bar_pixelsize(fonts[i], stacked_fontsize, sbuf[i], sizeof sbuf[i]);
    snames[i] = sbuf[i];
  }
  fonts_stacked_set = drw_fontset_create(drw, snames, LENGTH(snames));
  drw_setfontset(drw, fonts_set); /* drw_fontset_create overwrites drw->fonts */
}

/* derive the bar metrics from the loaded font */
static void initmetrics(void) {
  // NOTE: halving lpad avoids rounding cracks in status text width
  /*  lrpad = drw->fonts->h; */
  /* lpad = lrpad/2; */
  lpad = drw->fonts->h/2;
  lrpad = lpad * 2;
  pillr = MIN(pill_radius, lpad);

  bh = drw->fonts->h + bar_fontpad * 2;
  th = title_show ? drw->fonts->h + 2 * title_pad : 0;
  sp = bar_pad_h;
  vp = (topbar == 1) ? bar_pad_v : -bar_pad_v;
}

/* restore the tagset each monitor had before a hot restart */
static void restoreenvtags(void) {
  Monitor *m;

  for (m = mons; m; m = m->next) {
    char buf[32];
    char *env;

    snprintf(buf, sizeof(buf), "DWM_TAG_%d", m->num);
    env = getenv(buf);
    if (env) {
      unsigned int ts = atoi(env);
      if (ts & TAGMASK) {
        m->tagset[m->seltags] = ts & TAGMASK;
        /* keep pertag->curtag in sync with the restored tagset so
           focusmode()/tile()/getgaps() see the same tag as ISVISIBLE() */
        if (m->tagset[m->seltags] == TAGMASK)
          m->pertag->curtag = 0;
        else
          m->pertag->curtag = firsttag(m->tagset[m->seltags]);
        m->pertag->prevtag = m->pertag->curtag;
        applypertag(m);
        m->showbar = m->pertag->showbars[m->pertag->curtag];
      }
      unsetenv(buf);
    }
  }
}

/* init atoms */
static void initatoms(void) {
  wmatom[WMProtocols] = XInternAtom(dpy, "WM_PROTOCOLS", False);
  wmatom[WMDelete] = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
  wmatom[WMState] = XInternAtom(dpy, "WM_STATE", False);
  wmatom[WMChangeState] = XInternAtom(dpy, "WM_CHANGE_STATE", False);
  wmatom[WMTakeFocus] = XInternAtom(dpy, "WM_TAKE_FOCUS", False);
  netatom[NetActiveWindow] = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
  netatom[NetWMMoveResize] = XInternAtom(dpy, "_NET_WM_MOVERESIZE", False);
  netatom[NetCloseWindow] = XInternAtom(dpy, "_NET_CLOSE_WINDOW", False);
  netatom[NetMoveResizeWindow] = XInternAtom(dpy, "_NET_MOVERESIZE_WINDOW", False);
  netatom[NetRequestFrameExtents] = XInternAtom(dpy, "_NET_REQUEST_FRAME_EXTENTS", False);
  netatom[NetFrameExtents] = XInternAtom(dpy, "_NET_FRAME_EXTENTS", False);
  netatom[NetSupported] = XInternAtom(dpy, "_NET_SUPPORTED", False);
  netatom[NetSystemTray] = XInternAtom(dpy, "_NET_SYSTEM_TRAY_S0", False);
  netatom[NetSystemTrayOP] = XInternAtom(dpy, "_NET_SYSTEM_TRAY_OPCODE", False);
  netatom[NetSystemTrayOrientation] =
      XInternAtom(dpy, "_NET_SYSTEM_TRAY_ORIENTATION", False);
  netatom[NetSystemTrayOrientationHorz] =
      XInternAtom(dpy, "_NET_SYSTEM_TRAY_ORIENTATION_HORZ", False);
  netatom[NetSystemTrayVisual] =
      XInternAtom(dpy, "_NET_SYSTEM_TRAY_VISUAL", False);
  netatom[NetSystemTrayIconSize] =
      XInternAtom(dpy, "_NET_SYSTEM_TRAY_ICON_SIZE", False);
  netatom[NetWMName] = XInternAtom(dpy, "_NET_WM_NAME", False);
  netatom[NetWMIcon] = XInternAtom(dpy, "_NET_WM_ICON", False);
  netatom[NetWMState] = XInternAtom(dpy, "_NET_WM_STATE", False);
  netatom[NetWMCheck] = XInternAtom(dpy, "_NET_SUPPORTING_WM_CHECK", False);
  netatom[NetWMFullscreen] =
      XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", False);
  netatom[NetWMMaximizedVert] =
      XInternAtom(dpy, "_NET_WM_STATE_MAXIMIZED_VERT", False);
  netatom[NetWMMaximizedHorz] =
      XInternAtom(dpy, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
  netatom[NetWMStateDemandsAttention] =
      XInternAtom(dpy, "_NET_WM_STATE_DEMANDS_ATTENTION", False);
  netatom[NetWMStateHidden] =
      XInternAtom(dpy, "_NET_WM_STATE_HIDDEN", False);
  netatom[NetWMWindowType] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
  netatom[NetWMWindowTypeDock] =
      XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DOCK", False);
  netatom[NetWMWindowTypeDialog] =
      XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DIALOG", False);
  netatom[NetWMWindowTypeTooltip] =
      XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_TOOLTIP", False);
  netatom[NetWMWindowTypeSplash] =
      XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_SPLASH", False);
  netatom[NetWMWindowTypeUtility] =
      XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_UTILITY", False);
  netatom[NetWMWindowTypeNotification] =
      XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_NOTIFICATION", False);
  netatom[NetWMWindowTypeMenu] =
      XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_MENU", False);
  netatom[NetWMWindowOpacity] =
      XInternAtom(dpy, "_NET_WM_WINDOW_OPACITY", False);
  netatom[NetClientList] = XInternAtom(dpy, "_NET_CLIENT_LIST", False);
  netatom[NetNumberOfDesktops] =
      XInternAtom(dpy, "_NET_NUMBER_OF_DESKTOPS", False);
  netatom[NetCurrentDesktop] =
      XInternAtom(dpy, "_NET_CURRENT_DESKTOP", False);
  netatom[NetDesktopNames] = XInternAtom(dpy, "_NET_DESKTOP_NAMES", False);
  netatom[NetWMDesktop] = XInternAtom(dpy, "_NET_WM_DESKTOP", False);
  netatom[NetShowingDesktop] =
      XInternAtom(dpy, "_NET_SHOWING_DESKTOP", False);
  xatom[Manager] = XInternAtom(dpy, "MANAGER", False);
  xatom[Xembed] = XInternAtom(dpy, "_XEMBED", False);
  xatom[XembedInfo] = XInternAtom(dpy, "_XEMBED_INFO", False);
  /* dwm's own: an icon's original WM_CLASS, kept because XSetClassHint
     overwrites it with "Systray" and a hot restart must still find the icon */
  xatom[SystrayClass] = XInternAtom(dpy, "_DWM_SYSTRAY_CLASS", False);
  motifwmhints = XInternAtom(dpy, "_MOTIF_WM_HINTS", False);
  gtkframeextents = XInternAtom(dpy, "_GTK_FRAME_EXTENTS", False);
}

static void createcursors(Cur **normal, Cur **move, Cur **size,
                          const char *theme, int sz) {
  static const char *normalnames[] = { "left_ptr", NULL };
  static const char *movenames[] = { "move", "fleur", NULL };
  int i;

  *normal = drw_cur_create_named(drw, normalnames, XC_left_ptr, theme, sz);
  *move = drw_cur_create_named(drw, movenames, XC_fleur, theme, sz);
  for (i = 0; i < 8; i++)
    size[i] = drw_cur_create_named(drw, sizenames[i], sizeshapes[i], theme, sz);
}

/* init cursors (themed via libXcursor, core shape as fallback) */
static void initcursors(void) {
  loadcursorresources();
  createcursors(&cursor[CurNormal], &cursor[CurMove], sizecursor, cursortheme, cursorsize);
  cursorsdirty = 0;
}

static void reloadcursors(void) {
  Cur *newcursor[CurLast] = {0}, *newsizecursor[8] = {0};
  Cur *oldcursor[CurLast], *oldsizecursor[8];
  Client *c;
  Monitor *m;
  int i;

  loadcursorresources();
  if (!cursorsdirty)
    return;
  createcursors(&newcursor[CurNormal], &newcursor[CurMove], newsizecursor, cursortheme, cursorsize);
  if (!newcursor[CurNormal] || !newcursor[CurMove]) {
    for (i = 0; i < CurLast; i++)
      drw_cur_free(drw, newcursor[i]);
    for (i = 0; i < 8; i++)
      drw_cur_free(drw, newsizecursor[i]);
    return;
  }
  for (i = 0; i < CurLast; i++) {
    oldcursor[i] = cursor[i];
    cursor[i] = newcursor[i];
  }
  for (i = 0; i < 8; i++) {
    oldsizecursor[i] = sizecursor[i];
    sizecursor[i] = newsizecursor[i];
  }
  XDefineCursor(dpy, root, cursor[CurNormal]->cursor);
  for (m = mons; m; m = m->next) {
    for (c = m->clients; c; c = c->next)
      if (c->frame != None)
        XDefineCursor(dpy, c->frame, cursor[CurNormal]->cursor);
    if (m->barwin != None)
      XDefineCursor(dpy, m->barwin, cursor[CurNormal]->cursor);
  }
  for (i = 0; i < CurLast; i++)
    drw_cur_free(drw, oldcursor[i]);
  for (i = 0; i < 8; i++)
    drw_cur_free(drw, oldsizecursor[i]);
  cursorsdirty = 0;
}

/* install the non-blocking self-pipe the SIGUSR1 handler writes to; poll()
   watches it so an idle event loop wakes for a live theme reload */
static void initreloadpipe(void) {
  int i;

  if (pipe(reloadpipe) < 0)
    die("cannot create reload pipe:");
  for (i = 0; i < 2; i++) {
    if (fcntl(reloadpipe[i], F_SETFL,
              fcntl(reloadpipe[i], F_GETFL) | O_NONBLOCK) < 0 ||
        fcntl(reloadpipe[i], F_SETFD, FD_CLOEXEC) < 0)
      die("cannot configure reload pipe:");
  }
}

/* init appearance */
static void initschemes(void) {
  int i, j;

  scheme = ecalloc(LENGTH(colors) + 1, sizeof(Clr *));
  /* the extra slot is the status working scheme: status drawing mutates
     drw->scheme in place with its ^c/^b codes, so it runs on a copy and
     keeps colors[SchemeStatus] pristine for ^d to restore from */
  scheme[LENGTH(colors)] =
      drw_scm_create(drw, colors[SchemeStatus], alphas[SchemeStatus], 3);
  for (i = 0; i < LENGTH(colors); i++)
    scheme[i] = drw_scm_create(drw, colors[i], alphas[i], 3);
  if (opaqueactive) {
    opaquescheme = ecalloc(LENGTH(colors) + 1, sizeof(Clr *));
    for (i = 0; i < LENGTH(colors) + 1; i++) {
      opaquescheme[i] = ecalloc(3, sizeof(Clr));
      for (j = 0; j < 3; j++) {
        opaquescheme[i][j] = scheme[i][j];
        opaquescheme[i][j].pixel =
            (opaquescheme[i][j].pixel & 0xffffffUL) | 0xff000000UL;
        opaquescheme[i][j].color.alpha = 0xffff;
      }
    }
    winscheme = opaquescheme;
  } else {
    winscheme = scheme;
  }
}

/* init the system tray and the bar windows */
static void initbars(void) {
  if (tray_show)
    updatesystray(0);
  updatebars();
  updatestatus();
}

/* EWMH: supporting window, supported atoms and the desktop hints */
static void initewmh(void) {
  Atom utf8string = XInternAtom(dpy, "UTF8_STRING", False);

  /* supporting window for NetWMCheck */
  wmcheckwin = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);
  XChangeProperty(dpy, wmcheckwin, netatom[NetWMCheck], XA_WINDOW, 32,
                  PropModeReplace, (unsigned char *)&wmcheckwin, 1);
  XChangeProperty(dpy, wmcheckwin, netatom[NetWMName], utf8string, 8,
                  PropModeReplace, (unsigned char *)"dwm", 3);
  XChangeProperty(dpy, root, netatom[NetWMCheck], XA_WINDOW, 32,
                  PropModeReplace, (unsigned char *)&wmcheckwin, 1);
  /* EWMH support per view: an explicit list of the properties and messages
     this WM actually implements. Publishing the whole internal atom array
     advertised the private tray atoms and still missed the concrete state
     atoms panels look for. */
  {
    Atom supported[] = {
      netatom[NetSupported],
      netatom[NetWMCheck],
      netatom[NetWMName],
      netatom[NetWMIcon],
      netatom[NetWMState],
      netatom[NetWMFullscreen],
      netatom[NetWMMaximizedVert],
      netatom[NetWMMaximizedHorz],
      netatom[NetWMStateDemandsAttention],
      netatom[NetWMStateHidden],
      netatom[NetWMWindowType],
      netatom[NetWMWindowTypeDock],
      netatom[NetWMWindowTypeDialog],
      netatom[NetWMWindowTypeTooltip],
      netatom[NetWMWindowTypeSplash],
      netatom[NetWMWindowTypeUtility],
      netatom[NetWMWindowTypeNotification],
      netatom[NetWMWindowTypeMenu],
      netatom[NetClientList],
      netatom[NetNumberOfDesktops],
      netatom[NetCurrentDesktop],
      netatom[NetDesktopNames],
      netatom[NetWMDesktop],
      netatom[NetActiveWindow],
      netatom[NetCloseWindow],
      netatom[NetWMMoveResize],
      netatom[NetMoveResizeWindow],
      netatom[NetRequestFrameExtents],
      netatom[NetFrameExtents],
      netatom[NetShowingDesktop],
    };

    XChangeProperty(dpy, root, netatom[NetSupported], XA_ATOM, 32,
                    PropModeReplace, (unsigned char *)supported,
                    (int)LENGTH(supported));
  }
  XDeleteProperty(dpy, root, netatom[NetClientList]);
  /* a hold interrupted by a crash or hot restart must not leave the desktop
     marked as showing */
  XDeleteProperty(dpy, root, netatom[NetShowingDesktop]);
  updatenumberofdesktops();
  updatedesktopnames();
  updatecurrentdesktop();
}

/* select the root events and start handling input */
static void initevents(void) {
  XSetWindowAttributes wa;

  wa.cursor = cursor[CurNormal]->cursor;
  wa.event_mask = SubstructureRedirectMask | SubstructureNotifyMask |
                  ButtonPressMask | PointerMotionMask | EnterWindowMask |
                  LeaveWindowMask | StructureNotifyMask | PropertyChangeMask |
                  KeyPressMask;
  XChangeWindowAttributes(dpy, root, CWEventMask | CWCursor, &wa);
  XSelectInput(dpy, root, wa.event_mask);
  grabkeys();
  focus(NULL);
  /* all handlers are live and mons/selmon now exist: a queued restart
     signal may run without racing half-initialised state */
  blockrestartsignals(0);
}

void setup(void) {
  struct sigaction sa = {0};

  /* clean up any zombies immediately */
  sigchld(0);
  initreloadpipe();
  sa.sa_handler = sigusr1;
  sigemptyset(&sa.sa_mask);
  sa.sa_flags = SA_RESTART;
  if (sigaction(SIGUSR1, &sa, NULL) < 0)
    die("cannot install SIGUSR1 handler:");

  signal(SIGHUP, sighup);
  signal(SIGTERM, sigterm);

  initscreen();
  initfonts();
  initmetrics();
  updategeom();
  restoreenvtags();
  initatoms();
  initcursors();
  initschemes();
  initbars();
  initewmh();
  initevents();
}

void seturgent(Client *c, int urg) {
  XWMHints *wmh;

  c->isurgent = urg;
  if (!(wmh = XGetWMHints(dpy, c->win)))
    return;
  wmh->flags = urg ? (wmh->flags | XUrgencyHint) : (wmh->flags & ~XUrgencyHint);
  XSetWMHints(dpy, c->win, wmh);
  XFree(wmh);
}

void showhide(Client *c, int *rootheight) {
  unsigned int mtag;

  if (!c)
    return;
  if (ISVISIBLE(c)) {
    /* show clients top down (position only; mapping is owned by
       manage/showwin — an iconically hidden client must stay unmapped) */
    XMoveWindow(dpy, c->frame, c->x, c->y);
    if ((!c->mon->lt[c->mon->sellt]->arrange || c->isfloating) &&
        !c->isfullscreen)
      resize(c, c->x, c->y, c->w, c->h, 0);
    showhide(c->snext, rootheight);
  } else {
    /* hide clients bottom up: park the frame offscreen but keep it mapped
       so composite hidden-client snapshots keep working */
    showhide(c->snext, rootheight);
    mtag = c->mon->tagset[c->mon->seltags];

    /* root height is only needed to park a client below every monitor; read
       it once per arrange (the first hidden client fills it in) instead of
       paying a round trip per hidden client */
    if (c->tags > mtag && *rootheight <= 0) {
      XWindowAttributes ra;

      if (XGetWindowAttributes(dpy, root, &ra))
        *rootheight = ra.height;
    }
    if (c->tags < mtag)
      XMoveWindow(dpy, c->frame, c->x, -c->h * 3/2);
    else if (c->tags > mtag)
      XMoveWindow(dpy, c->frame, c->x, *rootheight * 3/2);
  }
  updateicon(c);
}

void sigchld(int unused) {
  if (signal(SIGCHLD, sigchld) == SIG_ERR)
    die("can't install SIGCHLD handler:");
  while (0 < waitpid(-1, NULL, WNOHANG));
}

void sighup(int unused) {
  Arg a = {.i = 1};
  quit(&a, KeyPressMask);
}

void sigterm(int unused) {
  Arg a = {.i = 0};
  quit(&a, KeyPressMask);
}

void sigusr1(int unused) {
  int saved = errno;
  ssize_t ignored;
  unsigned char b = 1;

  (void)unused;
  reloadpending = 1;
  if (reloadpipe[1] >= 0) {
    ignored = write(reloadpipe[1], &b, 1);
    (void)ignored;
  }
  errno = saved;
}

void spawn(const Arg *arg, unsigned int event) {
  if (fork() == 0) {
    if (dpy)
      close(ConnectionNumber(dpy));
    if (arg->v == statuscmd) {
      char index[8];
      snprintf(index, sizeof(index), "%d", statuscmdn);
      setenv("INDEX", index, 1);
      setenv("BUTTON", lastbutton, 1);
    }
    setsid();
    execvp(((char **)arg->v)[0], (char **)arg->v);
    fprintf(stderr, "dwm: execvp %s", ((char **)arg->v)[0]);
    perror(" failed");
    _exit(EXIT_FAILURE);
  }
}

/* window open/close hook: fork+exec /bin/sh -c windowhook_cmd with the
   action and client info in the environment. Async (reaped by sigchld),
   NULL/empty command disables it. Parent formats ids, child exports env. */
static void runwindowhook(Client *c, const char *action) {
  char wid[32], tags[32], mon[16];

  if (!windowhook_cmd || !*windowhook_cmd || !c || !action)
    return;
  snprintf(wid, sizeof wid, "%lu", (unsigned long)c->win);
  snprintf(tags, sizeof tags, "%u", c->tags);
  snprintf(mon, sizeof mon, "%d", c->mon ? c->mon->num : -1);
  if (fork() == 0) {
    if (dpy)
      close(ConnectionNumber(dpy));
    setenv("ACTION", action, 1);
    setenv("WID", wid, 1);
    setenv("CLASS", c->class, 1);
    setenv("TITLE", c->name, 1);
    setenv("TAGS", tags, 1);
    setenv("MON", mon, 1);
    setsid();
    execl("/bin/sh", "sh", "-c", windowhook_cmd, (char *)NULL);
    fprintf(stderr, "dwm: exec sh -c windowhook_cmd failed");
    _exit(EXIT_FAILURE);
  }
}

/* advance past the status2d code at *s and return its horizontal
   advance ('f' digits, PILL_CLOSE pill_gap); other codes advance 0 */
static int status2d_advance(char **s) {
  int adv = 0;
  char *p = *s;

  if (*p == 'f') {
    adv = atoi(p + 1);
    while (p[1] && p[1] != '^')
      p++;
    *s = p;
  } else if (*p == PILL_CLOSE && pill_radius > 0)
    adv = (int)pill_gap;
  return adv;
}

/* parse stext into stbuf/stblocks once per status update (see statusgen):
   bar_blocks drops control characters (and a stale 0x7f) and records each
   visible block with the id that introduced it, so drawing and click
   resolution share one parse. */
static void statusparse(const char *text) {
  if (statusparsed_gen == statusgen)
    return;
  nstblocks =
      bar_blocks(text, stbuf, sizeof stbuf, stblocks, MAX_STBLOCKS);
  statusparsed_gen = statusgen;
}

/* drawn width of block i: its text with status2d codes interpreted. A block
   carrying the ^s^ row break (and stacked_rows with the small font loaded)
   draws two half-height rows; its width is the wider row, measured in the
   small font. A second ^s^ is not a break: width and drawing both ignore
   it, so they agree. */
static int status_block_width(int i) {
  int w, save = stbuf[stblocks[i].end];
  int top, bot;

  stbuf[stblocks[i].end] = '\0';
  if (stacked_rows && fonts_stacked_set &&
      bar_rowsplit(stbuf + stblocks[i].off, &top, &bot)) {
    int wtop, wbot, savebreak = stbuf[stblocks[i].off + top];

    stbuf[stblocks[i].off + top] = '\0';
    drw_setfontset(drw, fonts_stacked_set);
    wtop = status2d_runwidth(stbuf + stblocks[i].off);
    stbuf[stblocks[i].off + top] = (char)savebreak;
    wbot = status2d_runwidth(stbuf + stblocks[i].off + bot);
    drw_setfontset(drw, fonts_set);
    w = MAX(wtop, wbot);
  } else {
    w = status2d_runwidth(stbuf + stblocks[i].off);
  }
  stbuf[stblocks[i].end] = save;
  return w;
}

/* Build the drawn status for one run of consecutive BarStatus items (see
   bar_pills): the writer only emits content plus colours and separates
   blocks with control characters, while grouping and rounded caps are
   injected here. One run is one pill: the items' ids, in order, with no
   break between them. Fills scells with each drawn block's offset and width
   so a click maps back to its id; unlike the old per-array pills there is no
   trailing gap, the bar-level gap between pills covers separation. */
static void statuspills_buildrun(Monitor *mon, const BarItem *items, size_t k,
                                 size_t n) {
  BarPillCell cells[MAX_STBLOCKS];
  int tmp[MAX_STBLOCKS + 1], t = 0, i, mc;
  size_t j;

  pbuf[0] = '\0';
  nscells = 0;
  nspills = 0;
  spillidx = 0;
  stpills_w = 0;
  stpills_tw = 0;
  for (j = 0; j < n && t < MAX_STBLOCKS; j++)
    if (items[k + j].mod == BarStatus)
      tmp[t++] = items[k + j].id;
  if (t == 0)
    return; /* no status items: nothing to build */
  tmp[t] = StPillEnd;

  mc = bar_pills(stbuf, stblocks, nstblocks, tmp, pbuf, sizeof pbuf, cells,
                 MAX_STBLOCKS);
  for (i = 0; i < mc; i++) {
    const BarItem *it = &items[k];
    unsigned int id = stblocks[cells[i].block].id;
    int bw = status_block_width(cells[i].block);
    int gap = (cells[i].gap && i + 1 < mc) ? (int)pill_gap : 0;
    int cw, cg;
    PillRec *r;

    for (j = 0; j < n; j++)
      if (items[k + j].mod == BarStatus && items[k + j].id == (int)id) {
        it = &items[k + j];
        break;
      }
    r = pillrec_get(mon, PW_STATUS, it, 0, bw, gap);
    cw = r->pw.cur;
    cg = r->pw.gap_cur;
    if (cw < 0)
      cw = 0;
    if (cg < 0)
      cg = 0;

    /* a cell that follows a pill's last one opens the next pill */
    if (nspills < MAX_STBLOCKS && (i == 0 || cells[i - 1].gap)) {
      spills[nspills].w = 0;
      nspills++;
    }
    if (nspills > 0)
      spills[nspills - 1].w += cw;
    if (nscells < MAX_STBLOCKS) {
      scells[nscells].id = id;
      scells[nscells].x = stpills_w;
      scells[nscells].w = cw;
      scells[nscells].poff = cells[i].poff;
      scells[nscells].blk = cells[i].block;
      nscells++;
    }
    stpills_w += cw + cg;
    stpills_tw += bw + gap;
  }
}

/* drawn width of one run's status items; measuring builds, so it always
   agrees with what drawstatusseg will draw */
static int runstatuswidth(Monitor *m, const BarItem *items, size_t k, size_t n) {
  statusparse(stext);
  statuspills_buildrun(m, items, k, n);
  return stpills_w;
}
/* drawn width of one NUL-terminated status2d run (a single block): text
   widths plus the 'f' and PILL_CLOSE advances, colours and rects advance nothing */
static int status2d_runwidth(char *s) {
  char *text = s, ch;
  int isCode = 0, w = 0;

  for (; *s; s++) {
    if ((unsigned char)(*s) == '^') {
      if (!isCode) {
        ch = *s;
        *s = '\0';
        if (strlen(text) > 0)
          w += TEXTW(text);
        *s = ch;
        text = s + 1;
        isCode = 1;
        continue;
      }
      isCode = 0;
      text = s + 1;
      continue;
    }
    if (isCode) {
      /* only the first char after '^' is the code identifier */
      if (s == text && (*s == 'f' || *s == PILL_OPEN || *s == PILL_CLOSE))
        w += status2d_advance(&s);
      continue;
    }
  }
  if (!isCode && strlen(text) > 0)
    w += TEXTW(text);
  return w;
}

/* hot-restart: re-dock former systray icons. When dwm restarts via
   XCloseDisplay+execvp, XAddToSaveSet reparents embedded icon windows
   back to root instead of destroying them, so the clients miss the
   DestroyNotify and won't re-request dock on their own. Identify them
   by WM_CLASS="Systray" and re-handshake through systraydock(). */
int systrayredock(Window w) {
  XClassHint ch = {NULL, NULL};
  int issystray;

  if (!tray_show || !systray)
    return 0;
  if (!XGetClassHint(dpy, w, &ch))
    return 0;
  issystray = (ch.res_name && strcmp(ch.res_name, "Systray") == 0);
  if (ch.res_name) XFree(ch.res_name);
  if (ch.res_class) XFree(ch.res_class);
  if (issystray)
    systraydock(w);
  return issystray;
}

Monitor *systraytomon(Monitor *m) {
  Monitor *t;
  int i, n;
  if (!tray_pinning) {
    if (!m)
      return selmon;
    return m == selmon ? m : NULL;
  }
  for (n = 1, t = mons; t && t->next; n++, t = t->next)
    ;
  for (i = 1, t = mons; t && t->next && i < tray_pinning; i++, t = t->next)
    ;
  if (tray_pinning_fail_first && n < tray_pinning)
    return mons;
  return t;
}

/* window parenting tray icons and owning the tray selection: the separate
   systray window in 32-bit mode, the owner monitor's barwin in flat mode */
static Window traywin(void) {
  if (flatbar) {
    Monitor *m = systraytomon(NULL);
    return m ? m->barwin : None;
  }
  return systray ? systray->win : None;
}

/* GtkStatusIcon (yad --notification) reads _NET_SYSTEM_TRAY_ICON_SIZE off the
   selection owner to size a themed icon and falls back to 16px when it is
   missing. Advertise the height the tray already gives its icons, so a client
   does not scale against that stale default. */
static void settrayiconsize(Window w) {
  int size = bh - 2 * tray_pad;
  unsigned long value = size > 0 ? (unsigned long)size : 1;

  XChangeProperty(dpy, w, netatom[NetSystemTrayIconSize], XA_CARDINAL, 32,
                  PropModeReplace, (unsigned char *)&value, 1);
}

/* the flyout is a root child on the tray monitor's bar row; use the same
   24-bit visual as the window that parents tray icons in this bar mode */
static void systraypanecreate(void) {
  XSetWindowAttributes wa;
  XClassHint ch = {"dwm-systray-pane", "dwm-systray-pane"};
  Visual *pv;
  unsigned int pd;
  Colormap pcm;

  if (!tray_show || !systray || systray->pane)
    return;
  if (!systraytomon(NULL))
    return; /* monitors not up yet; a later dock retries */
  if (flatbar) {
    pv = visual;
    pd = depth;
    pcm = cmap;
  } else {
    pv = DefaultVisual(dpy, screen);
    pd = (unsigned int)DefaultDepth(dpy, screen);
    pcm = DefaultColormap(dpy, screen);
  }
  wa.override_redirect = True;
  wa.background_pixel = scheme[SchemeSystray][ColBg].pixel;
  wa.border_pixel = scheme[SchemeSystray][ColBorder].pixel;
  wa.colormap = pcm;
  wa.event_mask = ButtonPressMask | ExposureMask;
  systray->pane = XCreateWindow(
      dpy, root, 0, 0, 1, 1, bar_borderpx, pd, InputOutput, pv,
      CWOverrideRedirect | CWBackPixel | CWBorderPixel | CWColormap |
          CWEventMask,
      &wa);
  XSetClassHint(dpy, systray->pane, &ch);
  XStoreName(dpy, systray->pane, "dwm-systray-pane");
  /* folded icons get the pane as their XEMBED manager; some clients read
     the icon size/orientation from that parent instead of the selection
     owner and would otherwise fall back to a 16px icon */
  settrayiconsize(systray->pane);
  XChangeProperty(dpy, systray->pane, netatom[NetSystemTrayOrientation],
                  XA_CARDINAL, 32, PropModeReplace,
                  (unsigned char *)&netatom[NetSystemTrayOrientationHorz], 1);
}

/* place the folded icons in a grid and keep the pane attached to the tray
   corner. Icons stay children of the pane for their whole lifetime; only
   the pane is mapped/unmapped when the chevron is toggled. */
static void systraypanelayout(int mapicons, int refresh) {
  Client *i;
  Client **folded;
  Monitor *m;
  int n = 0, cols, rows, cellw = 1, cellh = 1, gap = tray_spacing;
  int bw = (int)bar_borderpx;
  int pad = tray_pad - bw;
  int maxcols, innerw, innerh, outerw, outerh, x, y, k, r, c, roww;
  int bx = 0, by = 0;
  Window child;

  if (!tray_show || !systray || !systray->pane)
    return;
  if (!(m = systraytomon(NULL)))
    return;
  if (pad < 0)
    pad = 0; /* the pane border already supplies the rest of tray_pad */
  for (i = systray->icons; i; i = i->next)
    if (i->folded) {
      n++;
      if (i->w > cellw)
        cellw = i->w;
      if (i->h > cellh)
        cellh = i->h;
    }
  if (n == 0)
    return;
  folded = ecalloc((size_t)n, sizeof(*folded));
  k = 0;
  for (i = systray->icons; i; i = i->next)
    if (i->folded)
      folded[k++] = i;
  /* the flyout shows the folded set in reverse tray_order order; the bar
     row keeps the configured order */
  for (r = 0; r < n / 2; r++) {
    Client *swap = folded[r];

    folded[r] = folded[n - 1 - r];
    folded[n - 1 - r] = swap;
  }
  cols = (int)tray_pane_cols;
  if (cols <= 0) {
    cols = 1;
    while (cols * cols < n)
      cols++;
  }
  if (cols > n)
    cols = n;
  /* fit the width first: a long row is worse than an extra row */
  maxcols = (m->ww - 2 * sp - 2 * pad - 2 * bw + gap) / (cellw + gap);
  if (maxcols < 1)
    maxcols = 1;
  if (cols > maxcols)
    cols = maxcols;
  rows = (n + cols - 1) / cols;
  /* size from the actual row widths so tray_spacing is the real gap between
     icons; a uniform max cell would add centring slack on narrow icons */
  innerw = 0;
  for (r = 0; r < rows; r++) {
    roww = 0;
    for (c = 0; c < cols && r * cols + c < n; c++) {
      if (c)
        roww += gap;
      roww += folded[r * cols + c]->w > 0 ? folded[r * cols + c]->w : 1;
    }
    if (roww > innerw)
      innerw = roww;
  }
  innerw += 2 * pad;
  innerh = 2 * pad + rows * cellh + (rows - 1) * gap;
  outerw = innerw + 2 * bw;
  outerh = innerh + 2 * bw;
  if (outerw > m->mw - 2 * sp) {
    outerw = m->mw - 2 * sp;
    innerw = outerw - 2 * bw;
    if (innerw < 1)
      innerw = 1;
  }
  if (outerh > m->mh) {
    outerh = m->mh;
    innerh = outerh - 2 * bw;
    if (innerh < 1)
      innerh = 1;
  }
  /* anchor the flyout to the chevron, not to the tray's right edge: the
     "fold" token can put the chevron anywhere in the row */
  if (systray->btn &&
      XTranslateCoordinates(dpy, systray->btn, root, 0, 0, &bx, &by, &child))
    x = bx;
  else
    x = m->mx + m->mw - sp - outerw;
  y = m->topbar ? m->by + vp + bh + gap : m->by + vp - gap - outerh;
  if (x + outerw > m->mx + m->mw - sp)
    x = m->mx + m->mw - sp - outerw;
  if (x < m->mx + sp)
    x = m->mx + sp;
  if (y < m->my)
    y = m->my;
  if (y + outerh > m->my + m->mh)
    y = m->my + m->mh - outerh;
  XMoveResizeWindow(dpy, systray->pane, x, y, (unsigned int)innerw,
                    (unsigned int)innerh);
  k = 0;
  for (r = 0; r < rows; r++) {
    x = pad;
    y = pad + r * (cellh + gap);
    for (c = 0; c < cols && k < n; c++, k++) {
      i = folded[k];
      i->x = x;
      i->y = y + (cellh - i->h) / 2;
      i->mon = m;
      XMoveResizeWindow(dpy, i->win, i->x, i->y,
                        i->w > 0 ? (unsigned int)i->w : 1,
                        i->h > 0 ? (unsigned int)i->h : 1);
      if (mapicons) {
        if (i->tags) {
          XMapRaised(dpy, i->win);
          /* the pane may have moved or shrunk after an icon left; make the
             surviving clients repaint their cell instead of showing stale
             pixels (composited tray icons are especially sensitive) */
          if (refresh)
            XClearArea(dpy, i->win, 0, 0, 0, 0, True);
        } else {
          XUnmapWindow(dpy, i->win);
        }
      }
      x += (i->w > 0 ? i->w : 1) + gap;
    }
  }
  free(folded);
}

/* clicks in the already focused client never reach dwm, so an open flyout
   could not see them. A sync passive grab on that window lets buttonpress()
   dismiss the pane and replay the press; configured client bindings stay more
   specific and keep matching ahead of the wildcard. */
static void systraygrabdismiss(Client *c) {
  if (!tray_show || !systray || !systray->paneopen || !c)
    return;
  XGrabButton(dpy, AnyButton, AnyModifier, c->win, False, BUTTONMASK,
              GrabModeSync, GrabModeSync, None, None);
}

static void systraypaneopen(void) {
  Monitor *m;

  if (!tray_show || !systray || systray->paneopen || !systrayfoldcount())
    return;
  if (!(m = systraytomon(NULL)) || !m->showbar)
    return; /* nothing to anchor to while the bar is hidden */
  systraypanecreate();
  if (!systray->pane)
    return;
  systray->paneopen = 1;
  systraygrabdismiss(selmon ? selmon->sel : NULL);
  /* size/place first, then map the pane before its children so a client
     gets a real MapNotify with a viewable parent and draws at the final
     icon size on the first open, not only after a toggle */
  systraypanelayout(0, 0);
  XMapRaised(dpy, systray->pane);
  systraypanelayout(1, 1);
  systraybtnredraw();
  systraytimer = hovernow() + SYSTRAY_RELAYOUT_DELAY;
}

static void systraypaneclose(void) {
  if (!systray || !systray->paneopen)
    return;
  systray->paneopen = 0;
  if (selmon && selmon->sel)
    grabbuttons(selmon->sel, 1); /* drop the pane-dismiss wildcard grab */
  if (systray->pane)
    XUnmapWindow(dpy, systray->pane);
  systraybtnredraw();
}

/* keep the pane geometry and icon cells in step with the tray, and drop an
   open pane once its last folded icon is gone */
static void systraypanesync(int refresh) {
  if (!systray)
    return;
  systraypanelayout(systray->paneopen, refresh);
  if (systray->paneopen && !systrayfoldcount())
    systraypaneclose();
}

void togglesystray(const Arg *arg, unsigned int event) {
  (void)arg;
  (void)event;
  if (systray && systray->paneopen)
    systraypaneclose();
  else
    systraypaneopen();
}

void tag(const Arg *arg, unsigned int event) {
  if (selmon->sel && arg->ui & TAGMASK) {
    Client *c = selmon->sel;
    unsigned int t = arg->ui & TAGMASK;
    c->tags = t;
    updatewmdesktop(c);
    updateclientlist();
    focus(NULL);
    arrange_(selmon, DRAW_TITLES);
    if (policy_follow_moved_client) {
      view(arg, event);
      if (t && !(t & (t - 1)) && !HIDDEN(c))
        focus(c);
    }
  }
}

void tagmon(const Arg *arg, unsigned int event) {
  Client *c = selmon->sel;
  Monitor *m;
  if (!c || !mons->next)
    return;
  m = dirtomon(arg->i);
  sendmon(c, m);
  if (policy_follow_moved_client && !HIDDEN(c)) {
    setcurrentmon(m);
    focus(c);
  }
}

void togglebar(const Arg *arg, unsigned int event) {
  selmon->showbar = selmon->pertag->showbars[selmon->pertag->curtag] =
      !selmon->showbar;
  updatebarpos(selmon);
  resizebarwin(selmon);
  if (tray_show && !flatbar && systray) {
    /* the tray is a root child on its own monitor's bar row, exactly like
       updatesystray(): root-relative y strands it off-screen whenever that
       monitor does not start at y=0 (and moves it when another monitor's
       bar is toggled) */
    Monitor *tm = systraytomon(NULL);
    XWindowChanges wc;
    if (tm) {
      wc.y = tm->by + vp;
      XConfigureWindow(dpy, systray->win, CWY, &wc);
    }
  }
  if (tray_show && systray && systray->paneopen) {
    Monitor *tm = systraytomon(NULL);
    if (tm && !tm->showbar)
      systraypaneclose();
  }
  arrange(selmon);
}

/* cycle the bar's tab rendering: one titled pill per client, a single shared
   pill of icons, and one pill per client with only the focused pill titled.
   The mode decides the row's layout and the tab icon's own size
   (TabModeIcons keeps room for the selection dot), so every client's tab-sized
   icon is rebuilt and every bar is redrawn; the old slot geometry and any open
   tab tooltip go with it. */
static void toggletabmode(const Arg *arg, unsigned int event) {
  Monitor *m;
  Client *c;

  if (tab_mode == TabModeIcons)
    tab_mode = TabModeIconTitle;
  else if (tab_mode == TabModeIconTitle)
    tab_mode = TabModeIconTitleActive;
  else
    tab_mode = TabModeIcons;
  for (m = mons; m; m = m->next) {
    m->tabanim_from = NULL;
    m->tabanim_seen = NULL;
    anim_stop(&m->tabanim);
    pillanim_reset(m);
    for (c = m->clients; c; c = c->next)
      updateicon(c);
  }
  baranim_next = 0;
#if HOVER_PREVIEWS
  hoverhide();
#endif
  drawbars();
}

/* flip the per-client titlebar (config default 1): recompute th, refresh
   frame extents, and force each client through resizeclient so c->win is
   re-placed, the client is notified, and the strip is repainted. Size hints
   are re-applied first (they account for the new title offset) so terminals
   like kitty keep cell-aligned client areas instead of padding. */
static void toggletitle(const Arg *arg, unsigned int event) {
  Monitor *m;
  Client *c;
  int x, y, w, h;

  title_show = !title_show;
  th = title_show ? drw->fonts->h + 2 * title_pad : 0;
  for (m = mons; m; m = m->next)
    for (c = m->clients; c; c = c->next) {
      x = c->x;
      y = c->y;
      w = c->w;
      h = c->h;
      setframeextents(c);
      /* arrange() alone misses this: unchanged frame geometry short-circuits
         in applysizehints, so placeclient() would never run. */
      if (!c->isfullscreen)
        applysizehints(c, &x, &y, &w, &h, 0);
      resizeclient(c, x, y, w, h);
    }
  arrange(NULL);
}

/* find the Layout entry whose arrange function matches, so single-master modes
   can switch to / restore from their host layout without hardcoding an index */
static const Layout *findlayout(void (*arrange)(Monitor *)) {
  unsigned int i;
  for (i = 0; i < LENGTH(layouts); i++)
    if (layouts[i].arrange == arrange)
      return &layouts[i];
  return &layouts[0];
}

/* Enter/exit or switch a single-master mode. mode 1 = focusmaster (host
   centeredfloatingmaster), mode 2 = maximize (host monocle). Pressing the key
   for the active mode exits it; pressing the other one switches modes. Leaving
   a mode restores the layout that was active before the first mode was entered
   (fmlast, kept across mode switches). */
static void setfmmode(int mode, void (*arrange)(Monitor *)) {
  unsigned int t = selmon->pertag->curtag;
  int *f = &selmon->pertag->focusmaster[t];
  const Layout *host = findlayout(arrange);

  if (*f == mode) {
    /* leaving the mode: clear it, restore the pre-mode layout if recorded */
    *f = 0;
    if (selmon->pertag->fmlast[t]) {
      setlayout(&((Arg){.v = (void *)selmon->pertag->fmlast[t]}), KeyPressMask);
      selmon->pertag->fmlast[t] = NULL;
    } else {
      arrange(selmon);
    }
    return;
  }

  /* entering (or switching to) the mode: only the first entry from plain mode
     records the layout to restore later; switching 1<->2 keeps the original */
  if (!*f && selmon->lt[selmon->sellt] != host)
    selmon->pertag->fmlast[t] = selmon->lt[selmon->sellt];
  *f = mode;
  if (selmon->lt[selmon->sellt] != host)
    setlayout(&((Arg){.v = (void *)host}), KeyPressMask);
  else
    arrange(selmon);
}

void focusmaster(const Arg *arg, unsigned int event) {
  setfmmode(1, centeredfloatingmaster); /* focusmaster: host = centeredfloatingmaster */
}

void maximize(const Arg *arg, unsigned int event) {
  setfmmode(2, monocle); /* maximize: host = monocle (all tiled stacked) */
}

/* focused client when any single-master mode is active for m's current tag,
   else NULL. Callers use it for both focusmaster (mode 1) and maximize (mode 2):
   focus() rearranges on focus switch so the focused window stays the visible
   master / topmost monocle window. */
static Client *focusclient(Monitor *m) {
  Client *c = m->sel;
  if (!m->pertag->focusmaster[m->pertag->curtag] || !c || c->mon != m)
    return NULL;
  if (c->isfloating || !ISVISIBLE(c) || HIDDEN(c))
    return NULL;
  return c;
}

/* single-master mode for m's current tag: 0 off, 1 focusmaster, 2 maximize */
static int focusmode(Monitor *m) {
  return focusclient(m) ? m->pertag->focusmaster[m->pertag->curtag] : 0;
}

void togglefloatingclient(Client *c) {
  if (!c || c->isfullscreen) /* no support for fullscreen windows */
    return;
  if (c->isfloating && !c->isfixed) {
    /* floating -> tiled: remember the floating geometry ... */
    c->sfx = c->x;
    c->sfy = c->y;
    c->sfw = c->w;
    c->sfh = c->h;
    c->isfloating = 0;
  } else {
    /* ... tiled -> floating: go back to it (fixed windows stay floating) */
    c->isfloating = 1;
    if (c->sfw > 0)
      resize(c, c->sfx, c->sfy, c->sfw, c->sfh, 0);
    else
      resize(c, c->x, c->y, c->w, c->h, 0);
  }

  arrange(c->mon);
}

void togglefloating(const Arg *arg, unsigned int event) {
  (void)arg;
  togglefloatingclient(selmon->sel);
}

void toggletag(const Arg *arg, unsigned int event) {
  unsigned int newtags;

  if (!selmon->sel)
    return;
  newtags = selmon->sel->tags ^ (arg->ui & TAGMASK);
  if (newtags) {
    selmon->sel->tags = newtags;
    updatewmdesktop(selmon->sel);
    updateclientlist();
    focus(NULL);
    arrange_(selmon, DRAW_TITLES);
  }
}

void toggleview(const Arg *arg, unsigned int event) {
  unsigned int newtagset =
      selmon->tagset[selmon->seltags] ^ (arg->ui & TAGMASK);

  if (newtagset) {
    selmon->tagset[selmon->seltags] = newtagset;

    if (newtagset == TAGMASK) {
      selmon->pertag->prevtag = selmon->pertag->curtag;
      selmon->pertag->curtag = 0;
    } else if (selmon->pertag->curtag == 0 ||
               !(newtagset & 1u << (selmon->pertag->curtag - 1))) {
      /* the current tag is gone or 0 means "all tags": fall back to the
         first tag still selected */
      selmon->pertag->prevtag = selmon->pertag->curtag;
      selmon->pertag->curtag = firsttag(newtagset);
    }

    /* apply settings for this view */
    applypertag(selmon);
    pillview_reset(selmon);

    if (selmon->showbar != selmon->pertag->showbars[selmon->pertag->curtag])
      togglebar(NULL, event);

    focus(NULL);
    arrange_(selmon, DRAW_TITLES);
    updatecurrentdesktop();
  }
}

#if HOVER_PREVIEWS
void freehspic(Client *c) {
  if (c->hspic) {
    XRenderFreePicture(dpy, c->hspic);
    c->hspic = None;
  }
  if (c->hspm) {
    XFreePixmap(dpy, c->hspm);
    c->hspm = None;
  }
  c->hspw = c->hsph = 0;
}
#endif

void freeicon(Client *c) {
  if (c->icon) {
    XRenderFreePicture(dpy, c->icon);
    c->icon = None;
  }
  if (c->tabicon) {
    XRenderFreePicture(dpy, c->tabicon);
    c->tabicon = None;
  }
  if (c->titleicon) {
    XRenderFreePicture(dpy, c->titleicon);
    c->titleicon = None;
  }
  c->tabicon_size = 0;
  c->titleicon_size = 0;
}

void togglewin(const Arg *arg, unsigned int event) {
  Client *c = (Client *)arg->v;

  if (c == selmon->sel) {
    hidewin(c);
    focus(NULL);
    arrange_(c->mon, DRAW_TITLES);
  } else {
    if (HIDDEN(c))
      showwin(c);
    focus(c);
    restack_(selmon, 0);
  }
}

void unfocus(Client *c, int setfocus) {
  if (!c)
    return;
  grabbuttons(c, 0);
  if (c->frame != None)
    XSetWindowBorder(dpy, c->frame, winscheme[SchemeNorm][ColBorder].pixel);
  if (setfocus) {
    XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
    XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
  }
}

void unmanage(Client *c, int destroyed) {
  Monitor *m = c->mon, *tm;
  XWindowChanges wc;
  int i;

  for (tm = mons; tm; tm = tm->next) {
    if (tm->tabanim_from == c) {
      tm->tabanim_from = NULL;
      anim_stop(&tm->tabanim);
    }
    if (tm->tabanim_seen == c)
      tm->tabanim_seen = NULL;
  }
  runwindowhook(c, "close");
  for (i = 0; i < switchern; i++)
    if (switcherlist[i] == c)
      switcherlist[i] = NULL;
  detach(c);
  detachstack(c);
  freeicon(c);
#if HOVER_PREVIEWS
  if (c == hoverc)
    hoverhide();
  freehspic(c);
#endif
  freestage(c);
  if (!destroyed) {
    wc.border_width = c->oldbw;
    XGrabServer(dpy); /* avoid race conditions */
    XSetErrorHandler(xerrordummy);
    /* give the client back to root and restore its border */
    XRemoveFromSaveSet(dpy, c->win);
    XReparentWindow(dpy, c->win, root, c->x, c->y);
    XConfigureWindow(dpy, c->win, CWBorderWidth, &wc);
    XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
    setclientstate(c, WithdrawnState);
    XSync(dpy, False);
    XSetErrorHandler(xerror);
    XUngrabServer(dpy);
  }
  if (c->frame != None)
    XDestroyWindow(dpy, c->frame);
  free(c);
  focus(NULL);
  updateclientlist();
  arrange_(m, DRAW_TITLES);
}

void unmapnotify(XEvent *e) {
  Client *c;
  XUnmapEvent *ev = &e->xunmap;

  if (frameclient(ev->window))
    return; /* frame unmaps are WM-initiated (hide/showhide), ignore */
  if ((c = wintoclient(ev->window))) {
    if (c->ignoreunmap > 0) {
      c->ignoreunmap--;
      return;
    }
#if HOVER_PREVIEWS
    if (c == hoverc)
      hoverhide();
#endif
    if (ev->send_event) {
      /* client-initiated withdraw (XWithdrawWindow, used by minimize-to-tray):
         treat like hide()'s Iconic, otherwise focusstackvis would select
         an unmapped window that never displays */
      setclientstate(c, WithdrawnState);
      c->hidden = 1;
      setwmstate(c, netatom[NetWMStateHidden], 1);
      updateicon(c);
      if (c == selmon->sel)
        focus(NULL);
      arrange(c->mon);
      drawbars();
    } else
      unmanage(c, 0);
  } else if ((c = wintosystrayicon(ev->window))) {
    /* KLUDGE! sometimes icons occasionally unmap their windows, but do
     * _not_ destroy them. We map those windows back. A folded icon whose
     * pane is closed must stay unmapped, or it would fight the pane state. */
    if (c->tags && (!c->folded || (systray && systray->paneopen)))
      XMapRaised(dpy, c->win);
    updatesystray(1);
  }
}

void updatebars(void) {
  Monitor *m;
  /* flat mode gives the barwin a solid background so tray icons resolving
     ParentRelative land on the unified bar color; 32-bit mode keeps 0 for
     real translucency. SchemeSystray bg IS the flat bar base. */
  XSetWindowAttributes wa = {.override_redirect = True,
                             .background_pixel = flatbar ? scheme[SchemeSystray][ColBg].pixel : 0,
                             .border_pixel = 0,
                             .colormap = cmap,
                             .event_mask = ButtonPressMask | ExposureMask |
                                           EnterWindowMask | LeaveWindowMask |
                                           PointerMotionMask};
  XClassHint ch = {"dwm", "dwm"};
  for (m = mons; m; m = m->next) {
    if (!m->barwin) {
      /* flat mode takes a real X border (picom can round it); it lives inside
         the bar rect like the 32-bit systray window's, so the inner size is
         the bar rect minus one border per side (see barwininnersize) */
      unsigned int bw, bhh;
      barwininnersize(m, &bw, &bhh);
      wa.border_pixel = flatbar ? scheme[SchemeSystray][ColBorder].pixel : 0;
      m->barwin = XCreateWindow(dpy, root, m->wx + sp, m->by + vp, bw, bhh,
                        flatborder, depth, InputOutput, visual,
                        CWOverrideRedirect | CWBackPixel | CWBorderPixel |
                            CWColormap | CWEventMask,
                        &wa);
      XDefineCursor(dpy, m->barwin, cursor[CurNormal]->cursor);
      if (tray_show && !flatbar && systray && m == systraytomon(m))
        XMapRaised(dpy, systray->win);
      XMapRaised(dpy, m->barwin);
      XSetClassHint(dpy, m->barwin, &ch);
    }
  }
  /* flat mode owns the tray on a barwin, so adoption must follow barwin
     creation (randr re-init recreates them too); the 32-bit window needs
     no such hook */
  if (tray_show && flatbar)
    updatesystray(0);
}

void updatebarpos(Monitor *m) {
  /* the flat barwin's X border is part of the bar rect (see
     barwininnersize), so the reserved space is the plain bar height in both
     modes */
  m->wy = m->my;
  m->wh = m->mh;
  if (m->showbar) {
    m->wh = m->wh - bar_pad_v - bh;
    m->by = m->topbar ? m->wy : m->wy + m->wh + bar_pad_v;
    m->wy = m->topbar ? m->wy + bh + vp : m->wy;
  } else
    m->by = -bh - vp;
  pillanim_reset(m);
}

/* Primary tag index for EWMH desktop mapping (DESKTOP <-> tag).
 * Multi-tag windows appear once, under their lowest set bit.
 * Sticky (~0, e.g. bilichat-tui) naturally falls to 0 (first group).
 * tags == 0 (untagged) also maps to 0. */
static int clientdesktop(Client *c) {
  unsigned int i;

  if (!c || !c->tags)
    return 0;
  for (i = 0; i < LENGTH(tags); i++)
    if (c->tags & 1 << i)
      return (int)i;
  return 0;
}

static void updatenumberofdesktops(void) {
  unsigned long n = LENGTH(tags);

  XChangeProperty(dpy, root, netatom[NetNumberOfDesktops], XA_CARDINAL, 32,
                  PropModeReplace, (unsigned char *)&n, 1);
}

static void updatedesktopnames(void) {
  Atom utf8 = XInternAtom(dpy, "UTF8_STRING", False);
  /* icon+name per tag, NUL-separated per EWMH */
  char buf[LENGTH(tags) * 64];
  size_t off = 0;
  unsigned int i;

  for (i = 0; i < LENGTH(tags); i++) {
    char text[64];
    size_t len;

    template_expand(tag_text, tag_placeholder, &i, text, sizeof(text));
    len = strlen(text) + 1;
    if (off + len > sizeof(buf))
      break;
    memcpy(buf + off, text, len);
    off += len;
  }
  XChangeProperty(dpy, root, netatom[NetDesktopNames], utf8, 8,
                  PropModeReplace, (unsigned char *)buf, off);
}

static void updatecurrentdesktop(void) {
  unsigned long d = 0;
  unsigned int i;

  if (selmon)
    for (i = 0; i < LENGTH(tags); i++)
      if (selmon->tagset[selmon->seltags] & 1 << i) {
        d = i;
        break;
      }
  XChangeProperty(dpy, root, netatom[NetCurrentDesktop], XA_CARDINAL, 32,
                  PropModeReplace, (unsigned char *)&d, 1);
}

static void updatewmdesktop(Client *c) {
  unsigned long d;

  if (!c)
    return;
  d = (unsigned long)clientdesktop(c);
  XChangeProperty(dpy, c->win, netatom[NetWMDesktop], XA_CARDINAL, 32,
                  PropModeReplace, (unsigned char *)&d, 1);
}

void updateclientlist() {
  Client *c;
  Monitor *m;
  /* Global tag-first order: collect in (monitor, m->clients) order (= bar
   * relative order), then stable-sort by primary tag only. Equal tags keep
   * their (monitor, bar) order. m->clients itself is never reordered.
   * Published with a single Replace so readers never see a partial list. */
  Client **order = NULL;
  Window *wins = NULL;
  size_t n = 0, cap = 0;
  size_t i, j;

  for (m = mons; m; m = m->next)
    for (c = m->clients; c; c = c->next) {
      if (n == cap) {
        size_t ncap = cap ? cap * 2 : 32;
        Client **norder = ecalloc(ncap, sizeof(*norder));
        if (order) {
          memcpy(norder, order, n * sizeof(*order));
          free(order);
        }
        order = norder;
        cap = ncap;
      }
      order[n++] = c;
    }
  /* stable insertion sort by primary tag */
  for (i = 1; i < n; i++) {
    Client *tmp = order[i];
    int td = clientdesktop(tmp);
    j = i;
    while (j > 0 && clientdesktop(order[j - 1]) > td) {
      order[j] = order[j - 1];
      j--;
    }
    order[j] = tmp;
  }
  if (!n) {
    XDeleteProperty(dpy, root, netatom[NetClientList]);
    return;
  }
  wins = ecalloc(n, sizeof(*wins));
  for (i = 0; i < n; i++)
    wins[i] = order[i]->win;
  free(order);
  XChangeProperty(dpy, root, netatom[NetClientList], XA_WINDOW, 32,
                  PropModeReplace, (unsigned char *)wins, n);
  free(wins);
}

int updategeom(void) {
  int dirty = 0;

#ifdef XINERAMA
  if (XineramaIsActive(dpy)) {
    int i, j, n, nn;
    Client *c;
    Monitor *m;
    XineramaScreenInfo *info = XineramaQueryScreens(dpy, &nn);
    XineramaScreenInfo *unique = NULL;

    for (n = 0, m = mons; m; m = m->next, n++)
      ;
    /* only consider unique geometries as separate screens */
    unique = ecalloc(nn, sizeof(XineramaScreenInfo));
    for (i = 0, j = 0; i < nn; i++)
      if (isuniquegeom(unique, j, &info[i]))
        memcpy(&unique[j++], &info[i], sizeof(XineramaScreenInfo));
    XFree(info);
    nn = j;

    /* new monitors if nn > n */
    for (i = n; i < nn; i++) {
      for (m = mons; m && m->next; m = m->next)
        ;
      if (m)
        m->next = createmon();
      else
        mons = createmon();
    }
    for (i = 0, m = mons; i < nn && m; m = m->next, i++)
      if (i >= n || unique[i].x_org != m->mx || unique[i].y_org != m->my ||
          unique[i].width != m->mw || unique[i].height != m->mh) {
        dirty = 1;
        m->num = i;
        m->mx = m->wx = unique[i].x_org;
        m->my = m->wy = unique[i].y_org;
        m->mw = m->ww = unique[i].width;
        m->mh = m->wh = unique[i].height;
        updatebarpos(m);
      }
    /* removed monitors if n > nn */
    for (i = nn; i < n; i++) {
      for (m = mons; m && m->next; m = m->next)
        ;
      /* the monitor is about to disappear; leave desktop mode while its
         clients are still attached, or they stay hidden on the survivor */
      if (m->desktop_mode)
        desktopoff(m);
      while ((c = m->clients)) {
        dirty = 1;
        m->clients = c->next;
        detachstack(c);
        c->mon = mons;
        policy_attach_top ? attach(c) : attachbottom(c);
        attachstack(c);
      }
      if (m == selmon)
        selmon = mons;
      cleanupmon(m);
    }
    free(unique);
  } else
#endif /* XINERAMA */
  {    /* default monitor setup */
    if (!mons)
      mons = createmon();
    if (mons->mw != sw || mons->mh != sh) {
      dirty = 1;
      mons->mw = mons->ww = sw;
      mons->mh = mons->wh = sh;
      updatebarpos(mons);
    }
  }
  if (dirty) {
    selmon = mons;
    selmon = wintomon(root);
  }
  return dirty;
}

void updatenumlockmask(void) {
  unsigned int i, j;
  XModifierKeymap *modmap;

  numlockmask = 0;
  modmap = XGetModifierMapping(dpy);
  for (i = 0; i < 8; i++)
    for (j = 0; j < modmap->max_keypermod; j++)
      if (modmap->modifiermap[i * modmap->max_keypermod + j] ==
          XKeysymToKeycode(dpy, XK_Num_Lock))
        numlockmask = (1 << i);
  XFreeModifiermap(modmap);
}

void updatesizehints(Client *c) {
  long msize;
  XSizeHints size;

  if (!XGetWMNormalHints(dpy, c->win, &size, &msize))
    /* size is uninitialized, ensure that size.flags aren't used */
    size.flags = PSize;
  if (size.flags & PBaseSize) {
    c->basew = size.base_width;
    c->baseh = size.base_height;
  } else if (size.flags & PMinSize) {
    c->basew = size.min_width;
    c->baseh = size.min_height;
  } else
    c->basew = c->baseh = 0;
  if (size.flags & PResizeInc) {
    c->incw = size.width_inc;
    c->inch = size.height_inc;
  } else
    c->incw = c->inch = 0;
  if (size.flags & PMaxSize) {
    c->maxw = size.max_width >= 1 && size.max_width <= 65535
                  ? size.max_width
                  : 0;
    c->maxh = size.max_height >= 1 && size.max_height <= 65535
                  ? size.max_height
                  : 0;
  } else
    c->maxw = c->maxh = 0;
  if (size.flags & PMinSize) {
    c->minw = size.min_width;
    c->minh = size.min_height;
  } else if (size.flags & PBaseSize) {
    c->minw = size.base_width;
    c->minh = size.base_height;
  } else
    c->minw = c->minh = 0;
  if (size.flags & PAspect) {
    c->mina = (float)size.min_aspect.y / size.min_aspect.x;
    c->maxa = (float)size.max_aspect.x / size.max_aspect.y;
  } else
    c->maxa = c->mina = 0.0;
  c->isfixed = (c->maxw && c->maxh && c->maxw == c->minw && c->maxh == c->minh);
  c->hintsvalid = 1;
}

void updatestatus(void) {
  if (!gettextprop(root, XA_WM_NAME, stext, sizeof(stext)))
    strcpy(stext, "dwm-" VERSION);
  statusgen++; /* stext changed: let statusparse() re-split it */
  drawbar(selmon);
}

/* unified systray dock entry point shared by clientmessage() and scan().
 * Must include the full XEMBED handshake (EmbeddedNotify + XSelectInput +
 * setclientstate) — skipping any of these causes SNI bridge tools like
 * SysTray-X (and their managed icons, e.g. xunlei via SNI) to either draw
 * blank or block waiting for embed confirmation. */
void systraydock(Window w) {
  XWindowAttributes wa;
  XSetWindowAttributes swa;
  XClassHint ch = {"Systray", "systray"};
  Client *c;
  Window parent;

  if (!tray_show || !systray || !w)
    return;
  /* a dock request can name the tray window itself, the root, or a window
     this WM already manages. Reparenting/save-setting such a window makes X
     raise BadMatch/BadAlloc, and xerror() turns an unexpected X error into a
     fatal exit: a broken tray client must never take the WM down. */
  if (w == traywin() || w == root ||
      (systray && systray->pane && w == systray->pane) ||
      (systray && systray->btn && w == systray->btn)) {
    fprintf(stderr, "dwm: ignoring systray dock of the %s window\n",
            w == root ? "root" : "tray");
    return;
  }
  /* prevent double-dock: if the same window is already in the systray
   * (e.g. scan() re-docked it before the client's own dock request),
   * skip to avoid duplicate entries and blank slots. */
  if (wintosystrayicon(w))
    return;
  /* a client that maps its icon before sending the dock request is briefly
     managed as a normal window; release it so the tray starts from a root
     child and the save-set/reparent requests cannot fail */
  {
    Client *managed = wintoclient(w);
    if (managed)
      unmanage(managed, 0);
  }

  c = ecalloc(1, sizeof(Client));
  c->win = w;
  c->mon = selmon;

  {
    XClassHint hint = {NULL, NULL};
    /* a redock after a hot restart finds WM_CLASS already stamped "Systray";
       the app's own class survives in our property, so tray_order keeps
       working and a fresh dock can spot the leftover it replaces */
    if (gettextprop(c->win, xatom[SystrayClass], c->class, sizeof c->class))
      c->fromredock = 1;
    else if (XGetClassHint(dpy, c->win, &hint)) {
      const char *name = hint.res_name ? hint.res_name : hint.res_class;
      if (name) {
        strncpy(c->class, name, sizeof(c->class) - 1);
        c->class[sizeof(c->class) - 1] = '\0';
      }
      if (hint.res_name) XFree(hint.res_name);
      if (hint.res_class) XFree(hint.res_class);
    }
    XChangeProperty(dpy, c->win, xatom[SystrayClass], XA_STRING, 8,
                    PropModeReplace, (unsigned char *)c->class, strlen(c->class));
  }

  c->folded = systrayfolded(c);
  if (c->folded) {
    systraypanecreate();
    if (!systray->pane)
      c->folded = 0; /* no pane yet: prefer a visible inline icon */
  }

  /* a fresh dock from the app replaces the leftover scan() re-docked, so the
     old window is dropped instead of showing two icons */
  if (!c->fromredock) {
    Client **cur = &systray->icons;
    while (*cur) {
      Client *o = *cur;
      if (o->fromredock && strcmp(o->class, c->class) == 0) {
        *cur = o->next;
        /* detach the leftover: unmap it now and drop it from the save set
           so a later dwm restart cannot re-dock it as a second icon */
        XUnmapWindow(dpy, o->win);
        XRemoveFromSaveSet(dpy, o->win);
        free(o);
        continue;
      }
      cur = &(*cur)->next;
    }
  }

  XSetClassHint(dpy, c->win, &ch);
  if (!XGetWindowAttributes(dpy, c->win, &wa)) {
    fprintf(stderr, "dwm: systray window vanished before dock\n");
    free(c);
    return;
  }
  c->x = c->oldx = c->y = c->oldy = 0;
  c->w = c->oldw = wa.width;
  c->h = c->oldh = wa.height;
  c->oldbw = wa.border_width;
  c->bw = 0;
  c->isfloating = True;
  {
    long flags;

    c->tags = xembed_flags(c->win, &flags) && !(flags & XEMBED_MAPPED) ? 0 : 1;
  }
  updatesizehints(c);
  updatesystrayicongeom(c, wa.width, wa.height);
  /* the window may still disappear between the attribute read and the dock;
     a swallowed error here drops the icon, not the whole WM */
  XSetErrorHandler(xerrordummy);
  XAddToSaveSet(dpy, c->win);
  XSelectInput(dpy, c->win,
               StructureNotifyMask | PropertyChangeMask | ResizeRedirectMask);
  parent = systrayiconparent(c);
  XReparentWindow(dpy, c->win, parent, 0, 0);
  swa.background_pixel = scheme[SchemeSystray][ColBg].pixel;
  XChangeWindowAttributes(dpy, c->win, CWBackPixel, &swa);
  XSetWindowBackgroundPixmap(dpy, c->win, ParentRelative);
  sendevent(c->win, netatom[Xembed], StructureNotifyMask, CurrentTime,
            XEMBED_EMBEDDED_NOTIFY, 0, parent, XEMBED_EMBEDDED_VERSION);
  XSync(dpy, False);
  XSetErrorHandler(xerror);
  setclientstate(c, NormalState);

  {
    int rank = trayrank(c->class);
    Client **cur;
    for (cur = &systray->icons; *cur && trayrank((*cur)->class) < rank; cur = &(*cur)->next);
    c->next = *cur;
    *cur = c;
  }
  /* a sorted insert can shift existing icons; force repaint like removal */
  updatesystray(3);
  /* some clients (e.g. the SNI bridge) resize themselves just after the
     embed handshake; re-apply geometry once they have settled */
  systraytimer = hovernow() + SYSTRAY_RELAYOUT_DELAY;
}

#define TRAY_MANAGER_DELAY 500 /* ms before announcing the new tray owner */

/* Announce the new tray owner once, after a short delay. Sending MANAGER at the
   moment the selection is taken races the icon teardown of a hot restart:
   GtkStatusIcon (yad --notification) caches the new manager window while its
   icon widget is unrealized, does not send a dock request, and then ignores all
   later announcements as "same manager" -- the icon never comes back. One
   delayed announce lands after the teardown; a client that starts later queries
   the selection owner itself, so it needs no extra broadcast. */
static void traymanagerarm(void) {
  traytimer = hovernow() + TRAY_MANAGER_DELAY;
}

static void traymanagerfire(void) {
  Window w = traywin();

  traytimer = 0;
  if (!tray_show || !w)
    return;
  if (XGetSelectionOwner(dpy, netatom[NetSystemTray]) != w)
    return;
  sendevent(root, xatom[Manager], StructureNotifyMask, CurrentTime,
            netatom[NetSystemTray], w, 0, 0);
  XSync(dpy, False);
}

/* flat-mode tray: the owner monitor's barwin is the tray window. Icons live
   as its children in bar-local coords from barw (the bar layout already
   reserves their width via stw), on the unified background. */
static void updatesystraymerged(int flag) {
  XSetWindowAttributes wa;
  Client *i;
  Monitor *m = systraytomon(NULL);
  unsigned int base, tw, inner;
  int updatebar = flag & 1, refresh = flag & 2;

  if (!m || !m->barwin)
    return; /* monitors not up yet; a later call adopts */
  if (systray->mon != m) {
    /* adopt (or migrate) ownership to this monitor's barwin */
    wa.event_mask = ButtonPressMask | ExposureMask | EnterWindowMask |
                    LeaveWindowMask | PointerMotionMask | SubstructureNotifyMask;
    XSelectInput(dpy, m->barwin, wa.event_mask);
    XChangeProperty(dpy, m->barwin, netatom[NetSystemTrayOrientation], XA_CARDINAL, 32,
                    PropModeReplace, (unsigned char *)&netatom[NetSystemTrayOrientationHorz], 1);
    settrayiconsize(m->barwin);
    XSetSelectionOwner(dpy, netatom[NetSystemTray], m->barwin, CurrentTime);
    if (XGetSelectionOwner(dpy, netatom[NetSystemTray]) != m->barwin)
      return; /* lost the race; retry on the next call */
    traymanagerarm();
    XSync(dpy, False);
    for (i = systray->icons; i; i = i->next) {
      i->mon = m;
      if (i->folded)
        continue; /* folded icons stay in the fold pane */
      XReparentWindow(dpy, i->win, m->barwin, i->x, i->y);
    }
    if (systray->btn)
      XReparentWindow(dpy, systray->btn, m->barwin, 0, 0);
    systray->mon = m;
  }

  inner = barwininnerw(m);
  tw = getsystraywidth();
  base = inner > tw ? inner - tw : 1;
  systrayrowplace(m, (int)base, systrayicony(), 1, refresh);
  XSync(dpy, False);

  if (updatebar)
    drawbar(m);
}

void updatesystray(int flag) {
  XSetWindowAttributes wa;
  XWindowChanges wc;
  Monitor *m;
  unsigned int x, w = 1, xpad = 0, ypad = 0;
  int updatebar = flag&1;
  int refresh_icon = flag&2;

  if (!tray_show)
    return;
  if (!(m = systraytomon(NULL)))
    return;
  x = m->mx + m->mw;
  xpad = sp;
  ypad = vp;

  if (flatbar) {
    /* the struct is allocated eagerly so icon tracking never sees NULL,
       even before the first adoption (barwin missing above just defers) */
    if (!systray)
      systray = ecalloc(1, sizeof(Systray));
    updatesystraymerged(flag);
    systraypanesync(refresh_icon);
    return;
  }
  if (!systray) {
    /* init systray */
    systray = ecalloc(1, sizeof(Systray));
    systray->win = XCreateSimpleWindow(dpy, root, x - sp, m->by + vp,
                             w > 2 * bar_borderpx ? w - 2 * bar_borderpx : 1,
                             bh > 2 * bar_borderpx ? bh - 2 * bar_borderpx : 1,
                             bar_borderpx, scheme[SchemeSystray][ColBorder].pixel,
                             scheme[SchemeSystray][ColBg].pixel);
    wa.background_pixel = scheme[SchemeSystray][ColBg].pixel;
    wa.event_mask        = ButtonPressMask | ExposureMask | SubstructureNotifyMask;
    wa.override_redirect = True;
    wa.border_pixel = scheme[SchemeSystray][ColBorder].pixel;
    XChangeProperty(dpy, systray->win, netatom[NetSystemTrayOrientation], XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&netatom[NetSystemTrayOrientationHorz], 1);
    settrayiconsize(systray->win);
    XChangeWindowAttributes(dpy, systray->win, CWEventMask|CWOverrideRedirect|CWBackPixel|CWBorderPixel, &wa);
    uint32_t opacity = (uint32_t)(alphas[SchemeSystray][1] * 0x01010101U);
    XChangeProperty(dpy, systray->win, netatom[NetWMWindowOpacity], XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&opacity, 1);
    XMapRaised(dpy, systray->win);
    XSetSelectionOwner(dpy, netatom[NetSystemTray], systray->win, CurrentTime);
    if (XGetSelectionOwner(dpy, netatom[NetSystemTray]) == systray->win) {
      traymanagerarm();
      XSync(dpy, False);
    } else {
      fprintf(stderr, "dwm: unable to obtain system tray.\n");
      XDestroyWindow(dpy, systray->win);
      free(systray);
      systray = NULL;
      return;
    }
  }

  w = systrayrowplace(m, 0, systrayicony(), 1, refresh_icon);
  if (w == 0)
    w = 1;
  /* the tray is a child of the bar row: a runaway width would make the
     ConfigureWindow below fail with BadAlloc */
  if (w > (unsigned int)m->ww)
    w = (unsigned int)m->ww;
  x -= w;
  XSetWindowBackground(dpy, systray->win, scheme[SchemeSystray][ColBg].pixel);
  XMoveResizeWindow(dpy, systray->win, x - xpad, m->by + ypad,
                    w > 2 * bar_borderpx ? w - 2 * bar_borderpx : 1,
                    bh > 2 * bar_borderpx ? bh - 2 * bar_borderpx : 1);
  wc.x = x - xpad;
  wc.y = m->by + ypad;
  wc.width = w > 2 * bar_borderpx ? w - 2 * bar_borderpx : 1;
  wc.height = bh > 2 * bar_borderpx ? bh - 2 * bar_borderpx : 1;
  wc.stack_mode = Above;
  wc.sibling = m->barwin;
  XConfigureWindow(dpy, systray->win, CWX | CWY | CWWidth | CWHeight | CWSibling | CWStackMode, &wc);
  XMapWindow(dpy, systray->win);
  XSync(dpy, False);

  systraypanesync(refresh_icon);

  if (updatebar)
    drawbar(m);
}

/* window attributes that cache palette pixels instead of repainting them */
static void updatewindowcolors(void) {
  Monitor *m;
  Client *c;
  XSetWindowAttributes wa = {0};

  for (m = mons; m; m = m->next) {
    if (m->barwin) {
      wa.background_pixel = flatbar ? scheme[SchemeSystray][ColBg].pixel : 0;
      wa.border_pixel = flatbar ? scheme[SchemeSystray][ColBorder].pixel : 0;
      XChangeWindowAttributes(dpy, m->barwin, CWBackPixel | CWBorderPixel,
                              &wa);
    }
    for (c = m->clients; c; c = c->next)
      if (c->frame != None)
        XSetWindowBorder(dpy, c->frame,
                         (c == m->sel ? winscheme[SchemeSel]
                                      : winscheme[SchemeNorm])[ColBorder].pixel);
  }
  if (!systray)
    return;
  if (!flatbar && systray->win) {
    wa.background_pixel = scheme[SchemeSystray][ColBg].pixel;
    wa.border_pixel = scheme[SchemeSystray][ColBorder].pixel;
    XChangeWindowAttributes(dpy, systray->win, CWBackPixel | CWBorderPixel,
                            &wa);
    /* repaint gaps the icon children do not cover with the new background */
    XClearWindow(dpy, systray->win);
  }
  if (systray->pane) {
    wa.background_pixel = scheme[SchemeSystray][ColBg].pixel;
    wa.border_pixel = scheme[SchemeSystray][ColBorder].pixel;
    XChangeWindowAttributes(dpy, systray->pane, CWBackPixel | CWBorderPixel,
                            &wa);
    XClearWindow(dpy, systray->pane);
  }
  for (c = systray->icons; c; c = c->next)
    if (c->win) {
      wa.background_pixel = scheme[SchemeSystray][ColBg].pixel;
      XChangeWindowAttributes(dpy, c->win, CWBackPixel, &wa);
      XSetWindowBackgroundPixmap(dpy, c->win, ParentRelative);
    }
}

/* SIGUSR1: reload X resources and rebuild color schemes without a restart */
static void reloadtheme(void) {
  Monitor *m;
#if HOVER_PREVIEWS
  hoverhide();
#endif
  freeschemes();
  loadxrdb();
  reloadcursors();
  initschemes();
  drw_setscheme(drw, scheme[SchemeNorm]);
  for (m = mons; m; m = m->next)
    pillanim_reset(m);
  baranim_next = 0;
  if (framedrw)
    drw_setscheme(framedrw, winscheme[SchemeNorm]);
#if HOVER_PREVIEWS
  if (tooldrw)
    drw_setscheme(tooldrw, winscheme[SchemeTooltip]);
#endif
  if (switchdrw)
    drw_setscheme(switchdrw, winscheme[SchemeTooltip]);
  updatewindowcolors();
  drawbars();
  updatesystray(2);
  drawtitles();
  XSync(dpy, False);
}

void updatesystrayicongeom(Client *i, int w, int h) {
  int newh = bh - tray_pad * 2;

  if (!i)
    return;
  /* a 0x0 icon (or a vanished window's garbage) used to divide by zero, turn
     the aspect ratio into INT_MIN and wrap the unsigned tray width; X then
     failed ConfigureWindow with BadAlloc and the WM exited */
  if (newh < 1)
    newh = 1;
  if (w < 1)
    w = 1;
  if (h < 1)
    h = 1;
  i->h = newh;
  i->w = (int)((float)w * (float)i->h / (float)h);
  applysizehints(i, &(i->x), &(i->y), &(i->w), &(i->h), False);
  /* force icons into the systray dimensions if they don't want to; clients
     with max-height hints used to shrink below the row and look different.
     Recompute the width from the original aspect so the forced height does
     not stretch the icon. */
  if (i->h < 1)
    i->h = 1;
  if (i->h != newh) {
    i->w = (int)((float)w * (float)newh / (float)h);
    i->h = newh;
  }
  /* a bogus aspect must not size the icon (or the tray) past the screen */
  if (i->w < 1)
    i->w = 1;
  if (i->w > sw)
    i->w = sw;
  {
    Monitor *m = systraytomon(NULL);

    if (m) {
      unsigned int inner = barwininnerw(m);
      unsigned int chrome = pill_gap + tray_spacing;
      unsigned int avail = inner > chrome ? inner - chrome : 1;

      if (i->w > (int)avail)
        i->w = (int)avail;
    }
  }
  i->y = (bh - 2 * bar_borderpx - newh) / 2;
}

static int xembed_flags(Window w, long *flags) {
  int format;
  unsigned long n, extra;
  unsigned char *p = NULL;
  Atom actual;

  if (XGetWindowProperty(dpy, w, xatom[XembedInfo], 0L, 2L, False,
                         AnyPropertyType, &actual, &format, &n, &extra,
                         &p) != Success || !p)
    return 0;
  if (format != 32 || n < 1) {
    XFree(p);
    return 0;
  }
  *flags = *(long *)p;
  XFree(p);
  return 1;
}

void updatesystrayiconstate(Client *i, XPropertyEvent *ev) {
  long flags;
  int code = 0;

  if (!tray_show || !i || ev->atom != xatom[XembedInfo] ||
      !xembed_flags(i->win, &flags))
    return;

  if ((flags & XEMBED_MAPPED) && !i->tags) {
    i->tags = 1;
    code = XEMBED_WINDOW_ACTIVATE;
    if (!i->folded || (systray && systray->paneopen))
      XMapRaised(dpy, i->win);
    setclientstate(i, NormalState);
  } else if (!(flags & XEMBED_MAPPED) && i->tags) {
    i->tags = 0;
    code = XEMBED_WINDOW_DEACTIVATE;
    XUnmapWindow(dpy, i->win);
    setclientstate(i, WithdrawnState);
  } else
    return;
  sendevent(i->win, xatom[Xembed], StructureNotifyMask, CurrentTime, code, 0,
            systrayiconparent(i), XEMBED_EMBEDDED_VERSION);
}

void show(const Arg *arg, unsigned int event) {
  if (selmon->hidsel)
    selmon->hidsel = 0;
  showwin(selmon->sel);
}

void showall(const Arg *arg, unsigned int event) {
  Client *c = NULL;
  int focused = 0;

  selmon->hidsel = 0;
  for (c = selmon->clients; c; c = c->next) {
    if (ISVISIBLE(c))
      showwin(c);
  }
  if (!selmon->sel) {
    for (c = selmon->clients; c && !ISVISIBLE(c); c = c->next)
      ;
    if (c) {
      focus(c);
      focused = 1;
    }
  }
  restack_(selmon, focused ? 0 : (DRAW_BAR | DRAW_TITLES));
}

void showwin(Client *c) {
  if (!c)
    return;

  /* an explicit show is the escape hatch: leave desktop mode before the
     caller maps/focuses this client */
  if (c->mon->desktop_mode)
    desktopoff(c->mon);

  if (!HIDDEN(c)) {
    /* fallback: flag says visible but frame is actually unmapped
       (e.g. WM_STATE rewritten after hide()); remap or it stays selected-but-invisible */
    XWindowAttributes wa;
    if (XGetWindowAttributes(dpy, c->frame, &wa) && wa.map_state == IsViewable)
      return;
  }

  XMapWindow(dpy, c->frame);
  XMapWindow(dpy, c->win);
  c->hidden = 0;
  setclientstate(c, NormalState);
  setwmstate(c, netatom[NetWMStateHidden], 0);
  updateicon(c);
  arrange(c->mon);
  drawtitle(c);
}

void updatetitle(Client *c) {
  if (!gettextprop(c->win, netatom[NetWMName], c->name, sizeof c->name))
    gettextprop(c->win, XA_WM_NAME, c->name, sizeof c->name);
  if (c->name[0] == '\0') /* hack to mark broken clients */
    strcpy(c->name, broken);
  drawtitle(c);
}

void updateicon(Client *c) {
  int scm = c->mon->sel == c ? SchemeSel : SchemeNorm;
  unsigned int new_alpha;
  int tabsz, titlesz;

  if (c->hidden)
    scm = SchemeHid;

  new_alpha = alphas[scm][0];
  /* the tab icon is a second picture at a smaller size when the bar keeps
     room under it for the selection dot; 0 when both sizes agree */
  tabsz = tabiconsize();
  if (tabsz == ICONSIZE)
    tabsz = 0;
  titlesz = titleiconsize();
  if (c->icon_alpha == new_alpha && c->icon && c->tabicon_size == tabsz &&
      c->titleicon_size == titlesz)
    return;

  freeicon(c);
  c->icon_alpha = new_alpha;
  c->tabicon_size = tabsz;
  c->titleicon_size = titlesz;
  /* the themed .desktop icon wins over the client's own _NET_WM_ICON and
     ICCCM WM_HINTS icon so all windows of an app share its theme icon;
     clients such as WeChat and xterm publish no _NET_WM_ICON, so the
     .desktop fallback and, for tabs only, tab_icon_path in tabicon_get()
     still matter. Each slot asks for its own size so themed icons can pick
     the closest file. */
  c->icon = geticon(c, new_alpha, ICONSIZE, &c->icw, &c->ich);
  if (tabsz)
    c->tabicon = geticon(c, new_alpha, tabsz, &c->tabicw, &c->tabich);
  if (titlesz > 0)
    c->titleicon =
        geticon(c, new_alpha, titlesz, &c->titleicw, &c->titleich);
}


/* mirror _NET_WM_STATE_DEMANDS_ATTENTION into isurgent, the EWMH
   counterpart of the ICCCM urgency hint (re-derived from XUrgencyHint
   when the flag is absent). Never writes back to the client. */
void syncattention(Client *c) {
  if (hasatomprop(c, netatom[NetWMState], netatom[NetWMStateDemandsAttention]))
    c->isurgent = 1;
  else
    updatewmhints(c);
}

/* drop DEMANDS_ATTENTION from _NET_WM_STATE, keeping the other state atoms.
   The WM owns clearing it once the window got attention (EWMH 5.7), so a
   focused client does not re-light its tag on the next state change. */
void clearattention(Client *c) {
  setwmstate(c, netatom[NetWMStateDemandsAttention], 0);
}

void updatewindowtype(Client *c) {
  Atom wtype = getatomprop(c, netatom[NetWMWindowType]);

  if (hasatomprop(c, netatom[NetWMState], netatom[NetWMFullscreen]))
    setfullscreen(c, 1);
  if (wtype == netatom[NetWMWindowTypeDialog] ||
      wtype == netatom[NetWMWindowTypeSplash] ||
      wtype == netatom[NetWMWindowTypeUtility] ||
      wtype == netatom[NetWMWindowTypeNotification] ||
      wtype == netatom[NetWMWindowTypeMenu])
    c->isfloating = 1;
}

void updatewmhints(Client *c) {
  XWMHints *wmh;

  if ((wmh = XGetWMHints(dpy, c->win))) {
    int urgent = (wmh->flags & XUrgencyHint) ? 1 : 0;

    if (c == selmon->sel && urgent) {
      wmh->flags &= ~XUrgencyHint;
      XSetWMHints(dpy, c->win, wmh);
      urgent = 0;
    }
    if (hasatomprop(c, netatom[NetWMState],
                    netatom[NetWMStateDemandsAttention]))
      urgent = 1;
    c->isurgent = urgent;
    if (wmh->flags & InputHint)
      c->neverfocus = !wmh->input;
    else
      c->neverfocus = 0;
    XFree(wmh);
  }
}

void view(const Arg *arg, unsigned int event) {
  unsigned int tmptag;

  if ((arg->ui & TAGMASK) == selmon->tagset[selmon->seltags])
    return;
  selmon->seltags ^= 1; /* toggle sel tagset */
  if (arg->ui & TAGMASK) {
    selmon->tagset[selmon->seltags] = arg->ui & TAGMASK;
    selmon->pertag->prevtag = selmon->pertag->curtag;

    if (arg->ui == ~0)
      selmon->pertag->curtag = 0;
    else
      selmon->pertag->curtag = firsttag(arg->ui & TAGMASK);
  } else {
    tmptag = selmon->pertag->prevtag;
    selmon->pertag->prevtag = selmon->pertag->curtag;
    selmon->pertag->curtag = tmptag;
  }

  applypertag(selmon);
  pillview_reset(selmon);

  if (selmon->showbar != selmon->pertag->showbars[selmon->pertag->curtag])
    togglebar(NULL, event);

  focus(NULL);
  arrange_(selmon, DRAW_TITLES);
  updatecurrentdesktop();
}

Client *wintoclient(Window w) {
  Client *c;
  Monitor *m;

  for (m = mons; m; m = m->next)
    for (c = m->clients; c; c = c->next)
      if (c->win == w)
        return c;
  return NULL;
}

Monitor *wintomon(Window w) {
  int x, y;
  Client *c;
  Monitor *m;

  if (w == root && getrootptr(&x, &y))
    return recttomon(x, y, 1, 1);
  for (m = mons; m; m = m->next)
    if (w == m->barwin)
      return m;
  if (tray_show && systray && systray->pane && w == systray->pane &&
      (m = systraytomon(NULL)))
    return m;
  if (tray_show && systray && systray->btn && w == systray->btn &&
      (m = systraytomon(NULL)))
    return m;
  if ((c = wintoclient(w)))
    return c->mon;
  if ((c = frameclient(w)))
    return c->mon;
  return selmon;
}

Client *wintosystrayicon(Window w) {
  Client *i = NULL;

  if (!tray_show || !w || !systray)
    return i;
  for (i = systray->icons; i && i->win != w; i = i->next)
    ;
  return i;
}

/* There's no way to check accesses to destroyed windows, thus those cases are
 * ignored (especially on UnmapNotify's). Other types of errors call Xlibs
 * default error handler, which may call exit. */
int xerror(Display *dpy, XErrorEvent *ee) {
  if (ee->error_code == BadWindow ||
      (ee->request_code == X_SetInputFocus && ee->error_code == BadMatch) ||
      (ee->request_code == X_PolyText8 && ee->error_code == BadDrawable) ||
      (ee->request_code == X_PolyFillRectangle &&
       ee->error_code == BadDrawable) ||
      (ee->request_code == X_PolySegment && ee->error_code == BadDrawable) ||
      (ee->request_code == X_ConfigureWindow && ee->error_code == BadMatch) ||
      (ee->request_code == X_GrabButton && ee->error_code == BadAccess) ||
      (ee->request_code == X_GrabKey && ee->error_code == BadAccess) ||
      (ee->request_code == X_CopyArea && ee->error_code == BadDrawable))
    return 0;
  /* a vanishing/misbehaving tray icon can fail these two mid-dock; the
     request only failed (the icon is dropped or keeps its old size), the WM
     state is still consistent, so log it and keep running instead of taking
     the whole session down */
  if ((ee->request_code == X_ChangeSaveSet && ee->error_code == BadMatch) ||
      (ee->request_code == X_ConfigureWindow && ee->error_code == BadAlloc)) {
    fprintf(stderr, "dwm: ignored X error: request code=%d, error code=%d\n",
            ee->request_code, ee->error_code);
    return 0;
  }
  fprintf(stderr, "dwm: fatal error: request code=%d, error code=%d\n",
          ee->request_code, ee->error_code);
  return xerrorxlib(dpy, ee); /* may call exit */
}

int xerrordummy(Display *dpy, XErrorEvent *ee) { return 0; }

/* Startup Error handler to check if another window manager
 * is already running. */
int xerrorstart(Display *dpy, XErrorEvent *ee) {
  die("dwm: another window manager is already running");
  return -1;
}

void xinitvisual() {
  XVisualInfo *infos;
  XRenderPictFormat *fmt;
  int nitems;
  int i;
  /* 24-bit mode takes a plain TrueColor visual so tray icons accept the
     barwin as parent; the default 32-bit mode wants an alpha visual */
  int want = bar_mode == BarModeFlat ? 24 : 32;

  XVisualInfo tpl = {.screen = screen, .depth = want, .class = TrueColor};
  long masks = VisualScreenMask | VisualDepthMask | VisualClassMask;

  infos = XGetVisualInfo(dpy, masks, &tpl, &nitems);
  visual = NULL;
  for (i = 0; i < nitems; i++) {
    fmt = XRenderFindVisualFormat(dpy, infos[i].visual);
    if (fmt && fmt->type == PictTypeDirect &&
        (bar_mode == BarModeFlat ? !fmt->direct.alphaMask
                                 : fmt->direct.alphaMask)) {
      visual = infos[i].visual;
      depth = infos[i].depth;
      cmap = XCreateColormap(dpy, root, visual, AllocNone);
      useargb = bar_mode == BarModeArgb;
      break;
    }
  }

  XFree(infos);

  if (!visual) {
    visual = DefaultVisual(dpy, screen);
    depth = DefaultDepth(dpy, screen);
    cmap = DefaultColormap(dpy, screen);
    useargb = 0;
  }

  opaquevisual = visual;
  opaquedepth = depth;
  opaquecmap = cmap;
  opaqueactive = 0;
  if (opaque_windows && depth != 24) {
    XVisualInfo otpl = {.screen = screen, .depth = 24, .class = TrueColor};

    infos = XGetVisualInfo(dpy, masks, &otpl, &nitems);
    for (i = 0; i < nitems; i++) {
      fmt = XRenderFindVisualFormat(dpy, infos[i].visual);
      if (fmt && fmt->type == PictTypeDirect && !fmt->direct.alphaMask) {
        opaquevisual = infos[i].visual;
        opaquedepth = infos[i].depth;
        opaquecmap = XCreateColormap(dpy, root, opaquevisual, AllocNone);
        opaqueactive = 1;
        break;
      }
    }
    XFree(infos);
    if (!opaqueactive) {
      opaquevisual = visual;
      opaquedepth = depth;
      opaquecmap = cmap;
    }
  }
}

void zoom(const Arg *arg, unsigned int event) {
  Client *c = selmon->sel;

  if (!c || !selmon->lt[selmon->sellt]->arrange || c->isfloating)
    return;
  if (c == nexttiled(selmon->clients))
    if (!(c = nexttiled(c->next)))
      return;
  pop(c);
}

void restorestacking(void) {
  Atom sa = XInternAtom(dpy, "_DWM_STACKING", False);
  Atom actual;
  int fmt;
  unsigned long n, extra, i;
  unsigned char *data = NULL;
  Window *seq;
  Client *c;

  if (!getenv("DWM_RESTART"))
    return;
  if (XGetWindowProperty(dpy, root, sa, 0L, 100000L, False, XA_WINDOW,
                         &actual, &fmt, &n, &extra, &data) != Success || !data || fmt != 32)
    goto cleanup;
  seq = (Window *)data;

  /* rebuild stack list: iterate bottom→top so head-insert puts topmost at head */
  for (i = 0; i < n; i++)
    if ((c = wintoclient(seq[i]))) {
      detachstack(c);
      attachstack(c);
    }

  /* strictly restore X stacking order (bottom → top); stack frames,
     the saved ids are client windows */
  {
    XWindowChanges wc = {0};
    Window prev = 0;
    for (i = 0; i < n; i++) {
      if (!(c = wintoclient(seq[i])) || c->frame == None)
        continue;
      if (prev) {
        wc.sibling = prev;
        wc.stack_mode = Above;
        XConfigureWindow(dpy, c->frame, CWSibling | CWStackMode, &wc);
      }
      prev = c->frame;
    }
  }
  /* restore panel (bar/systray) vs client stacking: the new barwin and
     systray are mapped on top, so lower them below the bottommost
     fullscreen client (not the topmost one, or the bar would end up
     sandwiched between fullscreen clients), matching the normal-state
     model: tiled < bar/systray < fullscreen */
  {
    XWindowChanges wc = {0};
    Monitor *m2;
    Client *c2, *bottomfs;
    for (m2 = mons; m2; m2 = m2->next) {
      bottomfs = NULL;
      for (c2 = m2->stack; c2; c2 = c2->snext)
        if (ISVISIBLE(c2) && c2->isfullscreen)
          bottomfs = c2;
      if (bottomfs) {
        wc.sibling = bottomfs->frame;
        wc.stack_mode = Below;
        XConfigureWindow(dpy, m2->barwin, CWSibling | CWStackMode, &wc);
        if (tray_show && !flatbar && systray && systraytomon(m2) == m2)
          XConfigureWindow(dpy, systray->win, CWSibling | CWStackMode, &wc);
      }
    }
  }
  XSync(dpy, False);
  XDeleteProperty(dpy, root, sa);

cleanup:
  if (data)
    XFree(data);
  unsetenv("DWM_RESTART");
}

/* rebuild each monitor's client list in the saved tile order so the tile
   layout keeps its pre-restart ordering */
void restoreclientorder(void) {
  Monitor *m;
  Client *c, **orig = NULL;
  unsigned long i, j, n, orig_n;
  char name[64];

  for (m = mons; m; m = m->next) {
    Atom actual, ca;
    int fmt;
    unsigned long extra;
    unsigned char *data = NULL;
    Window *seq;

    snprintf(name, sizeof(name), "_DWM_CLIENTORDER_%d", m->num);
    ca = XInternAtom(dpy, name, False);
    if (XGetWindowProperty(dpy, root, ca, 0L, 100000L, False, XA_WINDOW,
                           &actual, &fmt, &n, &extra, &data) != Success ||
        !data || fmt != 32)
      goto cleanup;
    seq = (Window *)data;

    /* snapshot the current list so clients missing from the saved order
       keep their relative order and are appended afterwards */
    orig_n = 0;
    for (c = m->clients; c; c = c->next)
      orig_n++;
    orig = ecalloc(orig_n ? orig_n : 1, sizeof(*orig));
    for (c = m->clients, i = 0; c; c = c->next, i++)
      orig[i] = c;

    m->clients = NULL;
    for (i = 0; i < n; i++)
      for (j = 0; j < orig_n; j++)
        if (orig[j] && orig[j]->win == seq[i] && orig[j]->mon == m) {
          attachbottom(orig[j]);
          orig[j] = NULL;
          break;
        }
    for (i = 0; i < orig_n; i++)
      if (orig[i])
        attachbottom(orig[i]);
    free(orig);
    orig = NULL;

    /* re-tile so window geometry matches the restored order */
    arrangemon(m);

  cleanup:
    if (data)
      XFree(data);
    XDeleteProperty(dpy, root, ca);
  }
  updateclientlist();
}

/* restorestacking() clears m->sel mid-rebuild via detachstack();
   re-validate it so zoom()/pop() never see NULL/invisible sel. */
void restorefocus(void) {
  Monitor *m;
  Client *c;

  for (m = mons; m; m = m->next) {
    if (m->sel && m->sel->mon == m && ISVISIBLE(m->sel) && !HIDDEN(m->sel))
      continue;
    for (c = m->stack; c && (!ISVISIBLE(c) || HIDDEN(c)); c = c->snext)
      ;
    m->sel = c;
  }
  focus(NULL);
  arrange(NULL);
}

/* persist the client monitors, tags and geometry for the next hot restart */
static void persiststate(void) {
  // Store the client's current monitor, tag and floating state
  Atom da = XInternAtom(dpy, "_DWM_MONITOR", False);
  Atom dta = XInternAtom(dpy, "_DWM_TAG", False);
  Atom dfa = XInternAtom(dpy, "_DWM_FLOATING", False);
  Atom dfs = XInternAtom(dpy, "_DWM_FULLSCREEN", False);
  Monitor *m;
  Client *c;

  for (m = mons; m; m = m->next)
    for (c = m->clients; c; c = c->next) {
      unsigned long monnum = (unsigned long)m->num;
      unsigned long tag = c->tags;
      unsigned long fl = c->isfloating;
      unsigned long fstate[7] = {c->isfullscreen, c->oldx, c->oldy, c->oldw,
                                 c->oldh, c->oldstate, c->oldbw};
      setstateprop(c->win, da, &monnum, 1);
      setstateprop(c->win, dta, &tag, 1);
      setstateprop(c->win, dfa, &fl, 1);
      setstateprop(c->win, dfs, fstate, c->isfullscreen ? 7 : 0);
    }
  // Store the stacking order (bottom → top) as client windows; on
  // restart the frames are recreated, so only client ids stay valid
  {
    Atom sa = XInternAtom(dpy, "_DWM_STACKING", False);
    Monitor *sm;
    Client *sc;

    XDeleteProperty(dpy, root, sa);
    for (sm = mons; sm; sm = sm->next)
      /* m->stack head is topmost: prepend so the property reads bottom → top */
      for (sc = sm->stack; sc; sc = sc->snext)
        XChangeProperty(dpy, root, sa, XA_WINDOW, 32, PropModePrepend,
                        (unsigned char *)&sc->win, 1);
  }
  // Store the tile order per monitor
  {
    char name[64];

    for (m = mons; m; m = m->next) {
      Client *cc;

      snprintf(name, sizeof(name), "_DWM_CLIENTORDER_%d", m->num);
      Atom ca = XInternAtom(dpy, name, False);
      XDeleteProperty(dpy, root, ca);
      for (cc = m->clients; cc; cc = cc->next)
        XChangeProperty(dpy, root, ca, XA_WINDOW, 32, PropModeAppend,
                        (unsigned char *)&cc->win, 1);
    }
  }
}

/* the env tags survive the execvp that the X properties do not */
static void persistenvtags(void) {
  Monitor *m;

  // Store the monitor's current tag in the environment variable DWM_TAG_%d
  for (m = mons; m; m = m->next) {
    char buf[32];
    char val[8];

    snprintf(buf, sizeof(buf), "DWM_TAG_%d", m->num);
    snprintf(val, sizeof(val), "%u", m->tagset[m->seltags]);
    setenv(buf, val, 1);
  }
}

int main(int argc, char *argv[]) {
  blockrestartsignals(1);
  if (argc == 2 && !strcmp("-v", argv[1]))
    die("dwm-" VERSION);
  else if (argc != 1)
    die("usage: dwm [-v]");
  if (!setlocale(LC_CTYPE, "") || !XSupportsLocale())
    fputs("warning: no locale support\n", stderr);
  if (!(dpy = XOpenDisplay(NULL)))
    die("dwm: cannot open display");
  checkotherwm();
  XrmInitialize();
  loadxrdb();
  setup();
#ifdef __OpenBSD__
  if (pledge("stdio rpath proc exec", NULL) == -1)
    die("pledge");
#endif /* __OpenBSD__ */
  scan();
  restorestacking();
  restoreclientorder();
  restorefocus();
  runautostart();
  run();
  if (restart) {
    /* block across execvp: the new image must reach setup() before a
       queued restart signal is allowed to run (see blockrestartsignals) */
    blockrestartsignals(1);
    persiststate();
    setenv("DWM_RESTART", "1", 1);
    XCloseDisplay(dpy);
    persistenvtags();
    execvp(argv[0], argv);
    die("dwm: execvp %s:", argv[0]);
  }
  cleanup();
  XCloseDisplay(dpy);
  return EXIT_SUCCESS;
}
