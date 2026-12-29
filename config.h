#include <X11/X.h>
#include <X11/XF86keysym.h>

/*==========================================================================
 * dwm configuration, grouped by area; knobs are named <area>_<what>:
 *   theme   fonts, palette and per-scheme alpha
 *   window  borders, snapping, size hints, refresh rate and per-window rules
 *   layout  master size, presets, gaps and the layout list
 *   bar     geometry, zones, tags, tabs, titlebar, tray, hover previews
 *   keys    key/button bindings and the status click command
 *   policy  stack, hide and focus behaviour
 *========================================================================*/

/*--- theme: fonts, palette and per-scheme alpha -----------------------------*/

static const char *fonts[] = {
    "CaskaydiaCove Nerd Font:pixelsize=14:antialias=true;autohint=true",
    "Noto Sans Mono CJK SC:pixelsize=14:antialias=true;autohint=true",
};

static char col_black[]    = "#073642";  /*  0: black    */
static char col_red[]      = "#dc322f";  /*  1: red      */
static char col_green[]    = "#859900";  /*  2: green    */
static char col_yellow[]   = "#b58900";  /*  3: yellow   */
static char col_blue[]     = "#268bd2";  /*  4: blue     */
static char col_magenta[]  = "#d33682";  /*  5: magenta  */
static char col_cyan[]     = "#2aa198";  /*  6: cyan     */
static char col_white[]    = "#eee8d5";  /*  7: white    */
static char col_ab_black[] = "#000000";
static char *colors[][3] = {
    /*                      fg            bg           border    */
    // host
    [SchemeHost]     = { col_blue,     col_black,    col_black    },
    // tag
    [SchemeTagNorm]  = { col_white,    col_black,    col_black    },
    [SchemeTagSel]   = { col_black,    col_blue,     col_black    },
    // layout
    [SchemeLayout]   = { col_green,    col_black,    col_ab_black },
    // tabs
    [SchemeNorm]     = { col_white,    col_black,    col_ab_black },
    [SchemeSel]      = { col_black,    col_cyan,     col_cyan     },
    [SchemeHid]      = { col_white,    col_ab_black, col_ab_black },
    [SchemeTabIcons] = { col_white,    col_black,    col_black    },
    // status
    [SchemeStatus]   = { col_white,    col_black,    col_white    },
    // systray
    [SchemeSystray]  = { col_white,    col_black,    col_white    },
    // hover tooltip
    [SchemeTooltip]  = { col_blue,     col_black,    col_cyan     },
    // empty
    [SchemeEmpty]    = { col_ab_black, col_ab_black, col_black    },
};

#define OPAQUE        0xffU
#define TRANSPARENT   0x00U
#define BG_ALPHA      0xd0U
#define TAB_SEL_BG_ALPHA 0xe0U
#define TAB_HID_BG_ALPHA 0x66U

static const unsigned int alphas[][3]      = {
    /*                     fg            bg               border   */
    // host
    [SchemeHost]     = { OPAQUE,      TAB_SEL_BG_ALPHA, TRANSPARENT },
    // tag
    [SchemeTagNorm]  = { OPAQUE,      BG_ALPHA,         TRANSPARENT },
    [SchemeTagSel]   = { OPAQUE,      BG_ALPHA,         TRANSPARENT },
    // layout
    [SchemeLayout]   = { OPAQUE,      BG_ALPHA,         TRANSPARENT },
    // tabs
    [SchemeNorm]     = { OPAQUE,      BG_ALPHA,         TRANSPARENT },
    [SchemeSel]      = { OPAQUE,      TAB_SEL_BG_ALPHA, TAB_SEL_BG_ALPHA },
    [SchemeHid]      = { BG_ALPHA,    TAB_HID_BG_ALPHA, TRANSPARENT },
    [SchemeTabIcons] = { OPAQUE,      BG_ALPHA,         TRANSPARENT },
    // Status
    [SchemeStatus]   = { OPAQUE,      BG_ALPHA,         TRANSPARENT },
    // systray
    [SchemeSystray]  = { OPAQUE,      BG_ALPHA,         TRANSPARENT },
    // hover tooltip
    [SchemeTooltip]  = { OPAQUE,      TAB_SEL_BG_ALPHA, OPAQUE      },
    // empty
    [SchemeEmpty]    = { TRANSPARENT, TRANSPARENT,      TRANSPARENT },
};

/*--- window: borders, snapping, size hints, refresh rate and rules ----------*/

