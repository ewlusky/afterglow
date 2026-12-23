/* synth_many.h - unison: one wave as two to eight copies of itself, each a little out of tune and in a place of its own from
 * left to right. SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * What was decided, and why:
 *
 * WHERE THEY LIE. "Spread" is where the outermost lie, in cents from the note, and the mean of all is the note itself. Copies
 * at equal distances meet again: every 1 / distance seconds all of them are in phase, and the sound pumps at that pace. So
 * the distances are all different, chosen so that after they have parted no moment brings them together again (worked out by
 * trial: for eight copies the worst moment is 6 dB under all in phase, the well-known seven of 1996 have one at 1 dB). Three
 * and four cannot help it much, two not at all: those beat, and are chosen for it.
 *
 * WHERE THEY STAND. Each side of the room gets the same power and, from four copies on, the same mean pitch: a side that is
 * flat against the other is what makes a wide sound seasick. "Left to right" pulls all of it to the middle.
 *
 * HOW LOUD. As loud as one, on the mean: 1 / sqrt(copies), and no copy is weaker than another.
 *
 * HOW THEY BEGIN. All in phase, a note would begin with a bang and a sweep. By chance, one note in ten begins hollow (copies
 * against each other are nothing), and with a small spread it stays so for a second; the best of eight throws of the dice is
 * still 10 dB too thin now and then. So there are sixteen beginnings for every number of copies, worked out by trial so that
 * the first three overtones have their mean height on both sides, wherever "Left to right" stands (from six copies on within
 * 1.5 dB). A note takes one of them by chance, mirrored or not, and turns it as a whole by chance: neither changes a height,
 * and no two notes in a row go the same way. */
#ifndef SYNTH_MANY_H
#define SYNTH_MANY_H
#include "synth_math.h"

#define COPIES 8                /* the most there are (osc1.unison ends here) */

/* so far from the note (1: Spread), the ones nearest to it first; and so far to the right (1: all the way) */
static const float MANY_OFF[COPIES + 1][COPIES] = { { 0 }, { 0 },
  { -1, 1 },
  { -0.054f, -0.946f, 1 },
  { 0.216f, -0.255f, -0.961f, 1 },
  { 0.044f, 0.365f, -0.423f, -0.986f, 1 },
  { 0.118f, -0.275f, -0.522f, 0.68f, 0.999f, -1 },
  { 0.063f, -0.155f, 0.265f, 0.591f, -0.736f, 0.972f, -1 },
  { -0.115f, 0.13f, -0.291f, 0.35f, 0.625f, -0.631f, 0.932f, -1 } };
static const float MANY_PAN[COPIES + 1][COPIES] = { { 0 }, { 0 },
  { -1, 1 },
  { 0, -1, 1 },
  { -1, 1, -0.24f, 0.24f },
  { -0.99f, 1, -0.523f, 0.532f, -0.018f },
  { 0.579f, 0.969f, 0.206f, -0.185f, -0.569f, -1 },
  { -0.989f, 0, 1, -0.699f, 0.684f, 0.364f, -0.36f },
  { -1, 0.999f, -0.081f, -0.75f, 0.412f, -0.449f, 0.167f, 0.702f } };

