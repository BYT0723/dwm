/* See LICENSE file for copyright and license details.
 *
 * Unit tests for barparse.c: the status block splitter is the only piece of
 * this feature with real branching (control-character ids, portrait 0x7f
 * reset, ^..^ codes, empty blocks), so it is kept free of X dependencies and
 * tested standalone. Build and run with `make test`. */
#include "../barparse.h"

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

/* compare the block list against an expected id/off/end triple list */static void
expect(const char *name, const char *src, int dstlen, int max,
       const BarBlock *want, int nwant, const char *wantdst) {
  char dst[256];
  BarBlock got[32];
  int n, i;

  memset(got, 0, sizeof(got));
  n = bar_blocks(src, dst, dstlen > 0 ? dstlen : (int)sizeof(dst),
                 got, max > 0 ? max : (int)(sizeof(got) / sizeof(got[0])));

  CHECK(n == nwant, "%s: block count %d, want %d", name, n, nwant);
  for (i = 0; i < n && i < nwant; i++)
    CHECK(got[i].id == want[i].id && got[i].off == want[i].off &&
              got[i].end == want[i].end,
          "%s: block %d = {id=%u,off=%d,end=%d}, want {id=%u,off=%d,end=%d}",
          name, i, got[i].id, got[i].off, got[i].end, want[i].id, want[i].off,
          want[i].end);
  if (wantdst)
    CHECK(strcmp(dst, wantdst) == 0, "%s: dst '%s', want '%s'", name, dst,
          wantdst);
}

/* build pills for src with the given id list and compare the result */
static void
pills_case(const char *name, const char *src, const int *ids,
           const char *wantdst, int nwant, const int *wantblock,
           const int *wantgap) {
  char sbuf[256], obuf[256];
  BarBlock blocks[32];
  BarPillCell cells[32];
  int nblocks, n, i;

  nblocks = bar_blocks(src, sbuf, sizeof sbuf, blocks,
                       (int)(sizeof(blocks) / sizeof(blocks[0])));
  n = bar_pills(sbuf, blocks, nblocks, ids, obuf, sizeof obuf, cells,
                (int)(sizeof(cells) / sizeof(cells[0])));

  CHECK(n == nwant, "%s: cell count %d, want %d", name, n, nwant);
  CHECK(strcmp(obuf, wantdst) == 0, "%s: dst '%s', want '%s'", name, obuf,
        wantdst);
  for (i = 0; i < n && i < nwant; i++) {
    CHECK(cells[i].block == wantblock[i], "%s: cell %d block %d, want %d",
          name, i, cells[i].block, wantblock[i]);
    CHECK(cells[i].gap == wantgap[i], "%s: cell %d gap %d, want %d", name, i,
          cells[i].gap, wantgap[i]);
  }
}

static void
pills(void) {
  { /* two pills, each wrapped in cap markers, gap on each last cell */
    const int ids[] = {1, 0, 2, -1};
    const int wb[] = {0, 1}, wg[] = {1, 1};
    pills_case("pills-basic", "\x01""a\x02""b", ids, "^(^a^)^^(^b^)^", 2, wb, wg);
  }
  { /* ids within a pill are drawn in id-list order and share the caps */
    const int ids[] = {2, 1, -1};
    const int wb[] = {1, 0}, wg[] = {0, 1};
    pills_case("pills-order", "\x01""a\x02""b", ids, "^(^b^^a^)^", 2, wb, wg);
  }
  { /* absent ids are skipped; a pill of only absent ids emits nothing */
    const int ids[] = {9, 1, 0, 9, -1};
    const int wb[] = {0}, wg[] = {1};
    pills_case("pills-missing", "\x01""a", ids, "^(^a^)^", 1, wb, wg);
  }
  { /* a trailing pill break still closes the open pill */
    const int ids[] = {1, 0, -1};
    const int wb[] = {0}, wg[] = {1};
    pills_case("pills-trailing", "\x01""a", ids, "^(^a^)^", 1, wb, wg);
  }
  { /* ids are matched by value: a repeated id only exposes its first block */
    const int ids[] = {1, -1};
    const int wb[] = {0}, wg[] = {1};
    pills_case("pills-dup-id", "\x01""a\x01""b", ids, "^(^a^)^", 1, wb, wg);
  }
  { /* too little room for a complete pill emits nothing, never a bare open */
    char sbuf[32], obuf[16];
    BarBlock blocks[4];
    BarPillCell cells[4];
    const int ids[] = {1, -1};
    int nblocks, n;

    nblocks = bar_blocks("\x01""abcdef", sbuf, sizeof sbuf, blocks, 4);
    obuf[0] = 'x';
    n = bar_pills(sbuf, blocks, nblocks, ids, obuf, 10, cells, 4);
    CHECK(n == 0, "pills-tiny-dst: %d cells, want 0", n);
    CHECK(strcmp(obuf, "") == 0, "pills-tiny-dst: dst '%s'", obuf);
  }
  { /* full cell array stops before writing more block text */
    char sbuf[32], obuf[64];
    BarBlock blocks[4];
    BarPillCell cells[4];
    const int ids[] = {1, 0, 2, -1};
    int nblocks, n;

    nblocks = bar_blocks("\x01""a\x02""b", sbuf, sizeof sbuf, blocks, 4);
    n = bar_pills(sbuf, blocks, nblocks, ids, obuf, sizeof obuf, cells, 1);
    CHECK(n == 1, "pills-maxcells: %d cells, want 1", n);
    CHECK(strcmp(obuf, "^(^a^)^") == 0, "pills-maxcells: dst '%s'", obuf);
  }
}