static const unsigned int borderpx = 2;   /* border pixel of windows */
static const unsigned int snap     = 32;  /* snap pixel */

static const int resizehints    = 1;    /* 1 means respect size hints in tiled resizals */
static const int lockfullscreen = 1;    /* 1 will force focus on the fullscreen window */
static const int refreshrate    = 144;  /* refresh rate (per second) for client move/resize */

static const Rule rules[] = {
    /* xprop(1):
     * WM_CLASS(STRING) = instance, class
     * WM_NAME(STRING) = title
     */
    /* class                instance    title     tags mask     isfloating    monitor       border width    notitle */
    /* notitle: 1 = never show the frame titlebar for this client (e.g. it draws its own);
       0 = auto (honor _MOTIF_WM_HINTS/_GTK_FRAME_EXTENTS). Trailing fields may be
       omitted and default to 0. Last matching rule wins, like the other fields. */
    {"firefox",             NULL,       NULL,     1 << 1,       0,            -1,          -1},
    {"chromium",            NULL,       NULL,     1 << 1,       0,            -1,          -1},
    {"Tor Browser",         NULL,       NULL,     1 << 1,       0,            -1,          -1},

    {"TelegramDesktop",     NULL,       NULL,     1 << 2,       0,            -1,          -1},
    {"wechat",              NULL,       NULL,     1 << 2,       0,            -1,           0},
    {"QQ",                  NULL,       NULL,     1 << 2,       0,            -1,          -1},

    {"DBeaver",             NULL,       NULL,     1 << 3,       0,            -1,          -1},
    {"resp",                NULL,       NULL,     1 << 3,       0,            -1,          -1},
    {"sqlitebrowser",       NULL,       NULL,     1 << 3,       0,            -1,          -1},

    {"xunlei",              NULL,       NULL,     1 << 5,       1,            -1,          -1},
    {"qBittorrent",         NULL,       NULL,     1 << 5,       0,            -1,          -1},

    {"obs",                 NULL,       NULL,     1 << 6,       0,            -1,          -1},

    {"qqmusic",             NULL,       NULL,     1 << 7,       1,            -1,          -1},
    {"netease-cloud-music", NULL,       NULL,     1 << 7,       1,            -1,          -1},

    {"steam",               NULL,       NULL,     1 << 8,       0,            -1,          -1},
    {"heroic",              NULL,       NULL,     1 << 8,       0,            -1,          -1},

    // all tags
    {"bilichat-tui",        NULL,       NULL,     (1<<10)-1,    1,            -1,          -1},

    // other only floating
    {"float-term",          NULL,       NULL,     0,            1,            -1,          -1},
    {"Godot_Engine",        NULL,       NULL,     0,            1,            -1,          -1},
    {"vlc",                 NULL,       NULL,     0,            1,            -1,          -1},
    {"mpv",                 NULL,       NULL,     0,            1,            -1,          -1},
    {"feh",                 NULL,       NULL,     0,            1,            -1,          -1},
    {"viewnior",            NULL,       NULL,     0,            1,            -1,          -1},
    {"peek",                NULL,       NULL,     0,            1,            -1,           0},
    {"flameshot",           NULL,       NULL,     0,            1,            -1,           0},
    {"scrcpy",              NULL,       NULL,     0,            1,            -1,          -1},
    {"Yad",                 NULL,       NULL,     0,            1,            -1,          -1},
    {"zenity",              NULL,       NULL,     0,            1,            -1,          -1},
    // wps
    {"wpsoffice",           NULL,       NULL,     0,            1,            -1,          -1},
    {"wpspdf",              NULL,       NULL,     0,            1,            -1,          -1},
    {"wps",                 NULL,       NULL,     0,            1,            -1,          -1},
    {"wpp",                 NULL,       NULL,     0,            1,            -1,          -1},
    {"et",                  NULL,       NULL,     0,            1,            -1,          -1},
    {"wemeetapp",           NULL,       NULL,     0,            1,            -1,           0},
    {"albert",              NULL,       NULL,     0,            1,            -1,           0},
};

/*--- layout: master size, presets, gaps and the layout list -----------------*/

static const float mfact           = 0.5;  /* factor of master area size [0.05..0.95] */
static const   int nmaster         = 1;    /* number of clients in master area */
static const char desktop_symbol[] = "[ ]"; /* layout slot while desktop mode is on */
static const char desktop_alert_symbol[] = "[!]"; /* ...and an activation was ignored */
static const float mfact_presets[] = { 0.2, 0.33333, 0.5, 0.66667, 0.8 }; /* Mod+R: cycle master area width preset */
static const float cfact_presets[] = { 0.5, 1.0, 2.0 };         /* Mod+Shift+R: cycle focused window size preset */

