/* test_list.c - does list.h make a bad list safe, and find the handles where they lie? Run by test_kit.py. It prints what is wrong.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky). */
#include <stdio.h>
#include <string.h>
#include "list.h"

static int fails;
#define WANT(what) do { if (!(what)) { fails++; printf("list.h: not so: %s (line %d)\n", #what, __LINE__); } } while (0)
#define NEAR(a, b) (fabsf((float)(a) - (float)(b)) < 0.01f)

static agm_draw draws[64]; static float xy[2 * 64];
static const float rows[3] = { 0.5f, 100, 1 }, lo[3] = { 0, 20, 0 }, hi[3] = { 1, 2000, 3 };
static agm_list fresh(void) { agm_list l = { sizeof l, 64, 0, draws, 64, 0, xy }; memset(draws, 0, sizeof draws); return l; }
static void a_face(void *keep, const agm_look *now, agm_list *to) {                      /* a handle that follows its finger across */
  int *frames = keep; const agm_finger *f = agm_held(now, 2); ++*frames;
  agm_handle(to, 2, 100 + 800 * now->row[0], 100, 80, 80, 0, -1);
  if (f) agm_set(to, 0, f->was[0] + (f->x - f->x0) / 800);
}
static int kept(const agm_list *l) { int n = 0; for (int i = 0; i < l->count; i++) n += l->draw[i].what != 0; return n; }

