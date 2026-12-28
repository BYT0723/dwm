/* See LICENSE file for copyright and license details. */
#include "anim.h"

int anim_ease(uint64_t elapsed, unsigned int ms) {
  uint64_t u;

  if (!ms || elapsed >= ms)
    return ANIM_SCALE;
  u = ANIM_SCALE - elapsed * ANIM_SCALE / ms;
  return (int)(ANIM_SCALE - (u * u * u) / (ANIM_SCALE * ANIM_SCALE));
}

void anim_start(Anim *a, uint64_t now, unsigned int ms) {
  if (!ms) {
    anim_stop(a);
    return;
  }
  a->start = now;
  a->ms = ms;
  a->pct = 0;
}

void anim_stop(Anim *a) {
  a->start = 0;
  a->ms = 0;
  a->pct = ANIM_SCALE;
}

void anim_update(Anim *a, uint64_t now) {
  uint64_t elapsed;

  if (!a->ms) {
    a->pct = ANIM_SCALE;
    return;
  }
  elapsed = now > a->start ? now - a->start : 0;
  if (elapsed >= a->ms) {
    anim_stop(a);
    return;
  }
  a->pct = anim_ease(elapsed, a->ms);
}

int anim_running(const Anim *a) {
  return a->ms != 0;
}

int anim_mix(int a, int b, int pct) {
  if (pct <= 0)
    return a;
  if (pct >= ANIM_SCALE)
    return b;
  return (int)(a + (int64_t)(b - a) * pct / ANIM_SCALE);
}

unsigned long anim_mixbyte(unsigned long a, unsigned long b, int pct) {
  if (pct <= 0)
    return a & 0xff;
  if (pct >= ANIM_SCALE)
    return b & 0xff;
  return (((a & 0xff) * (ANIM_SCALE - pct) + (b & 0xff) * pct) / ANIM_SCALE);
}