/* where the copies begin, in 256ths of a turn */
#define MANY_WAYS 16
static const unsigned char MANY_AT[COPIES + 1][MANY_WAYS][COPIES] = { { { 0 } }, { { 0 } },
  { { 0, 28 }, { 0, 228 }, { 0, 28 }, { 0, 228 }, { 0, 28 }, { 0, 228 }, { 0, 28 }, { 0, 228 }, { 0, 28 }, { 0, 228 },
    { 0, 28 }, { 0, 228 }, { 0, 28 }, { 0, 228 }, { 0, 28 }, { 0, 228 } },
  { { 0, 82, 82 }, { 0, 81, 234 }, { 0, 234, 81 }, { 0, 240, 171 }, { 0, 82, 82 }, { 0, 81, 234 }, { 0, 234, 81 },
    { 0, 240, 171 }, { 0, 82, 82 }, { 0, 81, 234 }, { 0, 234, 81 }, { 0, 240, 171 }, { 0, 82, 82 }, { 0, 81, 234 },
    { 0, 234, 81 }, { 0, 240, 171 } },
  { { 0, 195, 27, 173 }, { 0, 248, 222, 148 }, { 0, 8, 156, 230 }, { 0, 143, 233, 166 }, { 0, 15, 180, 34 },
    { 0, 241, 19, 165 }, { 0, 61, 84, 233 }, { 0, 143, 165, 233 }, { 0, 195, 27, 173 }, { 0, 248, 222, 148 },
    { 0, 8, 156, 230 }, { 0, 143, 233, 166 }, { 0, 15, 180, 34 }, { 0, 241, 19, 165 }, { 0, 61, 84, 233 },
    { 0, 143, 165, 233 } },
  { { 0, 54, 16, 148, 67 }, { 0, 9, 21, 199, 159 }, { 0, 54, 162, 38, 242 }, { 0, 232, 95, 54, 242 }, { 0, 23, 77, 118, 10 },
    { 0, 160, 147, 3, 221 }, { 0, 68, 11, 50, 170 }, { 0, 247, 190, 12, 152 }, { 0, 251, 187, 139, 161 },
    { 0, 248, 112, 61, 88 }, { 0, 161, 158, 197, 12 }, { 0, 109, 246, 37, 97 }, { 0, 137, 182, 243, 147 },
    { 0, 140, 247, 151, 196 }, { 0, 161, 223, 140, 3 }, { 0, 81, 187, 192, 165 } },
  { { 0, 15, 200, 169, 143, 252 }, { 0, 92, 64, 65, 210, 244 }, { 0, 31, 97, 24, 139, 97 }, { 0, 169, 236, 124, 228, 161 },
    { 0, 113, 25, 57, 109, 127 }, { 0, 15, 118, 92, 63, 251 }, { 0, 155, 140, 202, 232, 132 }, { 0, 66, 94, 217, 69, 0 },
    { 0, 67, 229, 203, 67, 50 }, { 0, 13, 194, 153, 30, 197 }, { 0, 145, 246, 185, 178, 31 }, { 0, 88, 133, 93, 29, 17 },
    { 0, 225, 145, 146, 207, 118 }, { 0, 110, 70, 6, 78, 225 }, { 0, 67, 230, 105, 67, 1 }, { 0, 92, 239, 46, 231, 84 } },
  { { 0, 187, 120, 185, 174, 33, 146 }, { 0, 70, 8, 118, 227, 88, 73 }, { 0, 57, 136, 67, 68, 28, 172 },
    { 0, 146, 30, 11, 197, 198, 168 }, { 0, 6, 199, 49, 17, 159, 184 }, { 0, 45, 151, 165, 244, 172, 194 },
    { 0, 245, 62, 63, 114, 78, 218 }, { 0, 86, 100, 88, 1, 38, 218 }, { 0, 181, 196, 193, 147, 11, 39 },
    { 0, 107, 71, 16, 0, 81, 215 }, { 0, 247, 70, 210, 107, 10, 79 }, { 0, 184, 10, 183, 199, 148, 37 },
    { 0, 62, 10, 166, 201, 175, 198 }, { 0, 81, 7, 225, 117, 79, 14 }, { 0, 226, 209, 219, 107, 142, 154 },
    { 0, 113, 60, 76, 233, 129, 78 } },
  { { 0, 117, 90, 67, 75, 108, 202, 12 }, { 0, 82, 218, 79, 103, 12, 23, 120 }, { 0, 250, 178, 31, 160, 185, 241, 133 },
    { 0, 16, 217, 9, 87, 66, 95, 117 }, { 0, 242, 96, 28, 21, 139, 81, 100 }, { 0, 200, 94, 91, 208, 31, 232, 8 },
    { 0, 184, 249, 76, 191, 204, 235, 104 }, { 0, 199, 184, 231, 112, 237, 85, 177 }, { 0, 179, 246, 69, 241, 207, 97, 195 },
    { 0, 239, 94, 133, 98, 69, 252, 54 }, { 0, 237, 81, 134, 102, 26, 87, 17 }, { 0, 149, 191, 142, 56, 165, 182, 248 },
    { 0, 230, 131, 179, 161, 112, 165, 0 }, { 0, 62, 229, 165, 204, 104, 245, 248 }, { 0, 186, 167, 39, 6, 191, 250, 142 },
    { 0, 94, 84, 83, 11, 226, 25, 125 } } };

/* where copy i begins, of a whole turn (2^32). dice: the note's own, the same for all of its copies */
static inline uint32_t many_begin(uint32_t dice, int many, int i)
{
  const uint32_t at = (uint32_t)MANY_AT[many][dice >> 28][i] << 24;
  return (dice >> 27 & 1 ? 0u - at : at) + dice * 0x9E3779B1u;
}
#endif