/* gaps: inner/outer spacing around tiled clients (vanitygaps) */
static const unsigned int gappih    = 6;
static const unsigned int gappiv    = 6;
static const unsigned int gappoh    = 8;
static const unsigned int gappov    = 8;
static                int smartgaps = 0;  /* 1 means no outer gap when there is only one window */

#define FORCE_VSPLIT 1 /* nrowgrid layout: force two clients to always split vertically */
#include "vanitygaps.c"

static const Layout layouts[] = {
    /* symbol     arrange function */
    { "[]=",      tile },    /* first entry is default */
    { "><>",      NULL },    /* no layout function means floating behavior */
    { "[M]",      monocle },
    { "[@]",      spiral },
    { "[\\]",     dwindle },
    { "H[]",      deck },
    { "TTT",      bstack },
    { "===",      bstackhoriz },
    { "HHH",      grid },
    { "###",      nrowgrid },
    { "---",      horizgrid },
    { ":::",      gaplessgrid },
    { "|M|",      centeredmaster },
    { ">M>",      centeredfloatingmaster },
};

/*--- bar: geometry, tray, zones, tags, tabs, titlebar, hover previews -------*/

static const int showbar = 1;  /* 0 means no bar */
static const int topbar  = 1;  /* 0 means bottom bar */
/* BarModeFlat: opaque flat bar with the systray merged into the barwin (needs
 * a real 24-bit TrueColor visual); BarModeArgb: 32-bit ARGB bar with a
 * separate systray window */
typedef enum { BarModeArgb, BarModeFlat } BarMode;
static const      BarMode bar_mode     = BarModeArgb;

/* Opaque windows: 1 = client frames, hover previews and the switcher use an
 * opaque 24-bit visual with opaque scheme colours (the bar still follows
 * bar_mode); 0 = they share the bar's visual. No effect with BarModeFlat. */
static const          int opaque_windows = 0;
static const          int bar_fontpad    = 8;
static const          int bar_pad_v      = 2;  /* vertical padding of bar */
static const          int bar_pad_h      = 2;  /* horizontal padding of bar */
static const unsigned int bar_borderpx   = 1;  /* bar and pill outline width in px; 0 = no outline */
static const          char host[]        = "";

#define ICONSIZE (bh - 2 * bar_borderpx - 4) /* or adaptively preserve 2 pixels each side */
#define ICONSPACING 4 /* space between icon and title */

/* systray: XEMBED tray, merged into the bar or a separate window */
static const          int tray_show               = 1;  /* 0 means no systray */
static const unsigned int tray_pinning            = 1;  /* 0: sloppy systray follows selected monitor, >0: pin systray to monitor X */
static const unsigned int tray_spacing            = 4;  /* systray spacing */
static const          int tray_pinning_fail_first = 1;  /* 1: if pinning fails, display systray on the first monitor, False: display systray on the last monitor*/
static const          int tray_pad                = 5;
/* Folding: every tray icon folds into a flyout pane by default. Only the
 * classes in tray_inline stay in the bar; the pane is opened by the chevron
 * in the tray row, positioned by the "fold" token in tray_order below.
 * tray_fold = 0 restores the old all-inline tray. */
static const          int tray_fold               = 1;
static const unsigned int tray_pane_cols          = 3;  /* pane grid columns; 0 = auto */
static const         char *tray_inline[]          = {
  "dwm-tray-notify",
  "dwm-tray-mail",
  "dwm-tray-rss",
  "fcitx",
  "dwm-tray-screencast",
  "nm-applet",
  "pasystray",
  "mate-power-manager",
  "wechat",
  NULL
};
/* Draw order for every tray icon, inline and folded alike. The "fold" token
 * is the chevron's own position: move it anywhere in this list to move the
 * chevron. The "..." token remains the fallback rank for clients not listed
 * here and is not a button. Folding membership is decided by tray_inline[]
 * above, not by this list. ~/.dwm/dwm-tray.sh passes yad
 * `--name/--class=dwm-tray-<key>` (exec -a only changes argv[0], not
 * WM_CLASS), so each status icon docks under its own class. */
