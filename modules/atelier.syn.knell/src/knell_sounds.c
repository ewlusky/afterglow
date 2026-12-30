#include "knell.h"

typedef struct {
    const char *name;
    float rows[KNELL_ROWS];
} knell_factory_sound;

/* Keep in sync with ../sounds.json (test/check_files.py checks this). */
static const knell_factory_sound knell_sounds_table[] = {
    { "Rosewood Mallet", { 0.05f, 0.68f, 0.35f, 0.02f, 0.25f, 0.05f, 0.25f, 0.05f, 0.30f, 0.15f, 0.10f, 0.74f } },
    { "Glass Marimba", { 0.75f, 0.67f, 0.70f, 0.02f, 0.12f, 0.03f, 0.30f, 0.08f, 0.55f, 0.20f, 0.10f, 0.63f } },
    { "Steel Tongue", { 0.55f, 0.56f, 0.55f, 0.05f, 0.15f, 0.06f, 0.35f, 0.12f, 0.40f, 0.35f, 0.12f, 0.54f } },
    { "Temple Bell", { 0.90f, 0.26f, 0.65f, 0.08f, 0.10f, 0.04f, 0.40f, 0.10f, 0.70f, 0.30f, 0.10f, 0.40f } },
    { "Bronze Bowl", { 0.85f, 0.32f, 0.55f, 0.12f, 0.18f, 0.10f, 0.45f, 0.15f, 0.75f, 0.25f, 0.15f, 0.45f } },
    { "Kalimba", { 0.15f, 0.66f, 0.45f, 0.02f, 0.20f, 0.02f, 0.20f, 0.08f, 0.35f, 0.25f, 0.08f, 0.70f } },
    { "Music Box", { 0.65f, 0.60f, 0.78f, 0.0f, 0.10f, 0.02f, 0.25f, 0.10f, 0.50f, 0.15f, 0.08f, 0.51f } },
    { "Woodblock", { 0.02f, 0.82f, 0.30f, 0.0f, 0.30f, 0.02f, 0.12f, 0.05f, 0.25f, 0.20f, 0.08f, 0.80f } },
    { "Glass Harp", { 0.95f, 0.36f, 0.75f, 0.45f, 0.20f, 0.18f, 0.50f, 0.20f, 0.70f, 0.18f, 0.20f, 0.41f } },
    { "Bowed Cymbal", { 0.80f, 0.43f, 0.82f, 0.65f, 0.35f, 0.25f, 0.55f, 0.18f, 0.80f, 0.35f, 0.22f, 0.34f } },
    { "Frozen Chimes", { 0.88f, 0.56f, 0.72f, 0.12f, 0.08f, 0.10f, 0.45f, 0.22f, 0.70f, 0.20f, 0.18f, 0.49f } },
    { "Clay Drum", { 0.02f, 0.78f, 0.25f, 0.0f, 0.45f, 0.02f, 0.15f, 0.04f, 0.30f, 0.35f, 0.08f, 0.78f } },
    { "Slate Bar", { 0.12f, 0.68f, 0.40f, 0.03f, 0.25f, 0.04f, 0.28f, 0.06f, 0.40f, 0.45f, 0.10f, 0.72f } },
    { "Silver Bell", { 0.92f, 0.30f, 0.78f, 0.04f, 0.08f, 0.02f, 0.35f, 0.12f, 0.65f, 0.28f, 0.09f, 0.36f } },
    { "Bowed Glass", { 0.90f, 0.36f, 0.60f, 0.55f, 0.30f, 0.22f, 0.50f, 0.25f, 0.65f, 0.20f, 0.22f, 0.45f } },
    { "Gong Shimmer", { 0.78f, 0.16f, 0.60f, 0.20f, 0.20f, 0.20f, 0.55f, 0.12f, 0.85f, 0.40f, 0.20f, 0.40f } }
};

static const int knell_sound_total = (int)(sizeof(knell_sounds_table) / sizeof(knell_sounds_table[0]));

static int knell_sound_count(void)
{
    return knell_sound_total;
}

static const char *knell_sound_name(int index)
{
    if (index < 0 || index >= knell_sound_total) return 0;
    return knell_sounds_table[index].name;
}

static int knell_sound_index(void *mem, int index)
{
    if (!mem || index < 0 || index >= knell_sound_total) return 0;
    knell_quiet(mem);
    knell_set_rows(mem, knell_sounds_table[index].rows);
    return 1;
}
