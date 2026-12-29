/* See LICENSE file for copyright and license details.
 *
 * Unit tests for anim.c: reusable easing, interpolation and transition state.
 * The module is X-free on purpose, so the timing behavior can be tested
 * standalone with `make test`. */
#include "../anim.h"

#include <stdio.h>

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

static void ease(void) {
  int i, p, prev = -1;

  CHECK(anim_ease(0, 140) == 0, "ease start: got %d", anim_ease(0, 140));
  CHECK(anim_ease(70, 140) == 224, "ease midpoint: got %d",
        anim_ease(70, 140));
  CHECK(anim_ease(140, 140) == ANIM_SCALE, "ease end: got %d",
        anim_ease(140, 140));
  CHECK(anim_ease(500, 140) == ANIM_SCALE, "ease past end: got %d",
        anim_ease(500, 140));
  CHECK(anim_ease(500, 0) == ANIM_SCALE, "ease instant: got %d",
        anim_ease(500, 0));
  CHECK(anim_ease(35, 140) > ANIM_SCALE / 2, "ease should start fast: got %d",
        anim_ease(35, 140));

  for (i = 0; i <= 140; i++) {
    p = anim_ease((uint64_t)i, 140);
    CHECK(p >= 0 && p <= ANIM_SCALE, "ease range at %d: got %d", i, p);
    CHECK(p >= prev, "ease monotonic at %d: %d < %d", i, p, prev);
    prev = p;
  }
}

static void mix(void) {
  CHECK(anim_mix(10, 20, 0) == 10, "mix start: got %d",
        anim_mix(10, 20, 0));
  CHECK(anim_mix(10, 20, 128) == 15, "mix midpoint: got %d",
        anim_mix(10, 20, 128));
  CHECK(anim_mix(10, 20, 256) == 20, "mix end: got %d",
        anim_mix(10, 20, 256));
  CHECK(anim_mix(20, 10, 128) == 15, "mix reverse: got %d",
        anim_mix(20, 10, 128));
  CHECK(anim_mix(10, 20, -5) == 10, "mix clamps low: got %d",
        anim_mix(10, 20, -5));
  CHECK(anim_mix(10, 20, 300) == 20, "mix clamps high: got %d",
        anim_mix(10, 20, 300));

  CHECK(anim_mixbyte(0x10, 0x30, 128) == 0x20, "mixbyte midpoint: got %lu",
        anim_mixbyte(0x10, 0x30, 128));
  CHECK(anim_mixbyte(0x1ff, 0x123, 0) == 0xff, "mixbyte masks start: got %lu",
        anim_mixbyte(0x1ff, 0x123, 0));
  CHECK(anim_mixbyte(0x1ff, 0x123, 256) == 0x23,
        "mixbyte masks end: got %lu", anim_mixbyte(0x1ff, 0x123, 256));
}