static const         char *tray_order[]           = {
  "dwm-tray-notify",
  "dwm-tray-mail",
  "dwm-tray-rss",
  "fcitx",
  //---- fold ----
  "...",
  "dwm-tray-screencast",
  "dwm-tray-mpd",
  "dwm-tray-docker",
  "dwm-tray-proxy",
  "fold",
  "udiskie",
  "blueman",
  //---- fold ----
  "wechat",
  "nm-applet",
  "pasystray",
  "mate-power-manager",
  NULL
};

/* bar modules: items are grouped into three zones and each zone is filled
 * in array order. left starts at the bar's left edge, right ends at its
 * right edge (the systray is reserved there) and center is sized to its own
 * content and centred on the monitor's middle (the systray is not part of that
 * middle), clamped so it never runs over a side zone.
 * BarTabs stretches when its fixed width does not fit, so keep it last.
 * Every status block is its own item, ST(Cpu), and consecutive
 * BarHost/BarTags/BarLayout/BarStatus items share one pill; { BarPillBreak, 0 }
 * starts a new pill. BarTabs always starts its own pill and never joins.
 * A St* id the writer leaves out (empty panel, portrait cut) draws nothing.
 * NOTE: StVolume is not listed in any zone although the writer still emits
 * it; add a ST(Volume) item to show it. */
static const BarItem bar_left[] = {
  { BarHost, 0 }, { BarLayout, 0 }, { BarPillBreak, 0 },
  { BarTags, 0 }, { BarPillBreak, 0 },
  ST(Cpu), ST(Mem), ST(Disk), { BarPillBreak, 0 },
};
static const BarItem bar_center[] = { { BarTabs, 0 } };
/* the indicator icons (~/.dwm/dwm-tray.sh: mail, rss, notify, proxy,
 * screencast, mpd, docker) live in the systray, not in this zone */
static const BarItem bar_right[]  = {
  ST(Net), ST(VPSBandwidth), { BarPillBreak, 0},
  ST(Weather), ST(Date)
};

/* portrait monitors (wh > ww) use these zones instead; orientation is a config
 * choice now, so a different set of status ids belongs here too (the writer no
 * longer emits a cut marker). A portrait zone defined as an alias follows its
 * landscape zone; replace the alias with an array to customize it. */
static const BarItem bar_left_portrait[] = {
  { BarHost, 0 }, { BarLayout, 0 }, { BarPillBreak, 0 },
  { BarTags, 0 }, { BarPillBreak, 0 },
  ST(Cpu), ST(Mem)
};
#define bar_center_portrait bar_center
#define bar_right_portrait bar_right

/* tags pill layout: compile-time switch (no runtime toggle).
 * 1 = Compact: one pill with the selected tag's [icon name] on the left and
 *     a fixed row of status dots on the right (tiny dot = empty, filled =
 *     occupied/selected).
 * 0 = Full: every tag draws its own [icon name] pill, widths vary with
 *     occupancy.
 * The unused layout's code and constants are not compiled. */
#define TAG_PILL_COMPACT 1

/* tags[] only defines the number of tags (TAGMASK depends on LENGTH(tags)); its text is not rendered. */
static const char tag_text[]   = "{icon} {name}";  /* tag text template; placeholders: {name}, {icon}, {index} */
#if TAG_PILL_COMPACT
static const char tag_combo_text[] = "󰕘  [{count}]";  /* Compact multi-select label in the fixed left cell; placeholder: {count} */
#endif
static const char *tags[]      = {
  "",
  "",
  "󰭹",
  "",
  "",
  "",
  "",
  "",
  ""
};
static const char *tag_names[] = {
  " Dev",
  " Web",
  "Chat",
  "Util",
  "Misc",
  " DL ",
  " Vid",
  " Mus",
  "Game"
};

/* pill: shared geometry for every bar pill (tags, layout, status, tabs).
   pill_radius is clamped to lpad at startup (pillr); pill_gap separates
   pills, zones and TabModeIconTitle pills. */
static const unsigned int pill_radius = 6;
static const unsigned int pill_gap    = 6;
static const unsigned int pill_anim_ms = 140; /* bar pill width/position transition in ms; 0 = instant */
static const int status_snap_delta = 4; /* status pill width changes within this many px snap instead of animating; 0 = always animate */

#if TAG_PILL_COMPACT
/* Compact status dots: radius in px and gap in px between dot hitboxes */
static const unsigned int tag_dot_radius = 4;
static const unsigned int tag_sel_dot_radius = 6;  /* selected dot, centred in the same pitch cell; clamped to keep clear of neighbours */
static const unsigned int tag_dot_gap    = 8;
/* Compact empty dot: tiny filled dot in SchemeTagNorm fg, 0 = draw nothing (keep spacing) */
static const unsigned int tag_empty_dot_radius = 1;
static const unsigned int tag_anim_ms    = 80; /* Compact tag selection transition in ms; 0 = instant */
#endif

