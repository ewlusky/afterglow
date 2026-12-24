/* synth_table_in.h - what synth_table.c and synth_follow.c share. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#ifndef SYNTH_TABLE_IN_H
#define SYNTH_TABLE_IN_H
#include "include/synth_table.h"
#include "synth_int.h"
#include "synth_math.h"
#include <stdlib.h>

#define TOP 1024                /* overtones that a form can have */
#define LARGE 8192              /* the longest turn that is taken to pieces, and laid out */

/* what one works on while a table is made; never on a stack */
typedef struct {
  double sine[LARGE + LARGE / 4], re[LARGE], im[LARGE];
  double *a, *b;                /* form j has a[j * (TOP + 1) + k] of overtone k's cosine, and b of its sine */
} desk;
desk *synth_desk(int forms);
void synth_desk_free(desk *d);
void synth_fft(desk *d, int n);
double synth_exact_sine(double turns);
synth_table *synth_table_from(desk *d, int forms, int *what);
/* a sound's turns, one after another (synth_follow.c). x: numbers all of them */
synth_table *synth_table_follow(const float *x, int64_t n, double rate, int *what);
#endif
