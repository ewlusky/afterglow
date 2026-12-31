#include "bellows.h"

#include <string.h>

typedef struct {
    const char *name;
    float rows[BELLOWS_ROWS];
} bellows_factory_sound;

/* Keep in sync with ../sounds.json (test/check_files.py checks this). */
static const bellows_factory_sound bellows_sounds_table[] = {
    { "Reed Clarinet", { 0.55f, 0.45f, 0.60f, 0.10f, 0.12f, 0.12f, 0.30f, 0.25f, 0.35f, 0.05f, 0.12f, 0.72f } },
    { "Oboe Reed", { 0.60f, 0.58f, 0.72f, 0.08f, 0.15f, 0.10f, 0.28f, 0.30f, 0.30f, 0.02f, 0.10f, 0.70f } },
    { "Bassoon", { 0.62f, 0.32f, 0.70f, 0.15f, 0.10f, 0.16f, 0.35f, 0.18f, 0.25f, 0.18f, 0.15f, 0.74f } },
    { "Mellow Horn", { 0.55f, 0.25f, 0.35f, 0.06f, 0.08f, 0.30f, 0.45f, 0.20f, 0.40f, 0.20f, 0.25f, 0.72f } },
    { "Bright Trumpet", { 0.70f, 0.75f, 0.85f, 0.18f, 0.20f, 0.07f, 0.22f, 0.15f, 0.40f, 0.04f, 0.08f, 0.68f } },
    { "Soft Flugel", { 0.55f, 0.40f, 0.55f, 0.07f, 0.10f, 0.22f, 0.40f, 0.22f, 0.45f, 0.08f, 0.20f, 0.72f } },
    { "Cup Mute Buzz", { 0.75f, 0.50f, 0.95f, 0.25f, 0.25f, 0.05f, 0.18f, 0.10f, 0.50f, 0.04f, 0.06f, 0.66f } },
    { "Duduk", { 0.50f, 0.22f, 0.50f, 0.12f, 0.18f, 0.28f, 0.55f, 0.35f, 0.30f, 0.12f, 0.30f, 0.72f } },
    { "Bagpipe Chanter", { 0.78f, 0.65f, 0.80f, 0.20f, 0.12f, 0.04f, 0.18f, 0.12f, 0.25f, 0.06f, 0.04f, 0.66f } },
    { "Breathy Flute", { 0.50f, 0.15f, 0.12f, 0.04f, 0.45f, 0.20f, 0.42f, 0.28f, 0.50f, 0.03f, 0.18f, 0.72f } },
    { "Shakuhachi Air", { 0.55f, 0.20f, 0.20f, 0.08f, 0.50f, 0.30f, 0.50f, 0.32f, 0.40f, 0.02f, 0.22f, 0.70f } },
    { "Glass Reed", { 0.50f, 0.82f, 0.40f, 0.05f, 0.15f, 0.16f, 0.48f, 0.30f, 0.65f, 0.02f, 0.16f, 0.68f } },
    { "Growl Tenor", { 0.72f, 0.45f, 0.85f, 0.55f, 0.18f, 0.12f, 0.30f, 0.10f, 0.35f, 0.15f, 0.12f, 0.68f } },
    { "Circular Drone", { 0.65f, 0.35f, 0.60f, 0.22f, 0.22f, 0.55f, 0.80f, 0.20f, 0.60f, 0.22f, 0.35f, 0.66f } },
    { "Overblown Lead", { 0.82f, 0.78f, 0.90f, 0.30f, 0.22f, 0.05f, 0.20f, 0.18f, 0.45f, 0.05f, 0.05f, 0.64f } },
    { "Low Reed Choir", { 0.60f, 0.42f, 0.55f, 0.10f, 0.16f, 0.35f, 0.60f, 0.22f, 0.75f, 0.18f, 0.25f, 0.66f } }
};

static const int bellows_sound_total = (int)(sizeof(bellows_sounds_table) / sizeof(bellows_sounds_table[0]));

static int bellows_sound_count(void)
{
    return bellows_sound_total;
}

static const char *bellows_sound_name(int index)
{
    if (index < 0 || index >= bellows_sound_total) return 0;
    return bellows_sounds_table[index].name;
}

static int bellows_sound_index(void *mem, int index)
{
    if (!mem || index < 0 || index >= bellows_sound_total) return 0;
    bellows_quiet(mem);
    bellows_set_rows(mem, bellows_sounds_table[index].rows);
    return 1;
}

