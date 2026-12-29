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

void pillw_snap(PillW *p, int w, int gap) {
  anim_stop(&p->a);
  p->from = p->to = p->cur = w;
  p->gap_from = p->gap_to = p->gap_cur = gap;
}

void pillw_set(PillW *p, int w, int gap, uint64_t now, unsigned int ms,
               int snapdelta) {
  int d;

  if (!ms) {
    pillw_snap(p, w, gap);
    return;
  }
  if (w == p->to && gap == p->gap_to)
    return;
  d = w > p->to ? w - p->to : p->to - w;
  if ((w == p->cur && gap == p->gap_cur) ||
      (snapdelta > 0 && gap == p->gap_to && d <= snapdelta)) {
    pillw_snap(p, w, gap);
    return;
  }
  p->from = p->cur;
  p->to = w;
  p->gap_from = p->gap_cur;
  p->gap_to = gap;
  anim_start(&p->a, now, ms);
}

void pillw_update(PillW *p, uint64_t now) {
  if (!anim_running(&p->a)) {
    p->cur = p->to;
    p->gap_cur = p->gap_to;
    return;
  }
  anim_update(&p->a, now);
  p->cur = anim_mix(p->from, p->to, p->a.pct);
  p->gap_cur = anim_mix(p->gap_from, p->gap_to, p->a.pct);
  if (!anim_running(&p->a)) {
    p->cur = p->to;
    p->gap_cur = p->gap_to;
  }
}

int pillw_running(const PillW *p) {
  return anim_running(&p->a);
}

unsigned long anim_mixbyte(unsigned long a, unsigned long b, int pct) {
  if (pct <= 0)
    return a & 0xff;
  if (pct >= ANIM_SCALE)
    return b & 0xff;
  return (((a & 0xff) * (ANIM_SCALE - pct) + (b & 0xff) * pct) / ANIM_SCALE);
}
