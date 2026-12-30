/* Bellows module entry for the Atelier module kit (agm.h, ABI 1).
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 * The engine lives in bellows.c / bellows_sounds.c in this folder and is included here so the
 * module compiles as one translation unit (only module.c is compiled by the app / kit check). */
#include <math.h>
#include <string.h>
#include "agm.h"

#define BELLOWS_BUILDING_MODULE 1
#include "bellows.h"
#include "bellows.c"
#include "bellows_sounds.c"

static size_t mod_size(float rate, const agm_files *files)
{
    (void)files;
    return bellows_size(rate);
}

static int mod_open(void *me, float rate, const agm_files *files)
{
    (void)files;
    bellows_open(me, rate);
    return 1;
}

static int mod_sound(void *me, const char *name)
{
    int i;
    if (!me || !name) return 0;
    for (i = 0; i < bellows_sound_count(); ++i)
        if (strcmp(bellows_sound_name(i), name) == 0)
            return bellows_sound_index(me, i);
    return 0;
}

static void mod_say(void *me, const agm_event *e)
{
    switch (e->what) {
    case AGM_NOTE_ON:  bellows_note_on(me, e->id, e->index, e->v); break;
    case AGM_NOTE_OFF: bellows_note_off(me, e->id, e->v); break;
    case AGM_BEND:     bellows_bend(me, e->id, e->v); break;
    case AGM_PRESS:    bellows_press(me, e->id, e->v); break;
    case AGM_SLIDE:    bellows_slide(me, e->id, e->v); break;
    case AGM_KNOB:     bellows_knob(me, e->index, e->v); break;
    case AGM_QUIET:    bellows_quiet(me); break;
    case AGM_TEMPO:    bellows_tempo(me, e->v); break;
    default: break; /* beat, key, chord, play, stop: Bellows is free-running for now */
    }
}

static float mod_clamp01(float v)
{
    if (!(v == v)) return 0.0f;
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static void mod_render(void *me, const agm_io *io)
{
    int i;
    bellows_render(me, io->out[0], io->out[1], io->frames);
    if (io->light) for (i = 0; i < AGM_SQUARES; ++i) io->light[i] = 0.0f;
    if (io->view) {
        float peak = 0.0f;
        for (i = 0; i < io->frames; ++i)
            if (fabsf(io->out[0][i]) > peak) peak = fabsf(io->out[0][i]);
        for (i = 0; i < 64; ++i) {
            int at = (int)((long)i * io->frames / 64);
            if (at >= io->frames) at = io->frames - 1;
            io->view[i] = mod_clamp01(0.5f + 2.0f * io->out[0][at]);
        }
        io->view[64] = mod_clamp01(peak * 4.0f);
        for (i = 65; i < AGM_VIEW; ++i) io->view[i] = 0.0f;
    }
}

AGM_EXPORT(atelier_syn_bellows) = {
    sizeof(agm_module), AGM_ABI, "atelier.syn.bellows",
    mod_size, mod_open, mod_sound, mod_say, mod_render, 0, 0, 0
};