/* stacked status rows: point size of the half-height rows, derived from
   fonts[] above, so family and fallback order stay identical to the bar.
   Two rows must fit in bh, so keep this well below the main size. */
static const unsigned int stacked_fontsize = 12;

/* stacked status rows: 1 = a block carrying ^s^ draws two half-height rows,
   0 = the break is ignored and rows join on one line */
static const int stacked_rows = 1;

static const unsigned int tab_width    = 16;         /* TabModeIconTitle: pill width; TabModeIconTitleActive: active pill width, in characters */
static const         char tab_text[]   = "{title}";  /* TabModeIconTitle and TabModeIconTitleActive; {title}, {class} */
static const unsigned int tab_icon_gap = 8;          /* TabModeIcons only: space in px between icons in the shared pill */

/* tab rendering mode:
 * TabModeIconTitle:       one pill per client, icon + title (tab_text), tab_width wide
 * TabModeIcons:           every icon in a single shared pill, tab_text is ignored
 * TabModeIconTitleActive: one pill per client; the focused pill is icon + title
 *                         (tab_text) at fixed tab_width, the rest icon-only;
 *                         focus changes animate over pill_anim_ms
 * Starts in this mode; MODKEY|ShiftMask+b (toggletabmode) cycles the mode at runtime. */
typedef enum { TabModeIconTitle, TabModeIcons, TabModeIconTitleActive } TabMode;
static TabMode tab_mode = TabModeIcons;

/* how TabModeIconTitle sizes its pills:
 * TabFit   keep tab_width while the row fits, level it to the zone otherwise
 * TabFill  always level the row to the zone
 * TabFixed always keep tab_width (pills that would not fit are dropped) */
typedef enum { TabFit, TabFill, TabFixed } TabSize;
static const TabSize tab_size = TabFit;

/* how TabModeIcons marks the current window:
 * TabMarkStroke: outline the icon (tab_icon_stroke px)
 * TabMarkDot:    a filled dot under it (tab_dot px); hidden clients get a
 *                hollow one instead
 * TabMarkNone:   no icon mark; the pill and the hidden alpha still show state
 * Only TabModeIcons reads this: TabModeIconTitle and TabModeIconTitleActive
 * already mark selection with the pill colour and never stroke the icon or
 * draw a dot. */
typedef enum { TabMarkStroke, TabMarkDot, TabMarkNone } TabMark;
static TabMark tab_mark = TabMarkStroke;

/* TabMarkDot only: radius of the dots under an icon, 0 = none. The tab icons
 * shrink to leave room for them. It can default to a real radius now that
 * tab_mark (not this value) decides whether a dot is drawn at all. */
static const unsigned int tab_dot = 2;

/* TabModeIcons only, with TabMarkStroke: halo width in px (1..2). The halo
 * follows the icon's own alpha, so it hugs the artwork instead of boxing the
 * cell. */
static const unsigned int tab_icon_stroke = 2;

/* TabModeIcons only: percent of the halo colour taken from the pill's
 * foreground, the rest mixed toward its background. 100 keeps the raw
 * foreground, 50 gives a softer mid-tone. */
static const unsigned int tab_icon_stroke_mix = 50;

static const char tab_icon_path[] = "$HOME/.dwm/assets/tab-fallback.png";  /* last resort when every client and desktop source misses; missing file = no icon */

/* titlebar: per-client decorations */
static                int title_show      = 1;          /* 0 means no titlebar, 1 shows a per-client titlebar (height = font height + 2 * title_pad) */
static const          int title_hide_fullscreen = 1;    /* 1 = hide the titlebar in fullscreen (Mod+Shift+f: monocle layout with the bar hidden); [M] and maximize (Mod+f) keep theirs; floating windows keep theirs */
static const unsigned int title_pad       = 4;          /* per-side padding; titlebar height = font height + 2 * title_pad */
static const          int title_show_icon = 1;          /* 1 = draw the client icon at the left of the titlebar, 0 = text only */
static const          int title_align     = 1;          /* text alignment, icon stays left: 0 = left, 1 = center (true center of full width), 2 = right */
static const         char title_text[]    = "{title}";  /* titlebar text template; placeholders: {title}, {class} (same as tab_text) */
static const         char *title_btns[]   = { "", "", "" }; /* titlebar buttons, left to right: minimize, maximize, close. The order is fixed (0 = hide, 1 = togglefloating, 2 = killclient); only the labels are configurable. */