/* row-break splitter: only an empty ^s^ code (s first in code, body empty)
   splits a status2d run into two stacked rows */
static void
rows_case(const char *name, const char *s, int wantfound, int wanttop,
          int wantbot) {
  int top = -1, bot = -1;
  int got = bar_rowsplit(s, &top, &bot);

  CHECK(got == wantfound, "%s: found %d, want %d", name, got, wantfound);
  if (wantfound) {
    CHECK(top == wanttop, "%s: top %d, want %d", name, top, wanttop);
    CHECK(bot == wantbot, "%s: bot %d, want %d", name, bot, wantbot);
  }
}

static void
rows(void) {
  rows_case("rows-basic", "ab^s^cd", 1, 2, 5);
  rows_case("rows-none", "ab^c#fff^cd", 0, 0, 0);
  rows_case("rows-body-s", "^cs^ab", 0, 0, 0);
  rows_case("rows-nonempty", "a^sx^b", 0, 0, 0);
  rows_case("rows-empty-top", "^s^cd", 1, 0, 3);
  rows_case("rows-empty-bot", "ab^s^", 1, 2, 5);
  rows_case("rows-first-only", "a^s^b^s^c", 1, 1, 4);
  rows_case("rows-unterminated", "ab^s", 0, 0, 0);
  rows_case("rows-text-s", "sage^s^x", 1, 4, 7);
  rows_case("rows-after-code", "^b#000^ab^s^cd", 1, 9, 12);
}

/* cell separators: consecutive cells of one pill are split by a zero-width
   ^^ code (drawn and measured as nothing), so the draw pass sees every
   cell boundary; single-cell pills carry none */
static void
separators(void) {
  char sbuf[256], obuf[256];
  BarBlock blocks[32];
  BarPillCell cells[32];
  int nblocks, n;

  {
    const int ids[] = {2, 1, -1};

    nblocks = bar_blocks("\x01""a\x02""b", sbuf, sizeof sbuf, blocks, 32);
    n = bar_pills(sbuf, blocks, nblocks, ids, obuf, sizeof obuf, cells, 32);
    CHECK(n == 2, "seps-cells: %d cells, want 2", n);
    CHECK(strcmp(obuf, "^(^b^^a^)^") == 0, "seps-dst: '%s'", obuf);
    CHECK(cells[0].poff == 3, "seps-poff0: %d, want 3", cells[0].poff);
    CHECK(cells[1].poff == 6, "seps-poff1: %d, want 6", cells[1].poff);
  }

  { /* one pill per cell: no separator, offsets still recorded */
    const int ids[] = {1, 0, 2, -1};

    nblocks = bar_blocks("\x01""a\x02""b", sbuf, sizeof sbuf, blocks, 32);
    n = bar_pills(sbuf, blocks, nblocks, ids, obuf, sizeof obuf, cells, 32);
    CHECK(n == 2, "seps-single: %d cells, want 2", n);
    CHECK(strcmp(obuf, "^(^a^)^^(^b^)^") == 0, "seps-single-dst: '%s'", obuf);
    CHECK(cells[0].poff == 3, "seps-single-poff0: %d", cells[0].poff);
    CHECK(cells[1].poff == 10, "seps-single-poff1: %d", cells[1].poff);
  }
}

/* stacked font derivation: override only the pixel size of a base font
   name, keeping family and fallback order identical to the bar */
static void
pixelsize_case(const char *name, const char *base, unsigned int size,
               int dstlen, const char *want) {
  char dst[128];
  int i;

  for (i = 0; i < 128; i++)
    dst[i] = 'x';
  bar_pixelsize(base, size, dst, dstlen > 0 ? dstlen : (int)sizeof(dst));
  CHECK(strcmp(dst, want) == 0, "%s: got '%s', want '%s'", name, dst, want);
  CHECK((int)strlen(dst) < (dstlen > 0 ? dstlen : 128),
        "%s: not NUL-terminated in bounds", name);
}

