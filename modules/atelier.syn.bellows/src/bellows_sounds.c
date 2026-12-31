#include "bellows.h"

#include <string.h>

typedef struct {
    const char *name;
    float rows[BELLOWS_ROWS];
} bellows_factory_sound;

/* Keep in sync with ../sounds.json (test/check_files.py checks this). */
static const bellows_factory_sound bellows_sounds_table[] = {
    { "Reed Clarinet", { 0.55f, 0.5f, 0.45f, 0.05f, 0.12f, 0.12f, 0.3f, 0.18f, 0.3f, 0.0f, 0.12f, 0.7f, 0.05f, 1150.0f, 0.35f, 0.0f } },
    { "Oboe Reed", { 0.6f, 0.62f, 0.72f, 0.05f, 0.1f, 0.1f, 0.28f, 0.3f, 0.3f, 0.0f, 0.1f, 0.7f, 0.95f, 1250.0f, 0.75f, 0.0f } },
    { "Bassoon", { 0.62f, 0.52f, 0.75f, 0.14f, 0.06f, 0.16f, 0.35f, 0.12f, 0.25f, 0.22f, 0.15f, 0.48f, 0.75f, 400.0f, 1.0f, 0.0f } },
    { "Mellow Horn", { 0.5f, 0.33f, 0.25f, 0.03f, 0.05f, 0.42f, 0.45f, 0.12f, 0.4f, 0.1f, 0.25f, 0.72f, 0.9f, 420.0f, 0.45f, 0.12f } },
    { "Bright Trumpet", { 0.72f, 0.82f, 0.8f, 0.08f, 0.08f, 0.1f, 0.22f, 0.16f, 0.35f, 0.0f, 0.08f, 0.68f, 1.0f, 1500.0f, 0.45f, 0.0f } },
    { "Soft Flugel", { 0.5f, 0.44f, 0.35f, 0.03f, 0.22f, 0.28f, 0.4f, 0.24f, 0.4f, 0.02f, 0.2f, 0.72f, 1.0f, 700.0f, 0.4f, 0.1f } },
    { "Cup Mute Buzz", { 0.75f, 0.7f, 0.95f, 0.18f, 0.12f, 0.05f, 0.18f, 0.1f, 0.45f, 0.0f, 0.06f, 0.66f, 1.0f, 1900.0f, 1.0f, 0.0f } },
    { "Duduk", { 0.45f, 0.44f, 0.55f, 0.06f, 0.3f, 0.3f, 0.55f, 0.62f, 0.3f, 0.04f, 0.3f, 0.72f, 0.25f, 620.0f, 0.8f, 0.05f } },
    { "Bagpipe Chanter", { 0.8f, 0.74f, 0.9f, 0.1f, 0.03f, 0.03f, 0.12f, 0.0f, 0.2f, 0.0f, 0.04f, 0.66f, 0.8f, 2300.0f, 0.6f, 0.1f } },
    { "Breathy Flute", { 0.5f, 0.18f, 0.05f, 0.02f, 0.46f, 0.24f, 0.42f, 0.35f, 0.45f, 0.0f, 0.18f, 0.72f, 0.95f, 700.0f, 0.1f, 0.0f } },
    { "Shakuhachi Air", { 0.55f, 0.36f, 0.25f, 0.22f, 0.8f, 0.26f, 0.5f, 0.6f, 0.35f, 0.0f, 0.22f, 0.7f, 0.15f, 1500.0f, 0.7f, 0.0f } },
    { "Glass Reed", { 0.5f, 0.95f, 0.15f, 0.0f, 0.06f, 0.2f, 0.55f, 0.2f, 0.6f, 0.0f, 0.16f, 0.66f, 0.0f, 3200.0f, 0.55f, 0.25f } },
    { "Growl Tenor", { 0.75f, 0.56f, 0.8f, 0.8f, 0.2f, 0.12f, 0.3f, 0.1f, 0.3f, 0.06f, 0.12f, 0.68f, 1.0f, 800.0f, 0.65f, 0.0f } },
    { "Circular Drone", { 0.6f, 0.62f, 0.7f, 0.1f, 0.1f, 0.6f, 0.8f, 0.06f, 0.6f, 0.4f, 0.35f, 0.66f, 0.55f, 820.0f, 0.7f, 0.85f } },
    { "Overblown Lead", { 0.85f, 0.74f, 0.95f, 0.4f, 0.2f, 0.05f, 0.2f, 0.2f, 0.35f, 0.0f, 0.05f, 0.64f, 0.6f, 1000.0f, 0.4f, 0.35f } },
    { "Low Reed Choir", { 0.55f, 0.48f, 0.45f, 0.04f, 0.14f, 0.45f, 0.6f, 0.18f, 0.75f, 0.45f, 0.25f, 0.66f, 1.0f, 620.0f, 0.35f, 1.0f } }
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