// hover previews: compile-time opt-in. 0 compiles out the hidden-client
// snapshots and client-tab tooltip; 1 builds them (switcher thumbnails stay
// available either way).
#define HOVER_PREVIEWS 1
#if HOVER_PREVIEWS
static const unsigned int hover_delay            = 500;  /* ms of resting on a tab before the tooltip appears */
static const unsigned int hover_preview_w        = 720;  /* max live preview width; height follows the monitor aspect */
static const unsigned int hover_preview_refresh  = 300;  /* ms between live preview refreshes */
static const unsigned int hover_pad              = 6;    /* tooltip content padding from the border */
static const unsigned int hover_gap              = 4;    /* gap between the preview and the title */
#endif
static const unsigned int hover_preview_borderpx = 2;    /* px highlight border around previews (switcher cards and live previews) */

/* Window switcher overlay: the switcher row in keys[] below drives it —
   the row's key cycles the highlight (Shift+key steps back), the row's
   modifiers are the hold that commits on release. Windows-style thumbnail
   cards wrap into extra rows when they exceed the monitor width; title
   below each card. */
static const unsigned int switcher_preview_w = 240;   /* thumbnail preview width in px; card width and 16:9 height derive from it */

/*--- keys: key/button bindings and the status click command -----------------*/

#define MODKEY Mod4Mask
#define SUPKEY Mod1Mask
#define TAGKEYS(KEY, TAG)                                                 \
    {MODKEY,                           KEY, view,       {.ui = 1 << TAG}},  \
    {MODKEY | ShiftMask,               KEY, toggleview, {.ui = 1 << TAG}},  \
    {MODKEY | ControlMask,             KEY, tag,        {.ui = 1 << TAG}},  \
    {MODKEY | ControlMask | ShiftMask, KEY, toggletag,  {.ui = 1 << TAG}},

/* helper for spawning shell commands in the pre dwm-5.0 fashion */
#define SHCMD(cmd) { .v = (const char *[]) { "/bin/sh", "-c", cmd, NULL } }
#define LAUNCHCMD(...) { .v = (const char *[]) { "/bin/sh", "-c", "$HOME/.dwm/dwm-launcher.sh \"$@\"", "dwm-launcher", __VA_ARGS__, NULL } }

// don't change or surround it by {}
static const char *layoutmenu_cmd = "$HOME/.dwm/dwm-layoutmenu.sh";

