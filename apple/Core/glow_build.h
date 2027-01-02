/* GlowCore – how the native apps build AFTERGLOW's engine.
 * SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
 *
 * As the pages build it (ipad/build.sh: 24 voices, a person's own sounds as PCM in 24 slots, ATELIER Drums' parts and
 * groove), and with what only a native host asks for. Every file of a copy of the engine is compiled with these. */
#ifndef GLOW_BUILD_H
#define GLOW_BUILD_H
#define AG_VOICES 24
#define AG_SPLIT 12
#define AG_PCM
#define AG_PARTS
#define AG_GROOVE
#define AGB_SOUNDS 24
#define AGB_ZONES 12288
#define AGB_SAMPLES 12288
/* GlowCore asks the engine for blocks of 32 frames, whatever the host's buffers are (glowcore.c). The knobs then glide
   as they do in a page's blocks of 128 frames at 48 kHz (app/ag_engine.c). */
#define AG_GLIDE_REF 128
/* a slot may hold a synth voice instead of samples (ag_engine.h ag_pcm_slot_synth): a pack's synthesis preset */
#define AG_SYNTH_SLOTS
/* or an instrument of the host's own (ag_engine.h ag_pcm_slot_host): TROPIC, the Equator2 engine (glow_tropic.c) */
#define AG_HOST_SLOTS
/* each track keeps 12 loops and plays one at a time, switched on a bar line (app/ag_play.h PE_QUEUE); the loops'
   memory 32 times the FM-1's: 4096 pieces of 64 events, 2 MB (a new letter is a copy of the one before: ag_letters.h). A
   copy of the engine that lays no loops never touches it */
#define AG_LOOP_SLOTS
#define LP_CHUNKS 4096
/* each track can have a second sound beside its first, and the fingers play one of the two (ag_engine.h ag_note_two, glue.h
   GS_TWO). A note stays with the one it began in. None until one is put there */
#define AG_TWO
/* the room can be dense from its first moment (ag_engine.c, glue.h GS_ROOM_DENSE): a switch, off until it is set */
#define AG_ROOM_DENSE
/* the picture for the screens tells where every track's arp is, not only the first one's (ipad/core/glue.c g_snap) */
#define AG_SNAP_ARPS
/* and for each voice which note it is, whether it is held, how hard it was struck and how it was let go (ag_engine.h v_hand) */
#define AG_SNAP_HANDS
/* voices can be kept back, so that a note which gives way to another fades out in its own voice instead of being cut
   off in one frame (ag_engine.c, glue.h GS_VOICE_SPARE): a setting, none until it is set */
#define AG_SPARE
/* a dozen built-in sounds can answer to pressing more than they were first made to (ag_sounds.h LEAN, glue.h GS_PRESS):
   a switch, off until it is set */
#define AG_PRESS
/* a mix too loud for the output is turned down in time instead of being squared off (ag_engine.c headroom_sub, glue.h
   GS_HEADROOM): a switch, off until it is set */
#define AG_HEADROOM
/* Emulsion and Wobbler come on without a click (ag_fx_dsp.h fxmd_listen, glue.h GS_FX_LINE): a switch, off until it is set */
#define AG_FX_LINE
/* a slot of the FX pad can work on one player instead of everything (ag_fx_dsp.h fx_who, glue.h GS_FX_TO): none does until
   it is told to */
#define AG_FX_TO
/* every sound has the same twenty knobs beside its own three (ag_engine.h AGK_*, glue.h GS_SHAPE): all in the middle until
   they are turned */
#define AG_SHAPE
/* the loops' click can be had apart from the mix (ag_engine.h ag_click_to): a player hears it, a sound file does not
   (glowcore.c glow_heard) */
#define AG_CLICK_APART
/* the module hub's native additions (ADR-001): written loops from a note list, the groove's twin for them. Native only:
   the pages build passes its own -D flags (ipad/build.sh) and never includes this file. */
#ifdef AG_LOOP_SLOTS
#define AG_HUB
#endif
/* the punch-ins: sixteen pads that do something to all that plays while they are held (app/ag_punch.h). Nothing is
   changed, to the last bit, until one is */
#define AG_PUNCH
/* a chord changes its colour and its shape while it sounds, its tones are played as strings, and it can ring on until the
   next one (app/ag_style.h): the chord pad's (glow_quads.c). Nothing of it until one is used */
#define AG_QUADS
#endif
