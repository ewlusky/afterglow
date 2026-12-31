#include "prism.h"

typedef struct {
    const char *name;
    float rows[PRISM_ROWS];
} prism_factory_sound;

/* Keep in sync with ../sounds.json (test/check_files.py checks this). */
static const prism_factory_sound prism_sounds_table[] = {
    { "Glass Choir", { 0.25f, 0.45f, 0.55f, 0.18f, 0.35f, 0.28f, 0.55f, 0.22f, 0.55f, 0.1f, 0.18f, 0.68f } },
    { "Vowel Pad", { 0.12f, 0.35f, 0.45f, 0.15f, 0.2f, 0.35f, 0.6f, 0.25f, 0.5f, 0.12f, 0.2f, 0.68f } },
    { "Crystal Bell", { 0.85f, 0.55f, 0.7f, 0.1f, 0.3f, 0.02f, 0.45f, 0.12f, 0.5f, 0.15f, 0.1f, 0.68f } },
    { "Mouth Harp", { 0.2f, 0.55f, 0.6f, 0.22f, 0.3f, 0.05f, 0.3f, 0.3f, 0.4f, 0.18f, 0.1f, 0.7f } },
    { "Neon Choir", { 0.4f, 0.5f, 0.65f, 0.2f, 0.5f, 0.22f, 0.5f, 0.2f, 0.65f, 0.2f, 0.18f, 0.66f } },
    { "Hollow Flute", { 0.15f, 0.2f, 0.35f, 0.4f, 0.15f, 0.12f, 0.4f, 0.25f, 0.35f, 0.08f, 0.15f, 0.68f } },
    { "Prism Organ", { 0.08f, 0.3f, 0.6f, 0.08f, 0.1f, 0.03f, 0.35f, 0.08f, 0.55f, 0.1f, 0.1f, 0.68f } },
    { "Formant Lead", { 0.3f, 0.62f, 0.72f, 0.12f, 0.25f, 0.04f, 0.28f, 0.25f, 0.4f, 0.25f, 0.08f, 0.68f } },
    { "Air Choir", { 0.18f, 0.42f, 0.5f, 0.55f, 0.3f, 0.32f, 0.58f, 0.22f, 0.7f, 0.1f, 0.22f, 0.64f } },
    { "Spectra Pad", { 0.55f, 0.38f, 0.55f, 0.25f, 0.6f, 0.4f, 0.65f, 0.28f, 0.75f, 0.18f, 0.25f, 0.64f } },
    { "Wire Choir", { 0.7f, 0.48f, 0.68f, 0.15f, 0.45f, 0.18f, 0.5f, 0.2f, 0.6f, 0.22f, 0.18f, 0.66f } },
    { "Mellow Vox", { 0.18f, 0.32f, 0.38f, 0.18f, 0.18f, 0.25f, 0.55f, 0.22f, 0.45f, 0.1f, 0.2f, 0.68f } },
    { "Bright Vox", { 0.22f, 0.68f, 0.8f, 0.15f, 0.25f, 0.08f, 0.35f, 0.22f, 0.45f, 0.22f, 0.1f, 0.66f } },
    { "Shimmer Drone", { 0.35f, 0.45f, 0.6f, 0.3f, 0.75f, 0.45f, 0.7f, 0.25f, 0.8f, 0.15f, 0.28f, 0.62f } },
    { "Frozen Vowel", { 0.6f, 0.58f, 0.75f, 0.2f, 0.35f, 0.26f, 0.58f, 0.3f, 0.6f, 0.12f, 0.22f, 0.66f } },
    { "Prism Bass", { 0.1f, 0.22f, 0.32f, 0.1f, 0.12f, 0.06f, 0.3f, 0.08f, 0.25f, 0.2f, 0.1f, 0.72f } }
};

static const int prism_sound_total = (int)(sizeof(prism_sounds_table) / sizeof(prism_sounds_table[0]));

static int prism_sound_count(void)
{
    return prism_sound_total;
}

static const char *prism_sound_name(int index)
{
    if (index < 0 || index >= prism_sound_total) return 0;
    return prism_sounds_table[index].name;
}

static int prism_sound_index(void *mem, int index)
{
    if (!mem || index < 0 || index >= prism_sound_total) return 0;
    prism_quiet(mem);
    prism_set_rows(mem, prism_sounds_table[index].rows);
    return 1;
}