static Key keys[] = {
    /* modifier                    key                       function        argument */
    {MODKEY,                       XK_t,                     spawn,          LAUNCHCMD("term")},
    {MODKEY,                       XK_n,                     spawn,          LAUNCHCMD("term", "float")},
    {MODKEY,                       XK_e,                     spawn,          LAUNCHCMD("fm")},
    {0,                            XF86XK_AudioLowerVolume,  spawn,          SHCMD("$HOME/.dwm/tools/volume.sh down")},
    {0,                            XF86XK_AudioRaiseVolume,  spawn,          SHCMD("$HOME/.dwm/tools/volume.sh up")},
    {0,                            XF86XK_AudioMute,         spawn,          SHCMD("$HOME/.dwm/tools/volume.sh toggle")},
    {0,                            XF86XK_MonBrightnessDown, spawn,          SHCMD("$HOME/.dwm/tools/brightness.sh down")},
    {0,                            XF86XK_MonBrightnessUp,   spawn,          SHCMD("$HOME/.dwm/tools/brightness.sh up")},
    // rofi
    {MODKEY,                       XK_d,                     spawn,          LAUNCHCMD("apps")},
    {MODKEY|ControlMask,           XK_d,                     spawn,          LAUNCHCMD("powermenu")},
    {MODKEY|ShiftMask,             XK_w,                     spawn,          LAUNCHCMD("wallpaper")},
    // screenshot
    {MODKEY,                       XK_a,                     spawn,          LAUNCHCMD("screenshot", "pure")},
    {MODKEY|ShiftMask,             XK_a,                     spawn,          LAUNCHCMD("screenshot")},
    // common modules
    {MODKEY,                       XK_m,                     spawn,          LAUNCHCMD("modules")},
    {MODKEY|ShiftMask,             XK_m,                     spawn,          LAUNCHCMD("mpd")},
    // layout
    // {MODKEY,                       XK_t,                     setlayout,      {.v = &layouts[0]}},
    // {MODKEY,                       XK_f,                     setlayout,      {.v = &layouts[1]}},
    {MODKEY|ShiftMask,             XK_l,                     layoutmenu,     {0}},
    // focus follows master: focused window holds sole master slot in tile
    {MODKEY,                       XK_z,                     focusmaster,    {0}},
    {MODKEY,                       XK_f,                     maximize,       {0}},
    {MODKEY|ShiftMask,             XK_f,                     fullscreen,     {0}},
    // layout adjust
    {MODKEY|ControlMask,           XK_v,                     incnmaster,     {.i = +1}},
    {MODKEY|ControlMask,           XK_s,                     incnmaster,     {.i = -1}},
    // preset switching (niri-style, forward-only)
    {MODKEY,                       XK_r,                     cyclemfact,     {0}},
    {MODKEY|ShiftMask,             XK_r,                     cyclecfact,     {0}},
    // client manager
    {MODKEY,                       XK_b,                     togglebar,      {0}},
    {MODKEY|ShiftMask,             XK_b,                     toggletabmode,  {0}},
    {MODKEY|ShiftMask,             XK_t,                     toggletitle,    {0}},
    {MODKEY,                       XK_j,                     focusstackvis,  {.i = +1}},
    {MODKEY,                       XK_k,                     focusstackvis,  {.i = -1}},
    {MODKEY|ShiftMask,             XK_j,                     focusstackhid,  {.i = +1}},
    {MODKEY|ShiftMask,             XK_k,                     focusstackhid,  {.i = -1}},
    {MODKEY,                       XK_s,                     show,           {0}},
    {MODKEY|ShiftMask,             XK_h,                     hide,           {0}},
    {MODKEY|ShiftMask,             XK_s,                     showall,        {0}},
    {MODKEY|ShiftMask,             XK_d,                     desktoptoggle,  {0}},
    // systray fold pane: Mod+p toggles
    {MODKEY,                       XK_p,                     togglesystray,  {0}},
    {MODKEY|ControlMask,           XK_space,                 togglefloating, {0}},
    {MODKEY,                       XK_Return,                zoom,           {0}},
    {MODKEY,                       XK_Tab,                   view,           {0}},
    {MODKEY,                       XK_grave,                 switcher,       {0}},
    {MODKEY,                       XK_0,                     view,           {.ui = ~0}},
    {MODKEY|ShiftMask,             XK_0,                     tag,            {.ui = ~0}},
    {MODKEY|ControlMask,           XK_0,                     toggletag,      {.ui = ~0}},
    {MODKEY,                       XK_comma,                 focusmon,       {.i = -1}},
    {MODKEY,                       XK_period,                focusmon,       {.i = +1}},
    {MODKEY|ControlMask,           XK_comma,                 tagmon,         {.i = -1}},
    {MODKEY|ControlMask,           XK_period,                tagmon,         {.i = +1}},
    {MODKEY,                       XK_q,                     killclient,     {0}},
    {MODKEY|ControlMask,           XK_q,                     quit,           {1}}, // hot restart
    {MODKEY|ShiftMask|ControlMask, XK_q,                     quit,           {0}}, // kill dwm
    // gap manager
    {MODKEY|SUPKEY,                XK_u,                     incrgaps,       {.i = +1}},
    {MODKEY|SUPKEY,                XK_i,                     incrigaps,      {.i = +1}},
    {MODKEY|SUPKEY,                XK_o,                     incrogaps,      {.i = +1}},
    {MODKEY|SUPKEY,                XK_6,                     incrihgaps,     {.i = +1}},
    {MODKEY|SUPKEY,                XK_7,                     incrivgaps,     {.i = +1}},
    {MODKEY|SUPKEY,                XK_8,                     incrohgaps,     {.i = +1}},
    {MODKEY|SUPKEY,                XK_9,                     incrovgaps,     {.i = +1}},
    {MODKEY|SUPKEY,                XK_0,                     togglegaps,     {0}},
    {MODKEY|SUPKEY|ShiftMask,      XK_u,                     incrgaps,       {.i = -1}},
    {MODKEY|SUPKEY|ShiftMask,      XK_i,                     incrigaps,      {.i = -1}},
    {MODKEY|SUPKEY|ShiftMask,      XK_o,                     incrogaps,      {.i = -1}},
    {MODKEY|SUPKEY|ShiftMask,      XK_6,                     incrihgaps,     {.i = -1}},
    {MODKEY|SUPKEY|ShiftMask,      XK_7,                     incrivgaps,     {.i = -1}},
    {MODKEY|SUPKEY|ShiftMask,      XK_8,                     incrohgaps,     {.i = -1}},
    {MODKEY|SUPKEY|ShiftMask,      XK_9,                     incrovgaps,     {.i = -1}},
    {MODKEY|SUPKEY|ShiftMask,      XK_0,                     defaultgaps,    {0}},
    TAGKEYS(XK_1, 0)
    TAGKEYS(XK_2, 1)
    TAGKEYS(XK_3, 2)
    TAGKEYS(XK_4, 3)
    TAGKEYS(XK_5, 4)
    TAGKEYS(XK_6, 5)
    TAGKEYS(XK_7, 6)
    TAGKEYS(XK_8, 7)
    TAGKEYS(XK_9, 8)
};

