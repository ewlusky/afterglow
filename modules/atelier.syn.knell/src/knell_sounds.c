#include "knell.h"

typedef struct {
    const char *name;
    float rows[KNELL_ROWS];
} knell_factory_sound;

/* Keep in sync with ../sounds.json (test/check_files.py checks this). */
static const knell_factory_sound knell_sounds_table[] = {
    { "Rosewood Mallet", { 0.0f, 0.5f, 0.55f, 0.0f, 0.22f, 0.0f, 0.25f, 0.05f, 0.3f, 0.05f, 0.1f, 0.72f, 0.55f, 0.05f } },
    { "Glass Marimba", { 0.68f, 0.6f, 0.62f, 0.0f, 0.1f, 0.0f, 0.32f, 0.06f, 0.55f, 0.0f, 0.1f, 0.72f, 0.72f, 0.2f } },
    { "Steel Tongue", { 0.25f, 0.38f, 0.45f, 0.0f, 0.08f, 0.0f, 0.4f, 0.08f, 0.4f, 0.1f, 0.12f, 0.72f, 0.52f, 0.25f } },
    { "Temple Bell", { 1.0f, 0.18f, 0.6f, 0.0f, 0.12f, 0.01f, 0.65f, 0.0f, 0.6f, 0.05f, 0.1f, 0.72f, 0.6f, 0.7f } },
    { "Bronze Bowl", { 0.75f, 0.1f, 0.28f, 0.1f, 0.05f, 0.1f, 0.7f, 0.08f, 0.7f, 0.0f, 0.15f, 0.72f, 0.42f, 0.95f } },
    { "Kalimba", { 0.22f, 0.52f, 0.62f, 0.0f, 0.3f, 0.0f, 0.22f, 0.05f, 0.35f, 0.75f, 0.08f, 0.7f, 0.62f, 0.0f } },
    { "Music Box", { 0.3f, 0.44f, 0.74f, 0.0f, 0.06f, 0.0f, 0.3f, 0.0f, 0.5f, 0.0f, 0.08f, 0.92f, 0.92f, 0.1f } },
    { "Woodblock", { 0.06f, 0.88f, 0.72f, 0.0f, 0.8f, 0.0f, 0.12f, 0.0f, 0.2f, 0.2f, 0.08f, 0.8f, 0.85f, 0.0f } },
    { "Glass Harp", { 0.75f, 0.25f, 0.4f, 0.6f, 0.1f, 0.38f, 0.5f, 0.3f, 0.7f, 0.0f, 0.2f, 0.7f, 0.4f, 0.45f } },
    { "Bowed Cymbal", { 0.5f, 0.3f, 0.98f, 0.7f, 0.9f, 0.45f, 0.55f, 0.1f, 0.8f, 0.35f, 0.22f, 0.66f, 0.8f, 0.6f } },
    { "Frozen Chimes", { 0.9f, 0.3f, 0.9f, 0.05f, 0.05f, 0.05f, 0.55f, 0.12f, 0.8f, 0.0f, 0.18f, 0.7f, 0.85f, 0.9f } },
    { "Clay Drum", { 0.42f, 0.76f, 0.24f, 0.0f, 0.7f, 0.0f, 0.18f, 0.0f, 0.25f, 0.3f, 0.08f, 0.8f, 0.45f, 0.0f } },
    { "Slate Bar", { 0.48f, 0.62f, 0.7f, 0.0f, 0.45f, 0.0f, 0.28f, 0.0f, 0.4f, 0.3f, 0.1f, 0.72f, 0.75f, 0.0f } },
    { "Silver Bell", { 0.97f, 0.32f, 0.96f, 0.0f, 0.06f, 0.0f, 0.5f, 0.05f, 0.6f, 0.0f, 0.09f, 0.7f, 1.0f, 0.35f } },
    { "Bowed Glass", { 0.68f, 0.3f, 0.72f, 0.85f, 0.3f, 0.3f, 0.5f, 0.45f, 0.65f, 0.1f, 0.22f, 0.68f, 0.6f, 0.25f } },
    { "Gong Shimmer", { 0.55f, 0.08f, 0.75f, 0.12f, 0.3f, 0.22f, 0.75f, 0.0f, 0.9f, 0.3f, 0.2f, 0.7f, 0.5f, 1.0f } }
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
