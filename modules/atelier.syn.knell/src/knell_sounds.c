#include "knell.h"

typedef struct {
    const char *name;
    float rows[KNELL_ROWS];
} knell_factory_sound;

/* Keep in sync with ../sounds.json (test/check_files.py checks this). */
static const knell_factory_sound knell_sounds_table[] = {
    { "Rosewood Mallet", { 0.05f, 0.35f, 0.35f, 0.02f, 0.25f, 0.05f, 0.25f, 0.05f, 0.3f, 0.15f, 0.1f, 0.74f } },
    { "Glass Marimba", { 0.75f, 0.28f, 0.7f, 0.02f, 0.12f, 0.03f, 0.3f, 0.08f, 0.55f, 0.2f, 0.1f, 0.7f } },
    { "Steel Tongue", { 0.55f, 0.45f, 0.55f, 0.05f, 0.15f, 0.06f, 0.35f, 0.12f, 0.4f, 0.35f, 0.12f, 0.72f } },
    { "Temple Bell", { 0.9f, 0.18f, 0.65f, 0.08f, 0.1f, 0.04f, 0.4f, 0.1f, 0.7f, 0.3f, 0.1f, 0.68f } },
    { "Bronze Bowl", { 0.85f, 0.25f, 0.55f, 0.12f, 0.18f, 0.1f, 0.45f, 0.15f, 0.75f, 0.25f, 0.15f, 0.68f } },
    { "Kalimba", { 0.15f, 0.55f, 0.45f, 0.02f, 0.2f, 0.02f, 0.2f, 0.08f, 0.35f, 0.25f, 0.08f, 0.72f } },
    { "Music Box", { 0.65f, 0.4f, 0.78f, 0.0f, 0.1f, 0.02f, 0.25f, 0.1f, 0.5f, 0.15f, 0.08f, 0.68f } },
    { "Woodblock", { 0.02f, 0.82f, 0.3f, 0.0f, 0.3f, 0.02f, 0.12f, 0.05f, 0.25f, 0.2f, 0.08f, 0.76f } },
    { "Glass Harp", { 0.95f, 0.22f, 0.75f, 0.45f, 0.2f, 0.18f, 0.5f, 0.2f, 0.7f, 0.18f, 0.2f, 0.66f } },
    { "Bowed Cymbal", { 0.8f, 0.3f, 0.82f, 0.65f, 0.35f, 0.25f, 0.55f, 0.18f, 0.8f, 0.35f, 0.22f, 0.62f } },
    { "Frozen Chimes", { 0.88f, 0.3f, 0.72f, 0.12f, 0.08f, 0.1f, 0.45f, 0.22f, 0.7f, 0.2f, 0.18f, 0.68f } },
    { "Clay Drum", { 0.02f, 0.78f, 0.25f, 0.0f, 0.45f, 0.02f, 0.15f, 0.04f, 0.3f, 0.35f, 0.08f, 0.76f } },
    { "Slate Bar", { 0.12f, 0.55f, 0.4f, 0.03f, 0.25f, 0.04f, 0.28f, 0.06f, 0.4f, 0.45f, 0.1f, 0.72f } },
    { "Silver Bell", { 0.92f, 0.2f, 0.78f, 0.04f, 0.08f, 0.02f, 0.35f, 0.12f, 0.65f, 0.28f, 0.09f, 0.68f } },
    { "Bowed Glass", { 0.9f, 0.28f, 0.6f, 0.55f, 0.3f, 0.22f, 0.5f, 0.25f, 0.65f, 0.2f, 0.22f, 0.64f } },
    { "Gong Shimmer", { 0.78f, 0.12f, 0.6f, 0.2f, 0.2f, 0.2f, 0.55f, 0.12f, 0.85f, 0.4f, 0.2f, 0.64f } }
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