static void
fontsizes(void) {
  pixelsize_case("px-replace", "CaskaydiaCove Nerd Font:pixelsize=14:antialias=true", 10, 0,
                 "CaskaydiaCove Nerd Font:pixelsize=10:antialias=true");
  pixelsize_case("px-shrink", "Font:pixelsize=14", 9, 0, "Font:pixelsize=9");
  pixelsize_case("px-append", "Font", 10, 0, "Font:pixelsize=10");
  pixelsize_case("px-trunc", "CaskaydiaCove Nerd Font:pixelsize=14:antialias=true", 10, 20, "CaskaydiaCove Nerd ");
}

/* tab selection-dot reservation: the icon shrink (TabModeIcons) and the
   painter's reserved row must use the same arithmetic, or the dot clips */
static void
dots(void) {
  CHECK(bar_tabdotroom(0) == 0, "dotroom-0: %d", bar_tabdotroom(0));
  CHECK(bar_tabdotroom(2) == 5, "dotroom-2: %d", bar_tabdotroom(2));
  CHECK(bar_tabdotroom(10) == 21, "dotroom-10: %d", bar_tabdotroom(10));

  CHECK(bar_tabiconsize(24, 0) == 24, "tabicon-off: %d", bar_tabiconsize(24, 0));
  CHECK(bar_tabiconsize(24, 2) == 18, "tabicon-2: %d", bar_tabiconsize(24, 2));
  CHECK(bar_tabiconsize(24, 10) == 8, "tabicon-floor: %d", bar_tabiconsize(24, 10));
  CHECK(bar_tabiconsize(40, 10) == 18, "tabicon-10: %d", bar_tabiconsize(40, 10));

  { /* an icon left above the floor plus its dot's room must fit the icon box
       the config comment says the room comes from */
    int dot;
    for (dot = 0; dot <= 12; dot++) {
      int size = bar_tabiconsize(24, dot);
      CHECK(size + bar_tabdotroom(dot) <= 24 || size == 8,
            "tabicon-fit(%d): %d + %d", dot, size, bar_tabdotroom(dot));
    }
  }
}

/* tab row cell layout: n equal-width cells inside avail, gap after each */
static void
cells_case(const char *name, BarCellsMode mode, int want, int n, int avail,
           int gap, int wanttotal, const int *wantw, int maxw) {
  int got[8];
  int total, i;

  for (i = 0; i < 8; i++)
    got[i] = -1;
  total = bar_cells(want, n, avail, gap, mode, got, maxw);

  CHECK(total == wanttotal, "%s: total %d, want %d", name, total, wanttotal);
  for (i = 0; i < n && i < maxw && i < 8; i++)
    CHECK(got[i] == wantw[i], "%s: cell %d width %d, want %d", name, i, got[i],
          wantw[i]);
  for (; i < 8; i++)
    CHECK(got[i] == -1, "%s: cell %d written (%d) past maxw %d", name, i, got[i],
          maxw);
}

static void
cells(void) {
  { /* no cells */
    const int w[] = {0};
    cells_case("cells-none", BarCellsFit, 64, 0, 200, 4, 0, w, 8);
  }
  { /* nominal width fits: keep it, the row is not stretched */
    const int w[] = {64, 64};
    cells_case("cells-fit", BarCellsFit, 64, 2, 200, 4, 136, w, 8);
  }
  { /* exactly fits: same widths either branch takes */
    const int w[] = {64, 64};
    cells_case("cells-exact", BarCellsFit, 64, 2, 136, 4, 136, w, 8);
  }
  { /* does not fit: levelled to fill avail, remainder to the first cells */
    const int w[] = {30, 29, 29};
    cells_case("cells-stretch", BarCellsFit, 64, 3, 100, 4, 100, w, 8);
  }
  { /* less room than the gaps alone */
    const int w[] = {0, 0};
    cells_case("cells-nogap", BarCellsFit, 64, 2, 5, 4, 8, w, 8);
  }
  { /* non-positive nominal width falls back to stretching */
    const int w[] = {46, 46};
    cells_case("cells-zero", BarCellsFit, 0, 2, 100, 4, 100, w, 8);
  }
  { /* one cell */
    const int w[] = {10};
    cells_case("cells-one", BarCellsFit, 10, 1, 100, 4, 14, w, 8);
  }
  { /* maxw clamps the writes, not the total */
    const int w[] = {64, 64};
    cells_case("cells-maxw", BarCellsFit, 64, 3, 400, 4, 204, w, 2);
  }
  { /* fill: levelled even though the nominal width fits */
    const int w[] = {96, 96};
    cells_case("cells-fill", BarCellsFill, 64, 2, 200, 4, 200, w, 8);
  }
  { /* fill ties the total to avail exactly */
    const int w[] = {30, 29, 29};
    cells_case("cells-fill-rem", BarCellsFill, 64, 3, 100, 4, 100, w, 8);
  }
  { /* fixed: kept even when it overflows avail */
    const int w[] = {64, 64, 64};
    cells_case("cells-fixed", BarCellsFixed, 64, 3, 100, 4, 204, w, 8);
  }
  { /* fixed with no nominal width falls back to levelling */
    const int w[] = {30, 29, 29};
    cells_case("cells-fixed-zero", BarCellsFixed, 0, 3, 100, 4, 100, w, 8);
  }
}

