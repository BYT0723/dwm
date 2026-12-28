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
  state();

  printf("%s: %d checks, %d failures\n", failures ? "FAILED" : "ok", checks,
         failures);
  return failures ? 1 : 0;
}