// status click event command
static const char *statuscmd[] = {"/bin/sh", "-c", "$HOME/.dwm/dwm-statuscmd.sh $INDEX $BUTTON", NULL};

// window open/close hook: run via /bin/sh -c with ACTION=open/close and
// WID/CLASS/TITLE/TAGS/MON in the environment; NULL or empty disables it.
static const char *windowhook_cmd = "$HOME/.dwm/dwm-windowhook.sh";

/* click can be ClkHost, ClkTagBar, ClkTagLeft, ClkLtSymbol, ClkStatusText, ClkWinTitle, ClkClientWin, ClkTitleBar, ClkSystray, or ClkRootWin */
static Button buttons[] = {
    /* click          event   mask     button          function argument */
    // hostname
    {  ClkHost,       0,      Button1, spawn,          LAUNCHCMD("apps")},
    {  ClkHost,       0,      Button3, spawn,          LAUNCHCMD("powermenu")},
    // systray fold pane
    {  ClkSystray,    0,      Button1, togglesystray,  {0}},
    {  ClkSystray,    0,      Button4, togglesystray,  {0}},
    {  ClkSystray,    0,      Button5, togglesystray,  {0}},
    // tag
    {  ClkTagBar,     0,      Button1, view,           {0}},
    {  ClkTagBar,     0,      Button3, toggleview,     {0}},
    {  ClkTagBar,     MODKEY, Button1, tag,            {0}},
    {  ClkTagBar,     MODKEY, Button3, toggletag,      {0}},
    // tags pill left segment: click toggles desktop mode on/off
    {  ClkTagLeft,    0,      Button1, desktoptoggle,   {0}},
    // layout
    {  ClkLtSymbol,   0,      Button1, setlayout,      {0}},
    {  ClkLtSymbol,   0,      Button3, layoutmenu,     {0}},
    // task
    {  ClkWinTitle,   0,      Button1, togglewin,      {0}},
    {  ClkWinTitle,   0,      Button2, killclient,     {0}},
    {  ClkWinTitle,   0,      Button3, zoom,           {0}},
    // status
    {  ClkStatusText, 0,      Button1, spawn,          {.v = statuscmd}},
    {  ClkStatusText, 0,      Button2, spawn,          {.v = statuscmd}},
    {  ClkStatusText, 0,      Button3, spawn,          {.v = statuscmd}},
    {  ClkStatusText, 0,      Button4, spawn,          {.v = statuscmd}},
    {  ClkStatusText, 0,      Button5, spawn,          {.v = statuscmd}},
    // window         client
    {  ClkClientWin,  MODKEY, Button1, movemouse,      {0}},
    {  ClkClientWin,  MODKEY, Button2, togglefloating, {0}},
    {  ClkClientWin,  MODKEY, Button3, resizemouse,    {.i = 4}},
    // titlebar       (per-client titlebar, only active when title_show = 1)
    {  ClkTitleBar,   0,      Button1, movemouse,      {0}},
    {  ClkTitleBar,   0,      Button3, togglefloating, {0}},
};

/*--- policy: stack, hide and focus behaviour --------------------------------*/

static const          int policy_show_hidden         = 1;  /* 1 = focusstackhid shows hidden windows permanently; 0                                = preview, re-hide on switch away */
static const          int policy_hide_vacant_tags    = 1;  /* 1 = hide tags with no windows unless selected; 0 = always show all tags */
static const unsigned int policy_attach_top          = 1;  /* new window is attached to the top of the stack */
static const          int policy_follow_moved_client = 1;  /* switch view and focus follow the client moved by tag/tagmon */
static const          int policy_jump_on_activate    = 1;  /* 1 = _NET_ACTIVE_WINDOW (e.g. rofi -show window) jumps to the window's tag/monitor; 0 = only mark it urgent */