/* center zone placement: the monitor middle, kept clear of the side zones */
static void
centerx_case(const char *name, int barw, int stw, int leftw, int rightw,
             int centerw, int want) {
  int got = bar_centerx(barw, stw, leftw, rightw, centerw);

  CHECK(got == want, "%s: x %d, want %d", name, got, want);
}

static void
centers(void) {
  { /* no systray: the window middle is the monitor middle */
    centerx_case("centers-nosystray", 1240, 0, 200, 100, 400, 420);
  }
  { /* a systray narrows the window, not the monitor: half of it comes back */
    centerx_case("centers-systray", 1240, 40, 200, 100, 400, 440);
  }
  { /* only the monitor span barw + stw matters, not how it is split */
    centerx_case("centers-span", 1200, 40, 200, 100, 400, 420);
  }
  { /* an empty middle lands exactly on the monitor middle */
    centerx_case("centers-empty", 1240, 40, 200, 100, 0, 640);
  }
  { /* a wide left zone pushes the middle to its edge */
    centerx_case("centers-clamp-left", 1240, 40, 600, 100, 400, 600);
  }
  { /* a wide right zone pulls the middle back off it */
    centerx_case("centers-clamp-right", 1240, 40, 200, 600, 400, 240);
  }
  { /* a middle as wide as the gap fills it: both clamps land on leftw */
    centerx_case("centers-fill", 1240, 40, 200, 100, 940, 200);
  }
  { /* odd slack truncates: the first of the two middle pixels takes it */
    centerx_case("centers-odd", 1241, 0, 0, 0, 400, 420);
  }
}

int
main(void) {
  { /* plain text: single leading block with id 0 */
    const BarBlock w[] = {{0, 0, 3}};
    expect("plain", "abc", 0, 0, w, 1, "abc");
  }

  { /* control characters delimit blocks and keep their value as id */
    const BarBlock w[] = {{1, 0, 3}, {2, 3, 5}};
    expect("split", "\x01""abc\x02""de", 0, 0, w, 2, "abcde");
  }

  { /* an empty block (control char with no text) is not emitted */
    const BarBlock w[] = {{0x0c, 0, 4}};
    expect("empty", "\x0d\x0c""mail", 0, 0, w, 1, "mail");
  }

  { /* ^..^ status2d codes are ordinary text: they never split a block */
    const BarBlock w[] = {{0, 0, 7}, {1, 7, 8}};
    expect("codes", "^b#000^\x01""x", 0, 0, w, 2, "^b#000^x");
  }

  { /* 0x7f is dropped: both halves stay in one block */
    const BarBlock w[] = {{0, 0, 2}};
    expect("drop-7f", "a\x7f" "b", 0, 0, w, 1, "ab");
  }

  { /* a stale 0x7f neither splits nor resets the block it sits in */
    const BarBlock w[] = {{1, 0, 1}, {2, 1, 2}};
    expect("drop-7f-mid", "\x01""a\x7f\x02""b", 0, 0, w, 2, "ab");
  }

  { /* dst truncation keeps the blocks that fit */
    const BarBlock w[] = {{0, 0, 3}};
    expect("truncate", "abcdef", 4, 0, w, 1, "abc");
  }

  { /* max bounds the recorded blocks */
    const BarBlock w[] = {{1, 0, 1}};
    expect("maxblocks", "\x01""a\x02""b", 0, 1, w, 1, "ab");
  }

  { /* empty input */
    expect("empty-input", "", 0, 0, NULL, 0, "");
  }

  pills();
  cells();
  centers();
  dots();
  rows();
  separators();
  fontsizes();

  printf("%s: %d checks, %d failures\n", failures ? "FAILED" : "ok", checks,
         failures);
  return failures ? 1 : 0;
}
