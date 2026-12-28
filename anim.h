/* See LICENSE file for copyright and license details.
 *
 * Reusable bar animation primitives: fixed-point ease-out timing and value
 * interpolation. Kept free of X dependencies so other pill painters can share
 * them and tests can cover them standalone. */
#ifndef ANIM_H
#define ANIM_H

#include <stdint.h>

#define ANIM_SCALE 256
#define ANIM_FRAME_MS 16

typedef struct {
  uint64_t start;  /* monotonic ms when the transition started */
  unsigned int ms; /* duration in ms; 0 = instant */
  int pct;         /* eased 0..ANIM_SCALE progress */
} Anim;

int anim_ease(uint64_t elapsed, unsigned int ms);
void anim_start(Anim *a, uint64_t now, unsigned int ms);
void anim_stop(Anim *a);
void anim_update(Anim *a, uint64_t now);
int anim_running(const Anim *a);
int anim_mix(int a, int b, int pct);
unsigned long anim_mixbyte(unsigned long a, unsigned long b, int pct);

#endif /* ANIM_H */