int main(void) {
  float view[AGM_VIEW] = { 0 }; agm_finger finger[2] = { { 7, 500, 300, 480, 300, { 0.5f, 0 } } };
  agm_look now = { sizeof now, 0, 1, 1 / 60.f, 640, 3, rows, view, 1, finger, 1, 120, 0 }; agm_seen seen;     /* one finger, on handle 7 */

  { /* a good list stays as it is */
    agm_list l = fresh(); int f;
    agm_picture(&l, 1, 10, 10, 100, 100, 1);
    f = l.corners; agm_corner(&l, 0, 0); agm_corner(&l, 100, 0); agm_corner(&l, 50, 80); agm_shape(&l, f, 0xff0000ff);
    agm_line(&l, f, 3, 0xffffffff); agm_move(&l, 200, 200, 30); agm_window(&l, f); agm_words(&l, 0, 0, 0, 100, 30, 20, 0xffffffff, AGM_CENTER);
    agm_back(&l); agm_back(&l); agm_value(&l, 1, 0, 0, 100, 30, 20, 0xffffffff, 0);
    agm_clean(&l, &now, 2, 1, lo, hi, &seen);
    WANT(kept(&l) == 9 && seen.dropped == 0 && seen.full == 0 && seen.hands == 0 && seen.sets == 0);
  }
  { /* each bad entry goes, and only it */
    agm_list l = fresh(); int f; agm_draw *d;
    agm_picture(&l, 2, 0, 0, 10, 10, 1);                      /* no such picture */
    agm_picture(&l, 0, 0, 0, 10, 10, 1)->x = NAN;             /* no number */
    agm_picture(&l, 0, 0, 0, 10, 10, 1)->w = 1e9f;            /* far too large */
    agm_put(&l, 99);                                          /* nothing the app knows */
    f = l.corners; agm_corner(&l, 0, 0); agm_corner(&l, 1, 1); agm_shape(&l, f, 1);                 /* two corners are no shape */
    d = agm_shape(&l, f, 1); d->i = 60; d->j = 10;            /* corners past the end */
    d = agm_shape(&l, f, 1); d->i = -1; d->j = 3;
    f = l.corners; agm_corner(&l, 0, 0); agm_corner(&l, 1, INFINITY); agm_corner(&l, 2, 2); agm_shape(&l, f, 1);   /* a corner that is no place */
    agm_words(&l, 1, 0, 0, 10, 10, 20, 1, 0);                 /* no such words */
    agm_value(&l, 3, 0, 0, 10, 10, 20, 1, 0);                 /* no such row */
    agm_back(&l);                                             /* nothing open */
    agm_handle(&l, 64, 0, 0, 80, 80, 0, -1);                  /* no such number */
    agm_handle(&l, 1, 0, 0, 80, 80, 5, -1);                   /* no such row */
    agm_set(&l, 0, 0.7f);                                     /* nobody holds a handle of row 0 */
    agm_picture(&l, 0, 0, 0, 10, 10, 1);                      /* this one is good */
    agm_picture(&l, 0, 0, 0, 10, 10, 0);                      /* nothing to see: gone without a fault */
    agm_clean(&l, &now, 2, 1, lo, hi, &seen);
    WANT(kept(&l) == 1 && l.draw[14].what == AGM_PICTURE);
    WANT(seen.dropped == 14 && seen.why == AGM_WHY_PICTURE && seen.hands == 0 && seen.sets == 0);
  }
  { /* ovals: the part (from an angle, so far on) is made the same for both painters; one of no size or no part is gone without a fault */
    agm_list l = fresh(); agm_draw *d;
    const float ask[7][2] = { { 0, 360 }, { -90, 180 }, { 30, 1000 }, { 400, 50 }, { 90, -90 }, { -720, 20 }, { 10, -400 } };
    const float get[7][2] = { { 0, 360 }, { 270, 450 }, { 30, 390 }, { 40, 90 }, { 0, 90 }, { 0, 20 }, { 330, 690 } };
    for (int i = 0; i < 7; i++) agm_arc(&l, 100, 100, 40, 20, 0, ask[i][0], ask[i][1], 0xff0000ff);
    d = agm_oval(&l, 500, 300, 50, 50, 1); d->a = 900; d->flags = AGM_RUN | AGM_ROUND | AGM_ADD;   /* 7: a ring, far too thick */
    agm_oval(&l, 0, 0, 0, 10, 1);                              /* 8: no width */
    agm_oval(&l, 0, 0, 10, 10, 1)->a = -1;                     /* 9: a line of less than nothing */
    agm_arc(&l, 0, 0, 10, 10, 4, 45, 0, 1);                    /* 10: a part of nothing, as a ring that shows how much is at 0 */
    agm_put(&l, AGM_OVAL)->w = 10;                             /* 11: made by hand with nothing set */
    agm_oval(&l, 0, 0, 10, 10, 1)->p[0] = NAN;                 /* 12: no number: a fault */
    agm_clean(&l, &now, 0, 0, lo, hi, &seen);
    WANT(kept(&l) == 8 && seen.dropped == 1 && seen.why == AGM_WHY_NUMBER);
    for (int i = 0; i < 7; i++) WANT(l.draw[i].what == AGM_OVAL && NEAR(l.draw[i].p[0], get[i][0]) && NEAR(l.draw[i].p[1], get[i][1]));
    WANT(NEAR(l.draw[0].x, 60) && NEAR(l.draw[0].y, 80) && NEAR(l.draw[0].w, 80) && NEAR(l.draw[0].h, 40) && l.draw[0].a == 0);
    WANT(NEAR(l.draw[7].a, 200) && l.draw[7].flags == (AGM_RUN | AGM_ROUND | AGM_ADD) && NEAR(l.draw[7].p[0], 0) && NEAR(l.draw[7].p[1], 360));
    l = fresh(); agm_arc(&l, 0, 0, 10, 10, 0, -1e-7f, 90, 1); agm_clean(&l, &now, 0, 0, lo, hi, &seen);
    WANT(l.draw[0].p[0] >= 0 && l.draw[0].p[0] < 360 && l.draw[0].p[1] > l.draw[0].p[0]);
  }
  { /* a number in a unit the app knows; many strokes as one line; an edge round letters stays as it was asked */
    agm_list l = fresh(); agm_draw *d; int f;
    agm_number(&l, 3, AGM_AS_S, 10, 10, 0, 0, 20, 0xffffffff, AGM_CENTER | AGM_EDGE)->color2 = 0x000000ff;   /* 0: at a point */
    agm_number(&l, -6, AGM_AS_GAIN, 10, 10, 100, 30, 20, 1, 0);                             /* 1: the last unit there is */
    agm_number(&l, 1, AGM_AS_GAIN + 1, 10, 10, 100, 30, 20, 1, 0);                          /* 2: no such unit */
    agm_number(&l, 1, -1, 10, 10, 100, 30, 20, 1, 0);                                       /* 3: nor this */
    agm_number(&l, NAN, AGM_AS_DB, 10, 10, 100, 30, 20, 1, 0);                              /* 4: no number */
    f = l.corners; for (int i = 0; i < 5; i++) agm_corner(&l, (float)i, (float)(i * i));
    d = agm_line(&l, f, 2, 1); d->flags = AGM_PAIRS | AGM_SMOOTH | AGM_CLOSED | AGM_ROUND;  /* 5: five corners are two strokes */
    d = agm_line(&l, f, 2, 1); d->j = 2; d->flags = AGM_PAIRS;                              /* 6: one stroke */
    d = agm_line(&l, f, 2, 1); d->j = 3;                                                    /* 7: no pairs: three corners stay three */
    agm_clean(&l, &now, 0, 0, lo, hi, &seen);
    WANT(kept(&l) == 5 && seen.dropped == 3 && seen.why == AGM_WHY_UNIT);
    WANT(l.draw[0].what == AGM_NUMBER && l.draw[0].id == AGM_AS_S && NEAR(l.draw[0].p[0], 3) && l.draw[0].flags == (AGM_CENTER | AGM_EDGE) && l.draw[0].color2 == 0x000000ff && l.draw[0].w == 0);
    WANT(l.draw[1].what == AGM_NUMBER && l.draw[2].what == 0 && l.draw[3].what == 0 && l.draw[4].what == 0);
    WANT(l.draw[5].j == 4 && l.draw[5].flags == (AGM_PAIRS | AGM_ROUND) && l.draw[6].j == 2 && l.draw[7].j == 3);
  }
  { /* what is opened badly takes its AGM_BACK with it, and the rest keeps its own */
    agm_list l = fresh(); int f = l.corners; agm_corner(&l, 0, 0); agm_corner(&l, 1, 1);
    agm_move(&l, 0, 0, 0);                                    /* 0 good */
    agm_window(&l, f);                                        /* 1 bad: two corners */
    agm_picture(&l, 0, 0, 0, 10, 10, 1);                      /* 2 */
    agm_back(&l);                                             /* 3 goes with 1 */
    agm_back(&l);                                             /* 4 stays with 0 */
    agm_clean(&l, &now, 1, 0, lo, hi, &seen);
    WANT(l.draw[0].what == AGM_MOVE && l.draw[1].what == 0 && l.draw[2].what == AGM_PICTURE && l.draw[3].what == 0 && l.draw[4].what == AGM_BACK && seen.dropped == 1);
    l = fresh();
    for (int i = 0; i < AGM_DEEP + 3; i++) agm_move(&l, 1, 0, 0);
    for (int i = 0; i < AGM_DEEP + 3; i++) agm_back(&l);
    agm_clean(&l, &now, 1, 0, lo, hi, &seen);
    WANT(kept(&l) == 2 * AGM_DEEP && seen.dropped == 3 && seen.why == AGM_WHY_DEEP);
  }
  { /* a list that was too long */
    agm_list l = fresh();
    for (int i = 0; i < 70; i++) agm_picture(&l, 0, (float)i, 0, 10, 10, 1);
    for (int i = 0; i < 70; i++) agm_corner(&l, (float)i, 0);
    WANT(l.count == 70 && l.corners == 70);
    agm_clean(&l, &now, 1, 0, lo, hi, &seen);
    WANT(l.count == 64 && l.corners == 64 && seen.full == 12 && kept(&l) == 64);
  }
  { /* handles: where they lie when the sheet is moved, turned and grown; small ones made 60 by 60; the later of a number counts */
    agm_list l = fresh();
    agm_handle(&l, 3, 100, 100, 20, 20, 0, -1);                                            /* small: 60 by 60 round (110, 110) */
    agm_move(&l, 500, 300, 90); agm_handle(&l, 7, 10, -40, 100, 80, 0, 1); agm_back(&l);   /* a quarter turn clockwise: (x, y) goes to (500 - y, 300 + x) */
    agm_move(&l, 0, 0, 0)->w = 2; agm_handle(&l, 9, 100, 0, 50, 70, 2, -1)->flags = AGM_STEPS; agm_back(&l);
    agm_handle(&l, 3, 800, 500, 90, 90, 1, -1);                                            /* number 3 again */
    agm_set(&l, 0, 2.5f); agm_set(&l, 1, 5); agm_set(&l, 2, 1); agm_set(&l, 0, 0.25f);
    agm_clean(&l, &now, 0, 0, lo, hi, &seen);
    WANT(seen.hands == 3 && seen.dropped == 1 && seen.why == AGM_WHY_SET);
    WANT(seen.hand[0].id == 7 && NEAR(seen.hand[0].x, 460) && NEAR(seen.hand[0].y, 310) && NEAR(seen.hand[0].w, 80) && NEAR(seen.hand[0].h, 100) && seen.hand[0].row[1] == 1);
    WANT(seen.hand[1].id == 9 && NEAR(seen.hand[1].x, 200) && NEAR(seen.hand[1].w, 100) && NEAR(seen.hand[1].h, 70) && seen.hand[1].steps == 1);
    WANT(seen.hand[2].id == 3 && NEAR(seen.hand[2].x, 800) && seen.hand[2].row[0] == 1);
    WANT(seen.sets == 2 && seen.set[0].row == 0 && NEAR(seen.set[0].v, 0.25f) && seen.set[1].row == 1 && NEAR(seen.set[1].v, 20));   /* a finger holds 7: rows 0 and 1, within their ends */
    WANT(agm_under(&seen, 500, 350) == 0 && agm_under(&seen, 850, 550) == 2 && agm_under(&seen, 5, 5) == -1);
    l = fresh(); agm_handle(&l, 3, 100, 100, 20, 20, 0, -1); agm_clean(&l, &now, 0, 0, lo, hi, &seen);
    WANT(seen.hands == 1 && NEAR(seen.hand[0].x, 80) && NEAR(seen.hand[0].y, 80) && NEAR(seen.hand[0].w, 60) && NEAR(seen.hand[0].h, 60));
  }
  { /* fingers: one takes a handle, drags it, and only then may the face turn its rows; a tap steps, two taps bring a row home */
    agm_stage st; agm_stage_start(&st); agm_list l = fresh(); agm_did did;
    agm_handle(&l, 5, 100, 100, 100, 100, 0, 1); agm_handle(&l, 6, 400, 100, 100, 100, 2, -1)->flags = AGM_STEPS;
    agm_look look = { sizeof look, 0, 0, 0, 640, 3, rows, view, 0, 0, 0, 120, 0 };
    agm_clean(&l, &look, 0, 0, lo, hi, &st.seen);
    WANT(!agm_down(&st, 1, 5, 5, 0, rows) && st.fingers == 0);                              /* on nothing */
    WANT(agm_down(&st, 1, 150, 150, 1.0, rows) && st.fingers == 1 && st.finger[0].handle == 5 && NEAR(st.finger[0].was[0], 0.5f) && NEAR(st.finger[0].was[1], 100));
    WANT(!agm_down(&st, 2, 160, 160, 1.0, rows));                                           /* held already */
    WANT(agm_down(&st, 2, 450, 150, 1.0, rows) && st.fingers == 2);
    agm_moved(&st, 1, 250, 150); WANT(NEAR(st.finger[0].x, 250) && NEAR(st.finger[0].x0, 150) && NEAR(st.far[0], 100));
    did = agm_up(&st, 2, 1.1, 0); WANT(did.did == AGM_DID_STEP && did.row[0] == 2 && st.fingers == 1 && st.finger[0].handle == 5);
    did = agm_up(&st, 1, 2.0, 0); WANT(did.did == AGM_DID_NOTHING && st.fingers == 0);      /* a drag is no tap */
    WANT(agm_down(&st, 3, 150, 150, 3.0, rows)); did = agm_up(&st, 3, 3.1, 0); WANT(did.did == AGM_DID_NOTHING && st.tapped == 5);
    WANT(agm_down(&st, 3, 150, 150, 3.3, rows)); did = agm_up(&st, 3, 3.4, 0); WANT(did.did == AGM_DID_HOME && did.rows == 2 && did.row[0] == 0 && did.row[1] == 1);
    WANT(agm_down(&st, 3, 150, 150, 5.0, rows)); did = agm_up(&st, 3, 5.1, 1); WANT(did.did == AGM_DID_NOTHING && st.tapped == -1);   /* taken away: no tap */
    did = agm_up(&st, 9, 6, 0); WANT(did.did == AGM_DID_NOTHING);                            /* a finger it never had */
    WANT(NEAR(agm_stepped(0, 0, 3), 1) && NEAR(agm_stepped(3, 0, 3), 0) && NEAR(agm_stepped(1, 0, 1), 0));
  }
  { /* a whole frame: the face is asked, its list made safe, and what it turns comes out only while a finger holds the handle */
    agm_stage st; agm_stage_start(&st); agm_list l = fresh(); int frames = 0; const agm_face face = { sizeof face, sizeof frames, a_face };
    agm_look look = { sizeof look, 0, 0, 0, 640, 3, rows, view, 0, 0, 0, 120, 0 };
    l.count = 40; agm_frame(&st, &face, &frames, &look, &l, 0, 0, lo, hi);
    WANT(frames == 1 && l.count == 1 && st.seen.hands == 1 && st.seen.sets == 0 && NEAR(st.seen.hand[0].x, 500));
    WANT(agm_down(&st, 1, 540, 140, 1, rows)); agm_moved(&st, 1, 740, 140);
    agm_frame(&st, &face, &frames, &look, &l, 0, 0, lo, hi);
    WANT(frames == 2 && look.fingers == 1 && st.seen.sets == 1 && st.seen.set[0].row == 0 && NEAR(st.seen.set[0].v, 0.75f));
    agm_moved(&st, 1, 5000, 140); agm_frame(&st, &face, &frames, &look, &l, 0, 0, lo, hi); WANT(NEAR(st.seen.set[0].v, 1));   /* never past the row's end */
    agm_up(&st, 1, 2, 0); agm_frame(&st, &face, &frames, &look, &l, 0, 0, lo, hi); WANT(st.seen.sets == 0 && st.seen.dropped == 0);
  }
  if (!fails) printf("OK: list.h makes a bad list safe, finds the handles and follows the fingers\n");
  return fails != 0;
}