static void pillw(void) {
  PillW p;

  pillw_snap(&p, 40, 6);
  CHECK(!pillw_running(&p), "snapped width idle");
  CHECK(p.cur == 40 && p.gap_cur == 6, "snap values: %d %d", p.cur,
        p.gap_cur);

  pillw_set(&p, 80, 0, 1000, 100, 0);
  CHECK(pillw_running(&p), "target change starts animation");
  pillw_update(&p, 1050);
  CHECK(p.cur > 40 && p.cur < 80, "mid width: %d", p.cur);
  CHECK(p.gap_cur > 0 && p.gap_cur < 6, "mid gap: %d", p.gap_cur);

  {
    int before = p.cur;
    pillw_set(&p, 80, 0, 1050, 100, 0);
    CHECK(p.cur == before, "same target keeps current frame: %d", p.cur);
    CHECK(pillw_running(&p), "same target keeps running");
  }
  pillw_set(&p, 80, 0, 1050, 0, 0);
  CHECK(!pillw_running(&p) && p.cur == 80 && p.gap_cur == 0,
        "same target zero duration snaps: %d %d", p.cur, p.gap_cur);

  pillw_snap(&p, 40, 6);
  pillw_set(&p, 80, 0, 1000, 100, 0);
  pillw_update(&p, 1050);
  pillw_set(&p, 10, 6, 1050, 100, 0);
  {
    int before = p.cur;
    CHECK(before > 40 && before < 80, "retarget starts at current: %d", before);
    pillw_update(&p, 1050);
    CHECK(p.cur == before, "retarget frame starts from current: %d", p.cur);
  }
  pillw_update(&p, 1100);
  CHECK(p.cur > 10 && p.cur < 80, "retarget midpoint: %d", p.cur);
  CHECK(pillw_running(&p), "retarget midpoint running");
  pillw_update(&p, 1150);
  CHECK(!pillw_running(&p), "retarget finished");
  CHECK(p.cur == 10 && p.gap_cur == 6, "retarget exact: %d %d", p.cur,
        p.gap_cur);

  pillw_set(&p, 50, 0, 2000, 0, 0);
  CHECK(!pillw_running(&p) && p.cur == 50 && p.gap_cur == 0,
        "zero duration snaps: %d %d", p.cur, p.gap_cur);

  /* a new segment appears from zero and departs back to zero */
  pillw_snap(&p, 0, 0);
  pillw_set(&p, 40, 6, 3000, 100, 0);
  pillw_update(&p, 3050);
  CHECK(p.cur > 0 && p.cur < 40, "appearing width: %d", p.cur);
  CHECK(p.gap_cur > 0 && p.gap_cur < 6, "appearing gap: %d", p.gap_cur);
  pillw_update(&p, 3200);
  CHECK(p.cur == 40 && p.gap_cur == 6, "appeared exact: %d %d", p.cur,
        p.gap_cur);
  pillw_set(&p, 0, 0, 3300, 100, 0);
  pillw_update(&p, 3350);
  CHECK(p.cur > 0 && p.cur < 40, "departing width: %d", p.cur);
  CHECK(p.gap_cur > 0 && p.gap_cur < 6, "departing gap: %d", p.gap_cur);
  pillw_update(&p, 3500);
  CHECK(!pillw_running(&p) && p.cur == 0 && p.gap_cur == 0,
        "departed exact: %d %d", p.cur, p.gap_cur);

  /* a target within the snap threshold jumps instead of animating */
  pillw_snap(&p, 100, 0);
  pillw_set(&p, 103, 0, 4000, 100, 4);
  CHECK(!pillw_running(&p) && p.cur == 103 && p.gap_cur == 0,
        "near width delta snaps: %d %d", p.cur, p.gap_cur);

  /* a gap change never takes the snap shortcut */
  pillw_set(&p, 102, 6, 4000, 100, 4);
  CHECK(pillw_running(&p), "gap change still animates");

  /* a delta over the threshold still animates */
  pillw_snap(&p, 100, 0);
  pillw_set(&p, 110, 0, 5000, 100, 4);
  CHECK(pillw_running(&p) && p.cur == 100, "large delta animates: %d",
        p.cur);

  /* zero threshold disables the snap shortcut */
  pillw_snap(&p, 100, 0);
  pillw_set(&p, 101, 0, 6000, 100, 0);
  CHECK(pillw_running(&p), "zero threshold animates");
}

static void state(void) {
  Anim a;

  anim_start(&a, 1000, 100);
  CHECK(anim_running(&a), "started animation should run");
  anim_update(&a, 1000);
  CHECK(a.pct == 0, "start pct: got %d", a.pct);
  anim_update(&a, 1050);
  CHECK(anim_running(&a), "midpoint should still run");
  CHECK(a.pct > 0 && a.pct < ANIM_SCALE, "midpoint pct: got %d", a.pct);
  anim_update(&a, 1099);
  CHECK(anim_running(&a), "last ms should still run");
  anim_update(&a, 1100);
  CHECK(!anim_running(&a), "finished animation should stop");
  CHECK(a.pct == ANIM_SCALE, "finished pct: got %d", a.pct);
  anim_update(&a, 1200);
  CHECK(a.pct == ANIM_SCALE, "idle pct: got %d", a.pct);

  anim_start(&a, 2000, 0);
  CHECK(!anim_running(&a), "zero duration should be instant");
  CHECK(a.pct == ANIM_SCALE, "zero duration pct: got %d", a.pct);

  anim_start(&a, 3000, 100);
  anim_stop(&a);
  CHECK(!anim_running(&a), "stopped animation should not run");
  CHECK(a.pct == ANIM_SCALE, "stopped pct: got %d", a.pct);
}

int main(void) {
  ease();
  mix();
  pillw();
  state();

  printf("%s: %d checks, %d failures\n", failures ? "FAILED" : "ok", checks,
         failures);
  return failures ? 1 : 0;
}
