/* face_test.c LAWS: the C face of the Equator2 engine on made-up presets only (eq2laws.py writes LAWS). Plain C, as
   the native core will call it. Exit 0 when every check passes. Linked with count.cpp, which counts every
   allocation, so the checks can say that rendering allocates nothing. */
#include "../tropic.h"

#include <stdint.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

long tropic_test_allocations(void);   /* count.cpp */

static int failures = 0;
#define CHECK(ok, ...) do { if (ok) printf("ok    "); else { printf("FAIL  "); ++failures; } printf(__VA_ARGS__); printf("\n"); } while (0)

static char *slurp(const char *dir, const char *name, size_t *length)
{
    char path[2048];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t) n);
    const size_t read = fread(text, 1, (size_t) n, f);
    fclose(f);
    /* the same lines whether git checked the file out with Windows line ends or not */
    *length = 0;
    for (size_t i = 0; i < read; ++i)
        if (text[i] != '\r') text[(*length)++] = text[i];
    return text;
}

static tropic *open_made(const char *laws, const char *name, double rate, const tropic_assets *assets, char *why)
{
    size_t n = 0;
    char *text = slurp(laws, name, &n);
    if (!text) { snprintf(why, 256, "no file %s", name); return NULL; }
    tropic *t = tropic_open(text, n, rate, assets, why, 256);
    free(text);
    return t;
}

/* the pitch of a steady stretch, from its upward zero crossings */
static double pitch(const float *x, long n, double rate)
{
    double first = -1, last = -1;
    long count = 0;
    for (long i = 1; i < n; ++i)
        if (x[i - 1] < 0 && x[i] >= 0) {
            double at = (i - 1) + x[i - 1] / (x[i - 1] - x[i]);
            if (first < 0) first = at; else { last = at; ++count; }
        }
    return count > 0 ? count * rate / (last - first) : 0;
}

static double rms(const float *x, long n)
{
    double s = 0;
    for (long i = 0; i < n; ++i) s += (double) x[i] * x[i];
    return n > 0 ? sqrt(s / n) : 0;
}

/* renders seconds into fresh buffers, in pieces of block frames */
static long play(tropic *t, double rate, double seconds, long block, float **l, float **r)
{
    long n = (long) (seconds * rate);
    *l = calloc((size_t) n, sizeof(float));
    *r = calloc((size_t) n, sizeof(float));
    for (long at = 0; at < n; at += block) tropic_render(t, *l + at, *r + at, n - at < block ? n - at : block);
    return n;
}

/* a made-up sample set: one second of a 440 Hz sine, its root key 69, every key and velocity */
static float made_sine[44100];
static const float *made_channels[1] = {made_sine};
static int find_made(void *context, const char *id, tropic_set *out)
{
    static tropic_audio audio;
    static tropic_region region;
    (void) context;
    if (strstr(id, "a11ce000-0000-4000-8000-000000000003") == NULL) return 0;
    for (int i = 0; i < 44100; ++i) made_sine[i] = (float) (0.5 * sin(2 * 3.141592653589793 * 440.0 * i / 44100.0));
    audio.channels = made_channels; audio.channel_count = 1; audio.frames = 44100; audio.rate = 44100;
    memset(&region, 0, sizeof region);
    region.audio = 0; region.root = 69; region.low_key = 0; region.high_key = 127; region.low_velocity = 0;
    region.high_velocity = 127; region.start = 0; region.end = 44100; region.loop = 1; region.loop_start = 0;
    region.loop_end = 44100;
    out->audio = &audio; out->audio_count = 1; out->regions = &region; out->region_count = 1;
    return 1;
}

/* the same set as 16-bit samples, and as floats of those very values: the two must play alike to the last bit */
static short made_sine16[44100];
static float made_sine_rounded[44100];
static const short *made_channels16[1] = {made_sine16};
static const float *made_channels_rounded[1] = {made_sine_rounded};
static int find_made_as(const char *id, tropic_set *out, int sixteen)
{
    static tropic_audio audio;
    static tropic_region region;
    if (strstr(id, "a11ce000-0000-4000-8000-000000000003") == NULL) return 0;
    for (int i = 0; i < 44100; ++i) {
        made_sine16[i] = (short) lround(0.5 * 32768.0 * sin(2 * 3.141592653589793 * 440.0 * i / 44100.0));
        made_sine_rounded[i] = (float) made_sine16[i] / 32768.0f;
    }
    memset(&audio, 0, sizeof audio);
    if (sixteen) audio.channels16 = made_channels16; else audio.channels = made_channels_rounded;
    audio.channel_count = 1; audio.frames = 44100; audio.rate = 44100;
    memset(&region, 0, sizeof region);
    region.high_key = 127; region.high_velocity = 127; region.root = 69; region.end = 44100;
    region.loop = 1; region.loop_end = 44100;
    out->audio = &audio; out->audio_count = 1; out->regions = &region; out->region_count = 1;
    return 1;
}
static int find_made16(void *context, const char *id, tropic_set *out) { (void) context; return find_made_as(id, out, 1); }
static int find_made_rounded(void *context, const char *id, tropic_set *out) { (void) context; return find_made_as(id, out, 0); }

/* a set of two samples over every key: a silent one for soft notes only, and one for the hardest that sounds in the left
   ear alone */
static float made_nothing[44100];
static const float *made_silent[2] = {made_nothing, made_nothing};
static const float *made_left[2] = {made_sine, made_nothing};
static int find_two(void *context, const char *id, tropic_set *out)
{
    static tropic_audio audio[2];
    static tropic_region region[2];
    if (!find_made(context, id, out)) return 0;
    memset(audio, 0, sizeof audio); memset(region, 0, sizeof region);
    for (int k = 0; k < 2; ++k) {
        audio[k].channels = k ? made_left : made_silent; audio[k].channel_count = 2; audio[k].frames = 44100; audio[k].rate = 44100;
        region[k].audio = k; region[k].root = 69; region[k].high_key = 127; region[k].end = 44100;
        region[k].low_velocity = k ? 101 : 0; region[k].high_velocity = k ? 127 : 100;
    }
    out->audio = audio; out->audio_count = 2; out->regions = region; out->region_count = 2;
    return 1;
}

/* one sample of noise in both ears, whole or sounding only from one frame of it to another */
static float made_noise[44100];
static const float *made_noises[1] = {made_noise};
static int made_noise_from = 0, made_noise_to = 44100;
static int find_noise(void *context, const char *id, tropic_set *out)
{
    static tropic_audio audio;
    unsigned x = 1;
    if (!find_made(context, id, out)) return 0;
    for (int i = 0; i < 44100; ++i) { x = x * 1664525u + 1013904223u; made_noise[i] = i >= made_noise_from && i < made_noise_to ? (float) ((x >> 8) / 16777216.0 - 0.5) : 0; }
    memset(&audio, 0, sizeof audio);
    audio.channels = made_noises; audio.channel_count = 1; audio.frames = 44100; audio.rate = 44100;
    out->audio = &audio;
    return 1;
}

/* a layered set, silent but for the hardest layer of the keys below 72, first of two zones that take turns: a 440 Hz sine */
static int made_marked;       /* the sounding zone has a volume, a start and an end marked */
static int find_hardest(void *context, const char *id, tropic_set *out)
{
    static tropic_audio audio[2];
    static tropic_region region[4];
    if (!find_made(context, id, out)) return 0;
    memset(audio, 0, sizeof audio); memset(region, 0, sizeof region);
    for (int k = 0; k < 2; ++k) {
        audio[k].channels = k ? made_channels : made_silent; audio[k].channel_count = 1; audio[k].frames = 44100; audio[k].rate = 44100;
    }
    for (int k = 0; k < 4; ++k) {
        region[k].audio = k == 1; region[k].root = 69; region[k].end = 44100;
        region[k].low_key = k == 3 ? 72 : 0; region[k].high_key = k == 3 ? 127 : 71;
        region[k].low_velocity = k == 1 || k == 2 ? 101 : 0; region[k].high_velocity = k ? 127 : 100;
        if (k == 1 || k == 2) { region[k].seq_length = 2; region[k].seq_position = k; }
        if (k == 1 && made_marked) { region[k].start = 10025; region[k].end = 30050; region[k].volume_db = -12; }
    }
    out->audio = audio; out->audio_count = 2; out->regions = region; out->region_count = 4;
    return 1;
}

/* a collection: two samples, each on a key of its own, that sound a 660 Hz sine (key 60) and a 440 Hz one (key 90) */
static float made_fifth[44100];
static const float *made_fifths[1] = {made_fifth};
static int find_collection(void *context, const char *id, tropic_set *out)
{
    static tropic_audio audio[2];
    static tropic_region region[2];
    if (!find_made(context, id, out)) return 0;
    for (int i = 0; i < 44100; ++i) made_fifth[i] = (float) (0.5 * sin(2 * 3.141592653589793 * 660.0 * i / 44100.0));
    memset(audio, 0, sizeof audio); memset(region, 0, sizeof region);
    for (int k = 0; k < 2; ++k) {
        audio[k].channels = k ? made_channels : made_fifths; audio[k].channel_count = 1; audio[k].frames = 44100; audio[k].rate = 44100;
        region[k].audio = k; region[k].root = region[k].low_key = region[k].high_key = k ? 90 : 60;
        region[k].high_velocity = 127; region[k].end = 44100;
    }
    out->audio = audio; out->audio_count = 2; out->regions = region; out->region_count = 2;
    return 1;
}

/* a made-up wavetable of two waves, a sine at half level and then a square, under an id of its own */
static short made_table[2 * 2048];
static int find_table(void *context, const char *id, tropic_table *out)
{
    (void) context;
    if (strstr(id, "7ab1e5") == NULL) return 0;
    for (int i = 0; i < 2048; ++i) {
        made_table[i] = (short) lround(16384.0 * sin(2 * 3.141592653589793 * i / 2048.0));
        made_table[2048 + i] = i < 1024 ? 16384 : -16384;
    }
    out->samples = made_table; out->cycles = 2;
    return 1;
}

/* a made-up preset's text with one change made in it */
static tropic *open_changed(const char *laws, const char *name, const char *from, const char *to, double rate,
                            const tropic_assets *assets, char *why)
{
    size_t n = 0;
    char *text = slurp(laws, name, &n);
    if (!text) { snprintf(why, 256, "no file %s", name); return NULL; }
    char *at = NULL;
    for (size_t i = 0; i + strlen(from) <= n && !at; ++i) if (memcmp(text + i, from, strlen(from)) == 0) at = text + i;
    if (!at) { free(text); snprintf(why, 256, "no '%s' in %s", from, name); return NULL; }
    size_t head = (size_t) (at - text), tail = n - head - strlen(from);
    char *changed = malloc(head + strlen(to) + tail);
    memcpy(changed, text, head); memcpy(changed + head, to, strlen(to)); memcpy(changed + head + strlen(to), at + strlen(from), tail);
    tropic *t = tropic_open(changed, head + strlen(to) + tail, rate, assets, why, 256);
    free(text); free(changed);
    return t;
}

/* the same with a second change, made before the first (and a third, where these two are set) */
static const char *third_from = NULL, *third_to = NULL;
static tropic *open_changed_twice(const char *laws, const char *name, const char *from, const char *to, const char *from2,
                                  const char *to2, double rate, const tropic_assets *assets, char *why)
{
    size_t n = 0;
    char *text = slurp(laws, name, &n);
    if (!text) { snprintf(why, 256, "no file %s", name); return NULL; }
    char *whole = malloc(n + strlen(to) + strlen(to2) + (third_to ? strlen(third_to) : 0) + 1);
    memcpy(whole, text, n);
    whole[n] = 0;
    free(text);
    const char *froms[3] = {from2, from, third_from}, *tos[3] = {to2, to, third_to};
    for (int i = 0; i < (third_to ? 3 : 2); ++i) {
        char *at = strstr(whole, froms[i]);
        if (!at) { snprintf(why, 256, "no '%s' in %s", froms[i], name); free(whole); return NULL; }
        memmove(at + strlen(tos[i]), at + strlen(froms[i]), strlen(at + strlen(froms[i])) + 1);
        memcpy(at, tos[i], strlen(tos[i]));
    }
    tropic *t = tropic_open(whole, strlen(whole), rate, assets, why, 256);
    free(whole);
    return t;
}

/* the made-up sine with its first two LFOs stepped and random, and other wires in place of its first output's */
static tropic *open_random_lfos(const char *laws, const char *wires, char *why)
{
    const char *wire = "<CONNECTION source=\"Amp Envelope:0\" dest=\"Output Mixer Gain:0\" weight=\"1.0\">";
    size_t n = 0;
    char *text = slurp(laws, "wave/sine.equatorpreset", &n);
    if (!text) { snprintf(why, 256, "no file"); return NULL; }
    char *whole = calloc(n + strlen(wires) + 1, 1);
    memcpy(whole, text, n);
    free(text);
    char *one = strstr(whole, "\"LFO 1 Wave Shape\" value=\"3"), *two = strstr(whole, "\"LFO 2 Wave Shape\" value=\"3"), *at = strstr(whole, wire);
    if (!one || !two || !at) { snprintf(why, 256, "not the sine this test knows"); free(whole); return NULL; }
    one[strlen("\"LFO 1 Wave Shape\" value=\"")] = two[strlen("\"LFO 2 Wave Shape\" value=\"")] = '6';
    memmove(at + strlen(wires), at + strlen(wire), strlen(at + strlen(wire)) + 1);
    memcpy(at, wires, strlen(wires));
    tropic *t = tropic_open(whole, strlen(whole), 48000, NULL, why, 256);
    free(whole);
    return t;
}

/* the two waves Equator 1 knows by number that the test needs: 0, the pulse (high, then low), and 1, a sine */
static short made_wave[2][2048];
static int find_wave(void *context, const char *id, tropic_table *out)
{
    (void) context;
    int w = strcmp(id, "0") == 0 ? 0 : strcmp(id, "1") == 0 ? 1 : -1;
    if (w < 0) return 0;
    for (int i = 0; i < 2048; ++i)
        made_wave[w][i] = w ? (short) lround(16384.0 * sin(2 * 3.141592653589793 * i / 2048.0)) : i < 1024 ? 16384 : -16384;
    out->samples = made_wave[w]; out->cycles = 1;
    return 1;
}

/* a made-up Equator 1 preset (another way of writing than Equator2's): oscillator 1 drives oscillator 2 when asked to, and
   is itself heard only where `heard` is 1; its envelope moves its own fine tuning by `fine`; `more` goes in as it is, the key goes down with `strike`. Plays key 57 for half a second into l and r (24000 frames) */
static int finger_press = 0, finger_up = 0;   /* for play_equator1: pressed this hard, let go (lift 127) at this frame */
static int press_frame = 0;   /* and pressed at this frame */
static int key_again = 0;   /* and let go 6000 frames before this one, to go down again at it */
static int play_equator1(int wave1, double pan1, int heard, double depth, int crusher, double level, double fine, const char *more, int strike, float *l, float *r)
{
    char text[4096], why[256];
    int n = snprintf(text, sizeof text,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<EQUATOR_PRESET version=\"1.9.4\" uuid=\"ca1e0c6efb415ad4b83dc3c8d1741a9e\" tags=\"\" description=\"\">\n"
        "<MODMATRIX>\n<CONNECTION source=\"Amp Envelope:0\" dest=\"Oscillator Level:0\" weight=\"1\" mapping=\"0\"/>\n"
        "<CONNECTION source=\"Amp Envelope:0\" dest=\"Oscillator Level:1\" weight=\"1\" mapping=\"0\"/>\n"
        "<CONNECTION source=\"Amp Envelope:0\" dest=\"Oscillator Fine:0\" weight=\"%g\" mapping=\"0\"/>\n%s"
        "<PARAM id=\"OSC 1Enabled\" value=\"1\"/>\n<PARAM id=\"OSC 1Waveform\" value=\"%d\"/>\n<PARAM id=\"OSC 1Level\" value=\"1\"/>\n"
        "<PARAM id=\"OSC 1Pan\" value=\"%g\"/>\n<PARAM id=\"OSC 1PulseWidth\" value=\"0.5\"/>\n"
        "<PARAM id=\"OSC 1Filter 1\" value=\"%d\"/>\n<PARAM id=\"OSC 1Filter 2\" value=\"0\"/>\n"
        "<PARAM id=\"OSC 2Enabled\" value=\"1\"/>\n<PARAM id=\"OSC 2Waveform\" value=\"1\"/>\n<PARAM id=\"OSC 2Level\" value=\"1\"/>\n"
        "<PARAM id=\"OSC 2Pan\" value=\"0\"/>\n<PARAM id=\"OSC 2Filter 1\" value=\"1\"/>\n<PARAM id=\"OSC 2Filter 2\" value=\"0\"/>\n"
        "<PARAM id=\"FMEnabled\" value=\"%d\"/>\n<PARAM id=\"FM Configuration\" value=\"0\"/>\n<PARAM id=\"FM Depth A\" value=\"%g\"/>\n"
        "<PARAM id=\"Input 1 to FX\" value=\"1\"/>\n<PARAM id=\"Output gain to FX\" value=\"1\"/>\n"
        "<PARAM id=\"BitcrusherEnabled\" value=\"%d\"/>\n<PARAM id=\"Bitcrusher Blend\" value=\"0\"/>\n<PARAM id=\"Bitcrusher Level\" value=\"%g\"/>\n"
        "<PARAM id=\"Amp EnvelopeSustain\" value=\"1\"/>\n<PARAM id=\"Amp EnvelopeLevel\" value=\"1\"/>\n<PARAM id=\"Preset Level\" value=\"0.5\"/>\n"
        "</EQUATOR_PRESET>\n", fine, more, wave1, pan1, heard, depth > 0, depth, crusher, level);
    tropic_assets host = {NULL, find_wave, NULL};
    tropic *t = tropic_open(text, (size_t) n, 48000, &host, why, sizeof why);
    CHECK(t != NULL, "a made-up Equator 1 preset opens (%s)", t ? "" : why);
    if (!t) return 0;
    tropic_note_on(t, 0, 2, 57, strike);
    if (finger_press) tropic_press(t, press_frame, 2, finger_press);
    if (finger_up) tropic_note_off(t, finger_up, 2, 57, 127);
    if (key_again) { tropic_note_off(t, key_again - 6000, 2, 57, 64); tropic_note_on(t, key_again, 2, 57, strike); }
    tropic_render(t, l, r, 24000);
    tropic_close(t);
    return 1;
}

/* the made-up preset whose press moves the chorus, as a grain delay instead: `time` its knob, `weight` what a full press
   adds to it; no dry sound, long grains, free of the tempo */
static tropic *open_grain_delay(const char *laws, const char *time, const char *weight, char why[256])
{
    size_t size = 0;
    char *text = slurp(laws, "fx moved/press on the chorus mix.equatorpreset", &size);
    if (!text) return NULL;
    char *whole = malloc(size + 4096), more[1024];
    memcpy(whole, text, size);
    whole[size] = 0;
    free(text);
    snprintf(more, sizeof more, "<PARAM id=\"Effect 1 Type\" value=\"7.0\"/><PARAM id=\"Effect 1 Grain Delay Time\" value=\"%s\"/>"
             "<PARAM id=\"Effect 1 Grain Delay Rate\" value=\"0.6\"/><PARAM id=\"Effect 1 Grain Delay Density\" value=\"0.8\"/>"
             "<PARAM id=\"Effect 1 Grain Delay Pitch\" value=\"0.5\"/><PARAM id=\"Effect 1 Grain Delay Dry\" value=\"0.0\"/>"
             "<PARAM id=\"Effect 1 Grain Delay Wet\" value=\"1.0\"/><PARAM id=\"Effect 1 Grain Delay Feedback\" value=\"0.0\"/>"
             "<PARAM id=\"Effect 1 Delay BPM Sync Enabled\" value=\"0.0\"/>", time);
    const char *from[2] = {"<PARAM id=\"Effect 1 Type\" value=\"4.0\"/>", "dest=\"Effect 1:16\" weight=\"1.0\""};
    char route[64];
    snprintf(route, sizeof route, "dest=\"Effect 1:33\" weight=\"%s\"", weight);
    const char *to[2] = {more, route};
    for (int i = 0; i < 2; ++i) {
        char *at = strstr(whole, from[i]);
        if (!at) { free(whole); snprintf(why, 256, "no %s", from[i]); return NULL; }
        memmove(at + strlen(to[i]), at + strlen(from[i]), strlen(at + strlen(from[i])) + 1);
        memcpy(at, to[i], strlen(to[i]));
    }
    tropic *t = tropic_open(whole, strlen(whole), 48000, NULL, why, 256);
    free(whole);
    return t;
}

/* how loud one pitch is in a stretch of sound */
static double pitch_level(const float *x, long n, double hz)
{
    double re = 0, im = 0;
    for (long i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * cos(2 * 3.141592653589793 * i / n), a = 2 * 3.141592653589793 * hz * i / 48000;
        re += w * x[i] * cos(a); im += w * x[i] * sin(a);
    }
    return 4 * sqrt(re * re + im * im) / n;
}

/* grains of the made-up noise that sounds from one share of its second to another, at its own speed on key 69: the left ear,
   to be freed */
static float *grains_of(const char *laws, double from, double to, const char *coarse, const char *settings, const char *version,
                        double seconds, long *n)
{
    const tropic_assets noise = {find_noise, NULL, NULL};
    char why[256] = "", type[900], file[64];
    float *l = NULL, *r = NULL;
    made_noise_from = (int) (44100 * from); made_noise_to = (int) (44100 * to);
    snprintf(type, sizeof type, "<PARAM id=\"Source 4 Type\" value=\"3.0\"/>%s", settings);
    snprintf(file, sizeof file, version ? "version=\"%s\"" : "<PARAM id=\"Source 4 Coarse\" value=\"%s\"/>", version ? version : coarse);
    tropic *t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", type,
                                   version ? "version=\"2.0.11\"" : "<PARAM id=\"Source 4 Coarse\" value=\"0.0\"/>", file, 48000, &noise, why);
    made_noise_from = 0; made_noise_to = 44100;
    CHECK(t != NULL, "the made-up grains open (%s)", t ? "" : why);
    if (!t) { *n = 0; return NULL; }
    tropic_note_on(t, 0, 2, 69, 127);
    *n = play(t, 48000, seconds, 256, &l, &r);
    tropic_close(t);
    free(r);
    return l;
}

/* the same grains, whole noise, with a wire in place of one the preset can spare and one more change (either may be NULL): both
   ears, to be freed */
static long wired_grains(const char *laws, const char *settings, const char *source, const char *dest, const char *weight,
                         const char *from, const char *to, double seconds, float **left, float **right)
{
    const tropic_assets noise = {find_noise, NULL, NULL};
    char why[256] = "", type[900], wire[160];
    const char *spare = "<CONNECTION source=\"Glidetracking:0\" dest=\"Source 5:1\" weight=\"1.0\">";
    *left = *right = NULL;
    snprintf(type, sizeof type, "<PARAM id=\"Source 4 Type\" value=\"3.0\"/>%s", settings);
    snprintf(wire, sizeof wire, "<CONNECTION source=\"%s\" dest=\"%s\" weight=\"%s\">", source ? source : "", dest ? dest : "", weight ? weight : "");
    third_from = from; third_to = to;
    tropic *t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", type,
                                   spare, source ? wire : spare, 48000, &noise, why);
    third_from = third_to = NULL;
    CHECK(t != NULL, "the made-up wired grains open (%s)", t ? "" : why);
    if (!t) return 0;
    tropic_note_on(t, 0, 2, 69, 127);
    const long n = play(t, 48000, seconds, 256, left, right);
    tropic_close(t);
    return n;
}

/* a grain a second of the made-up sample whose pitch may move, with one wire to it: the mean length of a half wave between two
   frames, or 0 */
static double half_wave(const float *x, long from, long to)
{
    double first = -1, last = -1;
    int count = 0;
    for (long i = from + 1; i < to; ++i) {
        if (!((x[i - 1] < 0 && x[i] >= 0) || (x[i - 1] > 0 && x[i] <= 0)) || fabs(x[i] - x[i - 1]) < 1e-5) continue;
        last = i - 1 + x[i - 1] / (double)(x[i - 1] - x[i]);
        if (first < 0) first = last; else ++count;
    }
    return count ? (last - first) / count : 0;
}

/* what is left of one sound after another is taken from it, as a share of it, over n frames */
static double left_over(const float *x, const float *y, long n)
{
    double off = 0, all = 0;
    for (long i = 0; i < n; ++i) { off += ((double) x[i] - y[i]) * ((double) x[i] - y[i]); all += (double) x[i] * x[i]; }
    return all > 0 ? sqrt(off / all) : 99;
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "face_test LAWS (the folder eq2laws.py wrote)\n"); return 2; }
    const char *laws = argv[1];
    char why[256];
    float *l, *r;

    /* refusals: nothing, and text that is no preset */
    CHECK(tropic_open(NULL, 0, 48000, NULL, why, sizeof why) == NULL && why[0], "no text is refused (%s)", why);
    CHECK(tropic_open("hello", 5, 48000, NULL, why, sizeof why) == NULL && why[0], "text that is no preset is refused (%s)", why);

    /* a sine: the key's pitch, the event at its frame, silence after the release */
    tropic *t = open_made(laws, "wave/sine.equatorpreset", 48000, NULL, why);
    CHECK(t != NULL, "the made-up sine opens (%s)", t ? "" : why);
    if (!t) return 1;
    tropic_bend(t, 0, 2, 8192);
    tropic_note_on(t, 100, 2, 69, 127);
    tropic_note_off(t, 48000, 2, 69, 64);
    long n = play(t, 48000, 2.0, 256, &l, &r);
    long first = -1;
    for (long i = 0; i < n; ++i) if (fabsf(l[i]) > 1e-6f) { first = i; break; }
    CHECK(first >= 100 && first < 100 + 64, "the note starts at its frame (asked 100, first sound %ld)", first);
    double hz = pitch(l + 9600, 24000, 48000);
    CHECK(fabs(hz - 440.0) < 0.5, "key 69 plays 440 Hz (%.3f)", hz);
    CHECK(rms(l + 9600, 24000) > 0.01, "it is heard (rms %.4f)", rms(l + 9600, 24000));
    CHECK(rms(l + 72000, 24000) < 1e-4, "silent after the release (rms %.2g)", rms(l + 72000, 24000));
    double sine_level = rms(l + 9600, 24000);
    free(l); free(r);

    /* a bend of +2 semitones (the preset's range is 48) */
    tropic_bend(t, 0, 2, 8192 + (int) lround(2.0 / 48.0 * 8192));
    tropic_note_on(t, 0, 2, 69, 127);
    n = play(t, 48000, 1.0, 256, &l, &r);
    hz = pitch(l + 9600, 24000, 48000);
    CHECK(fabs(hz / 440.0 - pow(2, 2 / 12.0)) < 0.003, "a bend of +2 semitones plays %.2f Hz (%.2f)", 440.0 * pow(2, 2 / 12.0), hz);
    tropic_note_off(t, 0, 2, 69, 64);
    tropic_bend(t, 0, 2, 8192);
    free(l); free(r);
    l = calloc(48000, sizeof(float)); r = calloc(48000, sizeof(float));
    tropic_render(t, l, r, 48000);

    /* the queue: a full queue drops what comes after, and rendering goes on */
    int taken = 0;
    for (int i = 0; i < 1100; ++i) taken += tropic_press(t, i, 2, i % 128);
    CHECK(taken == 960, "the queue takes 960 events and drops the rest (%d taken)", taken);
    CHECK(tropic_note_off(t, 1100, 2, 69, 64) == 1, "and still takes a note's end");
    tropic_render(t, l, r, 2048);
    CHECK(!tropic_failed(t), "a full queue renders");

    /* no allocation while playing: notes, presses, slides, bends, macros, eight notes at once */
    long before = tropic_test_allocations();
    for (int k = 0; k < 8; ++k) tropic_note_on(t, 10 * k, 2 + k, 48 + 3 * k, 100);
    for (int b = 0; b < 180; ++b) {
        for (int k = 0; k < 8; ++k) { tropic_press(t, 0, 2 + k, (b * 3 + k) % 128); tropic_cc(t, 0, 2 + k, 74, (b + 9 * k) % 128); }
        tropic_bend(t, 0, 2, 8192 + (b % 64) * 16);
        tropic_macro(t, 1 + b % 5, (float) (b % 100) / 100.0f);
        tropic_render(t, l, r, 256);
    }
    for (int k = 0; k < 8; ++k) tropic_note_off(t, 0, 2 + k, 48 + 3 * k, 64);
    for (int b = 0; b < 40; ++b) tropic_render(t, l, r, 256);
    long during = tropic_test_allocations() - before;
    CHECK(during == 0, "rendering and events allocate nothing (%ld allocations)", during);
    free(l); free(r);
    tropic_close(t);

    /* mono: a second key held over the first. Legato hands the held note's voice to it, so one note sounds, at the new
       key's pitch and as loud as one; retrigger cuts the first and starts the second afresh */
    for (int mode = 1; mode <= 2; ++mode) {
        char to[64];
        snprintf(to, sizeof to, "id=\"Voice Mode\" value=\"%d.0\"", mode);
        t = open_changed(laws, "wave/sine.equatorpreset", "id=\"Voice Mode\" value=\"0.0\"", to, 48000, NULL, why);
        CHECK(t != NULL, "the made-up sine opens as mono %s (%s)", mode == 1 ? "retrigger" : "legato", t ? "" : why);
        if (!t) continue;
        tropic_bend(t, 0, 2, 8192);
        tropic_bend(t, 0, 3, 8192);
        tropic_note_on(t, 0, 2, 69, 127);
        tropic_note_on(t, 24000, 3, 81, 127);
        n = play(t, 48000, 1.5, 256, &l, &r);
        hz = pitch(l + 36000, 24000, 48000);
        double gain = 20 * log10(rms(l + 36000, 24000) / sine_level);
        CHECK(fabs(hz - 880.0) < 1.0 && fabs(gain) < 0.1, "mono %s: the second key sounds alone, at %.2f Hz and %+.2f dB",
              mode == 1 ? "retrigger" : "legato", hz, gain);
        free(l); free(r);
        tropic_close(t);
    }

    /* legato and key tracking: once the held voice moves to a new key, what follows the key reads that key, so the
       moved note is as loud as the new key played alone */
    {
        double moved = 0, alone = 0;
        for (int pass = 0; pass < 2; ++pass) {
            t = open_changed(laws, "keytrack/kind 0 on the level.equatorpreset", "id=\"Voice Mode\" value=\"0.0\"",
                             "id=\"Voice Mode\" value=\"2.0\"", 48000, NULL, why);
            CHECK(t != NULL, "the made-up key-tracked sine opens as mono legato (%s)", t ? "" : why);
            if (!t) break;
            tropic_bend(t, 0, 2, 8192);
            tropic_bend(t, 0, 3, 8192);
            if (pass == 0) tropic_note_on(t, 0, 2, 48, 127);
            tropic_note_on(t, pass == 0 ? 24000 : 0, 3, 84, 127);
            n = play(t, 48000, 1.5, 256, &l, &r);
            if (pass == 0) moved = rms(l + 36000, 24000); else alone = rms(l + 12000, 24000);
            free(l); free(r);
            tropic_close(t);
        }
        CHECK(moved > 0 && alone > 0 && fabs(20 * log10(moved / alone)) < 0.1,
              "legato: a key-tracked level follows the new key (%+.2f dB from the key alone)", 20 * log10(moved / alone));
    }

    /* mono: letting go of the key that sounds while an older one is still held goes back to that one, legato moving the
       voice there and retrigger starting it afresh, at its pitch and as loud as one note */
    for (int mode = 1; mode <= 2; ++mode) {
        char to[64];
        snprintf(to, sizeof to, "id=\"Voice Mode\" value=\"%d.0\"", mode);
        t = open_changed(laws, "wave/sine.equatorpreset", "id=\"Voice Mode\" value=\"0.0\"", to, 48000, NULL, why);
        CHECK(t != NULL, "the made-up sine opens as mono %s again (%s)", mode == 1 ? "retrigger" : "legato", t ? "" : why);
        if (!t) continue;
        tropic_bend(t, 0, 2, 8192);
        tropic_bend(t, 0, 3, 8192);
        tropic_note_on(t, 0, 2, 69, 127);
        tropic_note_on(t, 24000, 3, 81, 127);
        tropic_note_off(t, 48000, 3, 81, 64);
        n = play(t, 48000, 2.0, 256, &l, &r);
        hz = pitch(l + 60000, 24000, 48000);
        double gain = 20 * log10(rms(l + 60000, 24000) / sine_level);
        CHECK(fabs(hz - 440.0) < 1.0 && fabs(gain) < 0.1,
              "mono %s: letting go of the second key goes back to the first, still held (%.2f Hz, %+.2f dB)",
              mode == 1 ? "retrigger" : "legato", hz, gain);
        free(l); free(r);
        tropic_close(t);
    }

    /* key tracking's Limit MAX on the first output caps the amp envelope's route by the key's curve (1 at the bottom,
       0.5 in the middle, 0.25 at the top, the key read out of 127): held at full, each key sounds at the curve's
       height against the same sound with the cap's route at weight 0 */
    {
        const int keys[3] = {36, 60, 96};
        const double curve[3] = {1.0 - 0.5 * (36.0 / 127.0) / 0.5, 1.0 - 0.5 * (60.0 / 127.0) / 0.5,
                                 0.5 - 0.25 * (96.0 / 127.0 - 0.5) / 0.5};
        for (int k = 0; k < 3; ++k) {
            double level[2] = {0, 0};
            for (int capped = 0; capped < 2; ++capped) {
                t = open_changed(laws, "keytrack/kind 2 on the output, falling.equatorpreset",
                                 "source=\"Keytracking 1:0\" dest=\"Output Mixer Gain:0\" weight=\"1.0\"",
                                 capped ? "source=\"Keytracking 1:0\" dest=\"Output Mixer Gain:0\" weight=\"1.0\""
                                        : "source=\"Keytracking 1:0\" dest=\"Output Mixer Gain:0\" weight=\"0.0\"",
                                 48000, NULL, why);
                CHECK(t != NULL, "the made-up output opens %s for key %d (%s)", capped ? "capped" : "uncapped", keys[k],
                      t ? "" : why);
                if (!t) break;
                tropic_bend(t, 0, 2, 8192);
                tropic_note_on(t, 0, 2, keys[k], 127);
                n = play(t, 48000, 1.0, 256, &l, &r);
                level[capped] = rms(l + 24000, 24000);
                free(l); free(r);
                tropic_close(t);
            }
            const double gain = level[0] > 0 && level[1] > 0 ? 20 * log10(level[1] / level[0]) : 0;
            CHECK(fabs(gain - 20 * log10(curve[k])) < 0.05,
                  "key tracking's cap on an output: key %d at %+.2f dB, as its curve's %.3f says (%+.2f)", keys[k], gain,
                  curve[k], 20 * log10(curve[k]));
        }
    }

    /* Octave Shift and Transpose move the key itself, not only the pitch: a key-tracked sine set an octave down and
       played at key 72, or moved up 7 and played at key 53, is key 60 of the sine as it is, in pitch and in level */
    {
        const char *from[2] = {"id=\"Octave Shift\" value=\"0\"", "id=\"Transpose\" value=\"0.0\""};
        const char *to[2] = {"id=\"Octave Shift\" value=\"-1\"", "id=\"Transpose\" value=\"7.0\""};
        const int played[2] = {72, 53};
        double plain_hz = 0, plain_level = 0;
        for (int s = -1; s < 2; ++s) {
            t = s < 0 ? open_made(laws, "keytrack/kind 0 on the level.equatorpreset", 48000, NULL, why)
                      : open_changed(laws, "keytrack/kind 0 on the level.equatorpreset", from[s], to[s], 48000, NULL, why);
            CHECK(t != NULL, "the made-up key-tracked sine opens%s (%s)", s < 0 ? "" : s == 0 ? " an octave down" : " moved up 7",
                  t ? "" : why);
            if (!t) break;
            tropic_bend(t, 0, 2, 8192);
            tropic_note_on(t, 0, 2, s < 0 ? 60 : played[s], 127);
            n = play(t, 48000, 1.0, 256, &l, &r);
            hz = pitch(l + 12000, 24000, 48000);
            const double level = rms(l + 12000, 24000);
            free(l); free(r);
            tropic_close(t);
            if (s < 0) { plain_hz = hz; plain_level = level; continue; }
            const double gain = level > 0 && plain_level > 0 ? 20 * log10(level / plain_level) : 99;
            CHECK(fabs(hz - plain_hz) < 0.1 && fabs(gain) < 0.01, "%s: key %d plays key 60 (%.2f Hz against %.2f, %+.3f dB)",
                  s == 0 ? "Octave Shift -1" : "Transpose 7", played[s], hz, plain_hz, gain);
        }
    }

    /* the bitcrusher's Level turns the whole sound down, the uncrushed part too (fixes.py, "the bitcrusher's level"): Studio
       Player at mix 0 and Level 0.2 is 19.4 dB under Level 1 */
    {
        const char *with_fx = "fx chorus/dry  wet 0.5.equatorpreset";
        const char *type_from = "id=\"Effect 1 Type\" value=\"4.0\"/>";
        const char *type_to[2] = {
            "id=\"Effect 1 Type\" value=\"1.0\"/><PARAM id=\"Effect 1 Bitcrusher Dry / Wet\" value=\"0.0\"/><PARAM id=\"Effect 1 Bitcrusher Level\" value=\"1.0\"/>",
            "id=\"Effect 1 Type\" value=\"1.0\"/><PARAM id=\"Effect 1 Bitcrusher Dry / Wet\" value=\"0.0\"/><PARAM id=\"Effect 1 Bitcrusher Level\" value=\"0.2\"/>"};
        double power[2] = {0, 0};
        for (int m = 0; m < 2; ++m) {
            t = open_changed(laws, with_fx, type_from, type_to[m], 48000, NULL, why);
            CHECK(t != NULL, "the made-up bitcrusher opens at Level %s (%s)", m ? "0.2" : "1", t ? "" : why);
            if (!t) break;
            float *l = NULL, *r = NULL;
            tropic_note_on(t, 0, 2, 48, 127);
            n = play(t, 48000, 1.0, 256, &l, &r);
            tropic_close(t);
            for (long i = 12000; i < n; ++i) power[m] += (double) l[i] * l[i] + (double) r[i] * r[i];
            free(l); free(r);
        }
        const double down = power[0] > 0 && power[1] > 0 ? 10 * log10(power[1] / power[0]) : 0;
        CHECK(fabs(down + 19.4) < 0.3, "the bitcrusher's Level at 0.2 turns the uncrushed sound down 19.4 dB (%.1f dB)", down);
    }

    /* the bitcrusher's Tone (fixes.py, "the bitcrusher's tone"): with nothing crushed, what comes out is what goes in put
       through the loop written out here, whose step is ROLI's */
    for (int way = 0; way < 3; ++way) {
        static const char *const knob[3] = {"0.5", "0.8", "1.0"};
        const double w = 2 * 3.141592653589793 * 200 * pow(75, atof(knob[way])) / 48000;
        const double f = way == 2 ? 1.261367 : w * (0.94374872 + w * (0.06500696 + w * (-0.0909565 + w * (0.04596245 + w * (-0.02832556 + w * 0.00691689)))));
        float *heard[2] = {NULL, NULL};
        for (int wet = 0; wet < 2; ++wet) {
            char to[512];
            snprintf(to, sizeof to, "id=\"Effect 1 Type\" value=\"1.0\"/><PARAM id=\"Effect 1 Bitcrusher Dry / Wet\" value=\"%d.0\"/>"
                     "<PARAM id=\"Effect 1 Bitcrusher Level\" value=\"1.0\"/><PARAM id=\"Effect 1 Bitcrusher Drive\" value=\"0.0\"/>"
                     "<PARAM id=\"Effect 1 Bitcrusher Crush\" value=\"0.0\"/><PARAM id=\"Effect 1 Bitcrusher Reduce\" value=\"0.0\"/>"
                     "<PARAM id=\"Effect 1 Bitcrusher Tone\" value=\"%s\"/>", wet, knob[way]);
            float *r = NULL;
            t = open_changed(laws, "fx moved/press on the chorus mix.equatorpreset", "id=\"Effect 1 Type\" value=\"4.0\"/>", to, 48000, NULL, why);
            CHECK(t != NULL, "the made-up bitcrusher opens at Tone %s (%s)", knob[way], t ? "" : why);
            if (!t) break;
            tropic_note_on(t, 0, 2, 110, 40);
            n = play(t, 48000, 1.0, 256, &heard[wet], &r);
            tropic_close(t);
            free(r);
        }
        if (heard[0] && heard[1]) {
            double low = 0, band = 0, left = 0, all = 0;
            for (long i = 0; i < n; ++i) {
                low += f * band;
                band += f * (heard[0][i] - low - 0.67 * band);
                if (i >= 24000) { left += (heard[1][i] - low) * (heard[1][i] - low); all += low * low; }
            }
            CHECK(all > 0 && sqrt(left / all) < 0.02, "the bitcrusher's Tone at %s is Studio's (%.5f of it left over)", knob[way], sqrt(left / all));
        }
        free(heard[0]); free(heard[1]);
    }

    /* grains that pick their sample by number (fixes.py, "grains: a sample by number" and "grains: a stereo sample's
       sides"): the number counts the samples the hardest note reaches, so 0 is the second of these two even for a soft
       note; and at Stereo Width 1 a sample that sounds on the left alone is heard on the left alone */
    {
        const tropic_assets two = {find_two, NULL, NULL};
        t = open_changed(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>",
                         "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular Note or Index\" value=\"1.0\"/>"
                         "<PARAM id=\"Source 4 Granular Sampler Index\" value=\"0.0\"/><PARAM id=\"Source 4 Granular Stereo Width\" value=\"1.0\"/>",
                         48000, &two, why);
        CHECK(t != NULL, "the made-up grains open (%s)", t ? "" : why);
        if (t) {
            float *l = NULL, *r = NULL;
            tropic_note_on(t, 0, 2, 69, 60);
            n = play(t, 48000, 1.0, 256, &l, &r);
            tropic_close(t);
            CHECK(rms(l, n) > 0.001, "a soft note's grains read the hardest note's sample by number (%.4f)", rms(l, n));
            CHECK(rms(r, n) < 0.001 * rms(l, n), "a sample on the left alone stays there at Stereo Width 1 (%.4f on the right)", rms(r, n));
            free(l); free(r);
        }
        /* a collection (fixes.py, "grains: a collection by number"): picked by number, the sample on key 90 plays as recorded
           under key 60 and an octave up under key 72; with the switch off the key picks, though something is wired to the number */
        for (int way = 0; way < 3; ++way) {
            const tropic_assets collection = {find_collection, NULL, NULL};
            char to[640];
            snprintf(to, sizeof to, "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular Note or Index\" value=\"%d.0\"/>"
                     "<PARAM id=\"Source 4 Granular Sampler Index\" value=\"1.0\"/><PARAM id=\"Source 4 Granular Grain Size\" value=\"1.0\"/>", way < 2);
            t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", to,
                                   "dest=\"Source 5:1\"", "dest=\"Source 4:23\"", 48000, &collection, why);
            CHECK(t != NULL, "the made-up collection opens (%s)", t ? "" : why);
            if (!t) break;
            float *l = NULL, *r = NULL;
            tropic_note_on(t, 0, 2, way == 1 ? 72 : 60, 127);
            n = play(t, 48000, 1.0, 256, &l, &r);
            tropic_close(t);
            const double hz = way == 0 ? 440 : way == 1 ? 880 : 660, there = pitch_level(l, n, hz), all = rms(l, n);
            CHECK(all > 0.001 && there > 0.5 * all, "a collection's sample sounds at %.0f Hz (%.4f of %.4f)", hz, there, all);
            free(l); free(r);
        }
        /* halfway between two samples it is the even one, the first of these two (fixes.py, "a sample halfway between two") */
        {
            const tropic_assets collection = {find_collection, NULL, NULL};
            t = open_changed(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>",
                             "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular Note or Index\" value=\"1.0\"/>"
                             "<PARAM id=\"Source 4 Granular Sampler Index\" value=\"0.5\"/><PARAM id=\"Source 4 Granular Grain Size\" value=\"1.0\"/>",
                             48000, &collection, why);
            CHECK(t != NULL, "a number halfway opens (%s)", t ? "" : why);
            if (t) {
                float *l = NULL, *r = NULL;
                tropic_note_on(t, 0, 2, 60, 127);
                play(t, 48000, 0.5, 256, &l, &r);
                tropic_close(t);
                const double second = pitch_level(l, 9600, 440), first = pitch_level(l, 9600, 660);
                CHECK(first > 0.0001 && first > 10 * second, "halfway between two samples is the even one (%.4f, and %.4f of the other)", first, second);
                free(l); free(r);
            }
        }
        /* a multi-mod's shape with two points on its left edge starts at the second (fixes.py, "a multi-mod starts at its last
           point on the edge"): a grain that picks its sample as the note begins takes the one the second point asks for */
        {
            const tropic_assets collection = {find_collection, NULL, NULL};
            third_from = "<NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/>\n      <NODE x=\"0.5\" y=\"1.0\" coef=\"0.0\"/>\n      <NODE x=\"1.0\" y=\"0.0\"/>";
            third_to = "<NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/>\n      <NODE x=\"0.0\" y=\"1.0\" coef=\"0.0\"/>\n      <NODE x=\"1.0\" y=\"1.0\"/>";
            t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>",
                                   "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular Note or Index\" value=\"1.0\"/>"
                                   "<PARAM id=\"Source 4 Granular Sampler Index\" value=\"0.1\"/><PARAM id=\"Source 4 Granular Grain Size\" value=\"1.0\"/>",
                                   "source=\"Glidetracking:0\" dest=\"Source 5:1\"", "source=\"Multi-mod 1:0\" dest=\"Source 4:23\"", 48000, &collection, why);
            third_from = third_to = NULL;
            CHECK(t != NULL, "a shape with two points on its edge opens (%s)", t ? "" : why);
            if (t) {
                float *l = NULL, *r = NULL;
                play(t, 48000, 0.1, 256, &l, &r);   /* it runs free: from before the note */
                free(l); free(r);
                tropic_note_on(t, 0, 2, 60, 127);
                play(t, 48000, 0.5, 256, &l, &r);
                tropic_close(t);
                const double second = pitch_level(l, 9600, 440), first = pitch_level(l, 9600, 660);
                CHECK(second > 0.0001 && second > 10 * first, "a multi-mod starts at the last point on its edge (%.4f, and %.4f of the first one's)", second, first);
                free(l); free(r);
            }
        }
        /* what is wired to a source's fine tuning adds 99 cents by its weight, past the knob's own end too, and to its pan as
           far as the pan's own knob: a macro at the top through a quarter, through two, and through 0.4 on the pan */
        for (int way = 0; way < 3; ++way) {
            const tropic_assets made = {find_made, NULL, NULL};
            t = open_changed(laws, "sampler/key 66.equatorpreset", "<CONNECTION source=\"Glidetracking:0\" dest=\"Source 5:1\" weight=\"1.0\">",
                             way == 0 ? "<CONNECTION source=\"Macro:0\" dest=\"Source 4:2\" weight=\"0.25\">"
                             : way == 1 ? "<CONNECTION source=\"Macro:0\" dest=\"Source 4:2\" weight=\"2.0\">"
                             : "<CONNECTION source=\"Macro:0\" dest=\"Source 4:3\" weight=\"0.4\">", 48000, &made, why);
            CHECK(t != NULL, "a macro wired to the fine tuning opens (%s)", t ? "" : why);
            if (!t) break;
            float *l = NULL, *r = NULL;
            tropic_macro(t, 1, 1.0f);
            tropic_note_on(t, 0, 2, 69, 127);
            n = play(t, 48000, 1.0, 256, &l, &r);
            tropic_close(t);
            if (way < 2) {
                const double cents = way ? 198 : 24.75, there = pitch_level(l, n, 440 * pow(2, cents / 1200)), all = rms(l, n);
                CHECK(all > 0.001 && there > 1.2 * all, "a macro moves the fine tuning by %.0f cents (%.4f of %.4f)", cents, there, all);
            } else {
                const double side = rms(r, n) / rms(l, n);
                CHECK(fabs(20 * log10(side / tan(1.4 * 3.141592653589793 / 4))) < 0.2, "a macro moves the pan by 0.4 (right over left %.3f)", side);
            }
            free(l); free(r);
        }
        /* with nothing wired to Strike a sample, grains and noise are as loud struck soft as struck hard */
        for (int type = 1; type < 4; ++type) {
        const tropic_assets made = {find_made, NULL, NULL};
            char to[128];
            double loud[2] = {0, 0};
            snprintf(to, sizeof to, "<PARAM id=\"Source 4 Type\" value=\"%d.0\"/>", type);
            for (int hard = 0; hard < 2; ++hard) {
                t = open_changed(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", to, 48000, &made, why);
                CHECK(t != NULL, "the made-up source of kind %d opens (%s)", type, t ? "" : why);
                if (!t) break;
                float *l = NULL, *r = NULL;
                tropic_note_on(t, 0, 2, 69, hard ? 127 : 40);
                n = play(t, 48000, 1.0, 256, &l, &r);
                tropic_close(t);
                loud[hard] = rms(l, n);
                free(l); free(r);
            }
            CHECK(loud[0] > 0.001 && fabs(20 * log10(loud[0] / loud[1])) < 0.3, "kind %d is as loud struck soft (%.4f and %.4f)", type, loud[0], loud[1]);
        }
        /* a grain's random start (fixes.py, "grains: a random start only goes forward"): never before the position, and as
           far as the depth's share of what is left. The sample is silent from 0.45 on: from 0.5 nothing sounds, from 0.3
           some grains do */
        {
            const tropic_assets noise = {find_noise, NULL, NULL};
            double loud[2] = {0, 0}, level[2] = {0, 0}, apart[2] = {0, 0}, alike[2] = {0, 0};
            made_noise_to = 44100 * 45 / 100;
            for (int s = 0; s < 2; ++s) {
                char to[640];
                snprintf(to, sizeof to, "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular Position\" value=\"%s\"/>"
                         "<PARAM id=\"Source 4 Granular Start Position Random Depth\" value=\"1.0\"/><PARAM id=\"Source 4 Granular Rate\" value=\"0.3\"/>"
                         "<PARAM id=\"Source 4 Granular Grain Size\" value=\"0.05\"/>", s ? "0.3" : "0.5");
                t = open_changed(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", to, 48000, &noise, why);
                CHECK(t != NULL, "the made-up scattered grains open (%s)", t ? "" : why);
                if (!t) break;
                float *l = NULL, *r = NULL;
                tropic_note_on(t, 0, 2, 69, 127);
                n = play(t, 48000, 3.0, 256, &l, &r);
                tropic_close(t);
                loud[s] = rms(l, n) + rms(r, n);
                free(l); free(r);
            }
            CHECK(loud[0] < 1e-6 && loud[1] > 0.001, "a grain's random start is never before its position (%.6f, %.4f from an earlier one)", loud[0], loud[1]);
            /* a pair at a time (fixes.py, "grains: a pair at a time"): one grain for each ear, from a place of its own. At
               Stereo Width 1 each is heard in its ear, at 0 both in both at half strength, which noise adds up to 3 dB less */
            made_noise_to = 44100;
            for (int s = 0; s < 2; ++s) {
                char to[640];
                snprintf(to, sizeof to, "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular Stereo Width\" value=\"%d.0\"/>"
                         "<PARAM id=\"Source 4 Granular Start Position Random Depth\" value=\"1.0\"/><PARAM id=\"Source 4 Granular Rate\" value=\"0.3\"/>"
                         "<PARAM id=\"Source 4 Granular Grain Size\" value=\"0.05\"/>", s);
                t = open_changed(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", to, 48000, &noise, why);
                CHECK(t != NULL, "the made-up pairs of grains open (%s)", t ? "" : why);
                if (!t) break;
                float *l = NULL, *r = NULL;
                tropic_note_on(t, 0, 2, 69, 127);
                n = play(t, 48000, 3.0, 256, &l, &r);
                tropic_close(t);
                double ll = 0, rr = 0, lr = 0;
                for (long i = 0; i < n; ++i) { ll += (double) l[i] * l[i]; rr += (double) r[i] * r[i]; lr += (double) l[i] * r[i]; }
                level[s] = sqrt((ll + rr) / 2 / n); apart[s] = fabs(10 * log10(ll / rr)); alike[s] = lr / sqrt(ll * rr);
                free(l); free(r);
            }
            CHECK(alike[0] > 0.9999 && fabs(alike[1]) < 0.1 && apart[1] < 1, "a pair of grains is alike in both ears at Stereo Width 0 and apart at 1 (%.4f, %.4f)", alike[0], alike[1]);
            CHECK(level[1] > 1e-3 && fabs(20 * log10(level[0] / level[1]) + 3) < 0.4, "a pair of grains mixed is 3 dB down (%.2f dB)", 20 * log10(level[0] / level[1]));
        }
        /* where a grain lies (fixes.py, "grains: placed at natural speed"). One grain a second, 0.418 s long: at Position 1 it
           starts at 0.582 of the sample an octave up too, and a backward one at Position 0 starts at 0.418 an octave down */
        {
#define GRAIN(at, size, rate, way, scan) "<PARAM id=\"Source 4 Granular Position\" value=\"" at "\"/>" \
    "<PARAM id=\"Source 4 Granular Start Position Random Depth\" value=\"0.0\"/><PARAM id=\"Source 4 Granular Grain Tilt\" value=\"0.0\"/>" \
    "<PARAM id=\"Source 4 Granular Grain Shape\" value=\"0.5\"/><PARAM id=\"Source 4 Granular Pitch Random Depth\" value=\"0.0\"/>" \
    "<PARAM id=\"Source 4 Granular Grain Size\" value=\"" size "\"/><PARAM id=\"Source 4 Granular Rate\" value=\"" rate "\"/>" \
    "<PARAM id=\"Source 4 Granular Grain Direction\" value=\"" way "\"/><PARAM id=\"Source 4 Granular Scan Rate\" value=\"" scan "\"/>"
            long n1 = 0, n2 = 0;
            float *x = grains_of(laws, 0, .5, "0.25", GRAIN("1.0", "0.02", "0.0", "1.0", "0.5"), NULL, .5, &n1);
            float *y = grains_of(laws, .5, 1, "0.25", GRAIN("1.0", "0.02", "0.0", "1.0", "0.5"), NULL, .5, &n2);
            if (x && y) CHECK(rms(x, n1) < 1e-6 && rms(y, n2) > .001, "a grain an octave up starts where one at its own speed does (%.6f, %.4f)", rms(x, n1), rms(y, n2));
            free(x); free(y);
            x = grains_of(laws, .25, 1, "-0.25", GRAIN("0.0", "0.02", "0.0", "0.0", "0.5"), NULL, .5, &n1);
            if (x) CHECK(rms(x + 2400, 9600) > .001, "a backward grain an octave down starts a whole grain on (%.4f)", rms(x + 2400, 9600));
            free(x);
            /* no longer than the sample: at a size of 16 s the ramp still falls to nothing within the sample's one second */
            x = grains_of(laws, 0, 1, "0.0", GRAIN("0.0", "1.0", "0.0", "1.0", "0.5"), NULL, 1, &n1);
            if (x) CHECK(rms(x + 4800, 2400) > .001 && rms(x + 43200, 2400) < .2 * rms(x + 4800, 2400), "a grain is no longer than its sample (%.4f, then %.4f)", rms(x + 4800, 2400), rms(x + 43200, 2400));
            free(x);
            /* but it leaves a thousandth of the sample, in which its position still counts (fixes.py, "the longest grain leaves a
               thousandth"): at Position 1 it starts 0.001 s on, 48 frames here */
            x = grains_of(laws, 0, 1, "0.0", GRAIN("0.0", "1.0", "0.0", "1.0", "0.5"), NULL, 1, &n1);
            y = grains_of(laws, 0, 1, "0.0", GRAIN("1.0", "1.0", "0.0", "1.0", "0.5"), NULL, 1, &n2);
            if (x && y) CHECK(left_over(y + 4800, x + 4848, 9600) < .1, "the longest grain leaves a thousandth of its sample (%.3f left over)", left_over(y + 4800, x + 4848, 9600));
            free(x); free(y);
            /* a grain that comes to the sample's end stops there, its window as long as ever (fixes.py, "grains: Scan and the
               sample's end"): two octaves up it gets there a quarter of the way down the ramp */
            x = grains_of(laws, 0, 1, "0.5", GRAIN("1.0", "0.02", "0.0", "1.0", "0.5"), NULL, .4, &n1);
            if (x) CHECK(rms(x + 4080, 720) > .6 * rms(x + 480, 720) && rms(x + 5520, 4800) < 1e-6, "a grain stops at the sample's end at the strength it had (%.4f, %.4f, then %.6f)", rms(x + 480, 720), rms(x + 4080, 720), rms(x + 5520, 4800));
            free(x);
            /* Scan goes round in the room a grain has to start in: with grains half the sample long none starts in the second
               half, so its last twentieth is heard only at the foot of the ramp */
            x = grains_of(laws, .95, 1, "0.0", GRAIN("0.0", "0.305", "0.09", "1.0", "1.0"), NULL, 2, &n1);
            y = grains_of(laws, 0, 1, "0.0", GRAIN("0.0", "0.305", "0.09", "1.0", "1.0"), NULL, 2, &n2);
            if (x && y) {
                double most = 0;
                for (long i = 0; i + 480 <= n1; i += 480) if (rms(x + i, 480) > most) most = rms(x + i, 480);
                CHECK(most < .15 * rms(y, n2), "Scan goes round in the room a grain has (%.4f of %.4f)", most, rms(y, n2));
            }
            free(x); free(y);
            /* with Scan going back a random start goes back from the position (fixes.py, "grains: a random start goes with
               Scan"): the first two lie at 0.08 and 0.06 of the sample then, and at 0.50 and 0.52 with Scan at rest */
            for (int back = 0; back < 2; ++back) {
                const char *const settings[2] = {
                    GRAIN("0.5", "0.02", "0.0", "1.0", "0.5") "<PARAM id=\"Source 4 Granular Stereo Width\" value=\"1.0\"/>",
                    GRAIN("0.5", "0.02", "0.0", "1.0", "0.4999") "<PARAM id=\"Source 4 Granular Stereo Width\" value=\"1.0\"/>"};
                char scattered[900], *depth;
                snprintf(scattered, sizeof scattered, "%s", settings[back]);
                depth = strstr(scattered, "Random Depth\" value=\"0.0");
                depth[strlen("Random Depth\" value=\"")] = '1';
                x = grains_of(laws, 0, .45, "0.0", scattered, NULL, .4, &n1);
                if (x) CHECK(back ? rms(x + 960, 9600) > .001 : rms(x + 960, 9600) < 1e-6, "a random start goes %s (%.6f)", back ? "back with Scan" : "forward with Scan at rest", rms(x + 960, 9600));
                free(x);
            }
            /* before 2.0.10 the position counts double, up to the end (fixes.py, "the older presets' grain position") */
            const char *const older[4] = {"2.0.6", "2.0.7", "2.0.8", "2.0.9"};
            y = grains_of(laws, 0, 1, "0.0", GRAIN("0.6", "0.02", "0.0", "1.0", "0.5"), NULL, .5, &n2);
            for (int v = 0; v < 4; ++v) {
                x = grains_of(laws, 0, 1, "0.0", GRAIN("0.3", "0.02", "0.0", "1.0", "0.5"), older[v], .5, &n1);
                if (x && y) CHECK(rms(y, n2) > .001 && n1 == n2 && memcmp(x, y, sizeof *x * (size_t) n1) == 0, "a preset of %s has its grains at twice the position", older[v]);
                free(x);
            }
            free(y);
            x = grains_of(laws, 0, 1, "0.0", GRAIN("0.7", "0.02", "0.0", "1.0", "0.5"), "2.0.9", .5, &n1);
            y = grains_of(laws, 0, 1, "0.0", GRAIN("1.0", "0.02", "0.0", "1.0", "0.5"), "2.0.10", .5, &n2);
            if (x && y) CHECK(rms(y, n2) > .001 && n1 == n2 && memcmp(x, y, sizeof *x * (size_t) n1) == 0, "an older preset's position ends at the sample's end, and one of 2.0.10 counts it once");
            free(x); free(y);
            /* and what is wired to it twice as far: the strike at full by 0.3 is by 0.6, all of it by 0.8 */
            for (int w = 0; w < 2; ++w) {
                const char *const weight[2][2] = {{"0.3", "0.6"}, {"0.8", "1.6"}};
                float *z[2] = {NULL, NULL};
                long nz[2] = {0, 0};
                for (int now = 0; now < 2; ++now) {
                    char wired[700];
                    snprintf(wired, sizeof wired, "version=\"%s\" uuid=\"f1251e812ab75488ad52dc98da199ba3\" tags=\"Uncategorized,5D\"\n"
                             "                description=\"\">\n  <MODMATRIX>\n    <CONNECTION source=\"Strike 1:0\" dest=\"Source 4:16\" weight=\"%s\">\n"
                             "      <CURVE_STATE>\n        <NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/>\n        <NODE x=\"1.0\" y=\"1.0\" coef=\"0.0\"/>\n"
                             "      </CURVE_STATE>\n    </CONNECTION>\n", now ? "2.0.11" : "2.0.9", weight[w][now]);
                    t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>",
                                           "<PARAM id=\"Source 4 Type\" value=\"3.0\"/>" GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"),
                                           "version=\"2.0.11\" uuid=\"f1251e812ab75488ad52dc98da199ba3\" tags=\"Uncategorized,5D\"\n"
                                           "                description=\"\">\n  <MODMATRIX>\n", wired, 48000, &(tropic_assets) {find_noise, NULL, NULL}, why);
                    CHECK(t != NULL, "the made-up grains with a wired position open (%s)", t ? "" : why);
                    if (!t) break;
                    float *right = NULL;
                    tropic_note_on(t, 0, 2, 69, 127);
                    nz[now] = play(t, 48000, .5, 256, &z[now], &right);
                    tropic_close(t);
                    free(right);
                }
                x = grains_of(laws, 0, 1, "0.0", GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), NULL, .5, &n1);
                if (x && z[0] && z[1]) {
                    CHECK(memcmp(x, z[0], sizeof *x * (size_t) n1) != 0, "the wire moves an older preset's grains");
                    CHECK(nz[0] == nz[1] && memcmp(z[0], z[1], sizeof *x * (size_t) nz[0]) == 0, "an older preset's wire of %s to the position goes twice as far", weight[w][0]);
                }
                free(x); free(z[0]); free(z[1]);
            }
            /* grains draw their chances from two lists that start over with every note (fixes.py, "grains: Studio's own chances"):
               the same note played twice sounds the same, and a scattered grain of either ear lies where the first list says */
            {
                const tropic_assets noise = {find_noise, NULL, NULL};
#define SCATTER(pitch, way) "<PARAM id=\"Source 4 Granular Position\" value=\"0.0\"/><PARAM id=\"Source 4 Granular Start Position Random Depth\" value=\"1.0\"/>" \
    "<PARAM id=\"Source 4 Granular Grain Tilt\" value=\"0.0\"/><PARAM id=\"Source 4 Granular Grain Shape\" value=\"0.5\"/>" \
    "<PARAM id=\"Source 4 Granular Pitch Random Depth\" value=\"" pitch "\"/><PARAM id=\"Source 4 Granular Grain Size\" value=\"0.02\"/>" \
    "<PARAM id=\"Source 4 Granular Rate\" value=\"0.0\"/><PARAM id=\"Source 4 Granular Grain Direction\" value=\"" way "\"/>" \
    "<PARAM id=\"Source 4 Granular Scan Rate\" value=\"0.5\"/><PARAM id=\"Source 4 Granular Stereo Width\" value=\"1.0\"/>"
                float *a[2] = {NULL, NULL}, *b[2] = {NULL, NULL};
                t = open_changed(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>",
                                 "<PARAM id=\"Source 4 Type\" value=\"3.0\"/>" SCATTER("0.2", "0.5"), 48000, &noise, why);
                CHECK(t != NULL, "the made-up grains of every chance open (%s)", t ? "" : why);
                if (t) {
                    float *rest[2] = {NULL, NULL};
                    tropic_note_on(t, 0, 2, 69, 127);
                    n1 = play(t, 48000, 2.4, 256, &a[0], &a[1]);
                    tropic_note_off(t, 0, 2, 69, 0);
                    play(t, 48000, 3, 256, &rest[0], &rest[1]);
                    tropic_note_on(t, 0, 2, 69, 127);
                    n2 = play(t, 48000, 2.4, 256, &b[0], &b[1]);
                    tropic_close(t);
                    CHECK(n1 == n2 && rms(a[0], n1) > .001 && left_over(a[0], b[0], n1) < .001 && left_over(a[1], b[1], n1) < .001,
                          "a note's grains draw the same chances every time (%.5f and %.5f left over)", left_over(a[0], b[0], n1), left_over(a[1], b[1], n1));
                    free(rest[0]); free(rest[1]);
                }
                free(a[0]); free(a[1]); free(b[0]); free(b[1]);
                n1 = wired_grains(laws, SCATTER("0.0", "1.0"), NULL, NULL, NULL, NULL, NULL, 1.45, &a[0], &a[1]);
                unsigned long long state = 1;
                for (int grain = 0; n1 && grain < 2; ++grain) {
                    double chance[7];
                    for (int k = 0; k < 7; ++k) {
                        state = (state * 0x5DEECE66DULL + 11) & 0xFFFFFFFFFFFFULL; chance[k] = (double) (unsigned) (state >> 16) / 4294967296.0;
                    }
                    for (int ear = 0; ear < 2; ++ear) {
                        char still[900];
                        snprintf(still, sizeof still, "<PARAM id=\"Source 4 Granular Position\" value=\"%.9f\"/>%s",
                                 .999 * chance[ear ? 4 : 1] / (1 - .001 * chance[0]),
                                 strstr(GRAIN("0.0", "0.02", "0.0", "1.0", "0.5") "<PARAM id=\"Source 4 Granular Stereo Width\" value=\"1.0\"/>", "/>") + 2);
                        n2 = wired_grains(laws, still, NULL, NULL, NULL, NULL, NULL, 1.45, &b[0], &b[1]);
                        const long at = grain ? 48010 : 10;
                        if (n2) CHECK(left_over(a[ear] + at, b[ear] + at, 19000) < .05, "grain %d of the %s ear lies where the list says (%.3f left over)",
                                      grain + 1, ear ? "right" : "left", left_over(a[ear] + at, b[ear] + at, 19000));
                        free(b[0]); free(b[1]);
                    }
                }
                free(a[0]); free(a[1]);
#undef SCATTER
            }
            /* Scan has moved before a grain starts (fixes.py, "grains: Scan moves first"): going back from Position 0 the first
               one begins at the far end of its room, 0.582 of the sample */
            x = grains_of(laws, .6, 1, "0.0", GRAIN("0.0", "0.02", "0.0", "1.0", "0.0"), NULL, .4, &n1);
            if (x) CHECK(rms(x + 960, 9600) > .001, "Scan going back takes the first grain to the far end (%.4f)", rms(x + 960, 9600));
            free(x);
            /* a grain starts every whole number of samples, the whole samples in the rate's period less one: here 40066.8 */
            {
                float *right = NULL;
                n1 = wired_grains(laws, GRAIN("0.2", "0.0", "0.002", "1.0", "0.5"), NULL, NULL, NULL, NULL, NULL, 2, &x, &right);
                long starts[4] = {0, 0, 0, 0}, silent = 100000;
                int found = 0;
                for (long i = 0; i < n1 && found < 4; ++i) {
                    if (x[i] == 0) { ++silent; continue; }
                    if (silent > 9600) starts[found++] = i;
                    silent = 0;
                }
                CHECK(found == 3 && starts[2] - starts[1] == 40065, "grains start 40065 samples apart (%ld, %d found)", starts[2] - starts[1], found);
                free(x); free(right);
            }
            /* what is wired to a grain source against the same set by hand: a wire on Scan counts once; an LFO is there for the
               first grain; the second reads its settings at the last step before it, 47960 samples into the note, an LFO's shape
               from its 128 points and a Multi-mod a hundred samples of 44.1 kHz ahead (which nothing else hears); and a level whose one wire has no weight
               is full in the legacy mode alone */
            {
                const char *const lfo_from = "<PARAM id=\"LFO 1 Wave Shape\" value=\"3.0\"/>\n  <PARAM id=\"LFO 1 Level\" value=\"1.0\"/>\n  <PARAM id=\"LFO 1 Frequency\" value=\"0.09999999403953552\"/>";
#define LFO(shape, speed) "<PARAM id=\"LFO 1 Wave Shape\" value=\"" shape "\"/>\n  <PARAM id=\"LFO 1 Level\" value=\"1.0\"/>\n  <PARAM id=\"LFO 1 Frequency\" value=\"" speed "\"/>"
                const char *const multi_from = "<PARAM id=\"Multi-mod 1 Mode\" value=\"2.0\"/>\n  <PARAM id=\"Multi-mod 1 Trigger Enabled\" value=\"0.0\"/>\n"
                    "  <PARAM id=\"Multi-mod 1 Release Enabled\" value=\"0.0\"/>\n  <PARAM id=\"Multi-mod 1 Level\" value=\"1.0\"/>\n"
                    "  <PARAM id=\"Multi-mod 1 BPM Sync Enabled\" value=\"0.0\"/>\n  <PARAM id=\"Multi-mod 1 Polarity\" value=\"0.0\"/>\n"
                    "  <PARAM id=\"Multi-mod 1 Frequency\" value=\"0.4999999701976776\"/>";
                const char *const multi_to = "<PARAM id=\"Multi-mod 1 Mode\" value=\"0.0\"/>\n  <PARAM id=\"Multi-mod 1 Trigger Enabled\" value=\"1.0\"/>\n"
                    "  <PARAM id=\"Multi-mod 1 Release Enabled\" value=\"0.0\"/>\n  <PARAM id=\"Multi-mod 1 Level\" value=\"1.0\"/>\n"
                    "  <PARAM id=\"Multi-mod 1 BPM Sync Enabled\" value=\"0.0\"/>\n  <PARAM id=\"Multi-mod 1 Polarity\" value=\"0.0\"/>\n"
                    "  <PARAM id=\"Multi-mod 1 Frequency\" value=\"0.01\"/>";
                const char *const level_from = "<PARAM id=\"Source 4 Level\" value=\"0.6595880389213562\"/>", *const level_to = "<PARAM id=\"Source 4 Level\" value=\"1.0\"/>";
                const char *const legacy_off = "<PARAM id=\"Modulation Legacy Mode\" value=\"0.0\"/>", *const legacy_on = "<PARAM id=\"Modulation Legacy Mode\" value=\"1.0\"/>";
                const double saw = .8 * 47960 / 48000 * 128 / 127, slow = .4 * 47960 / 48000 * 128, part = slow - floor(slow);
                const double sine = .5 + .5 * ((1 - part) * sin(3.141592653589793 / 64 * floor(slow)) + part * sin(3.141592653589793 / 64 * (floor(slow) + 1)));
                char by_hand[6][700];
                const char *const rest = strstr(GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), "/>") + 2;
                const double place[6] = {.5, saw, slow / 63, sine, 2 * .4 * (47960 / 48000.0 + 100 / 44100.0), 0};
                for (int k = 0; k < 6; ++k) snprintf(by_hand[k], sizeof by_hand[k], "<PARAM id=\"Source 4 Granular Position\" value=\"%.9f\"/>%s", place[k], rest);
                const struct { const char *what, *wired, *source, *dest, *weight, *from, *to, *still, *still_from, *still_to; long at; } c[9] = {
                    {"a wire on Scan counts once", GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), "Strike 1:0", "Source 4:24", "0.1", NULL, NULL,
                     GRAIN("0.0", "0.02", "0.0", "1.0", "0.6"), NULL, NULL, 48010},
                    {"a first grain hears a sine LFO", GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), "LFO 1:0", "Source 4:16", "1.0", lfo_from, LFO("3.0", "0.01"), by_hand[0], NULL, NULL, 10},
                    {"a saw LFO moves the second grain", GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), "LFO 1:0", "Source 4:16", "1.0", lfo_from, LFO("1.0", "0.02"), by_hand[1], NULL, NULL, 48010},
                    {"a triangle LFO moves the second grain", GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), "LFO 1:0", "Source 4:16", "1.0", lfo_from, LFO("4.0", "0.01"), by_hand[2], NULL, NULL, 48010},
                    {"a sine LFO moves the second grain", GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), "LFO 1:0", "Source 4:16", "1.0", lfo_from, LFO("3.0", "0.01"), by_hand[3], NULL, NULL, 48010},
                    {"a Multi-mod moves the second grain", GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), "Multi-mod 1:0", "Source 4:16", "1.0", multi_from, multi_to, by_hand[4], NULL, NULL, 48010},
                    {"a level with one wire of no weight is full", GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), "Strike 1:0", "Source 4:0", "0.0", legacy_off, legacy_on,
                     GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), level_from, level_to, 10},
                    {"and as it is set out of the legacy mode", GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), "Strike 1:0", "Source 4:0", "0.0", NULL, NULL,
                     GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), NULL, NULL, 10},
                    {"a tuning with one wire of no weight stays", GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), "Strike 1:0", "Source 4:2", "0.0", NULL, NULL,
                     GRAIN("0.0", "0.02", "0.0", "1.0", "0.5"), NULL, NULL, 10}};
                for (int k = 0; k < 9; ++k) {
                    float *right[2] = {NULL, NULL};
                    n1 = wired_grains(laws, c[k].wired, c[k].source, c[k].dest, c[k].weight, c[k].from, c[k].to, 1.45, &x, &right[0]);
                    n2 = wired_grains(laws, c[k].still, NULL, NULL, NULL, c[k].still_from, c[k].still_to, 1.45, &y, &right[1]);
                    if (n1 && n2) CHECK(rms(x + c[k].at, 19000) > .001 && left_over(x + c[k].at, y + c[k].at, 19000) < .05, "%s (%.3f left over)",
                                        c[k].what, left_over(x + c[k].at, y + c[k].at, 19000));
                    free(x); free(y); free(right[0]); free(right[1]);
                }
#undef LFO
            }
#undef GRAIN
        }
        /* a grain whose pitch may move while it plays goes on from where it is: a square LFO of some cents on the fine pitch of
           a 440 Hz sine leaves every part of the wave as fast as without it, but for those cents */
        {
            const char *grain = "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular Update Grain Pitch\" value=\"1.0\"/>"
                "<PARAM id=\"Source 4 Granular Rate\" value=\"0.0\"/><PARAM id=\"Source 4 Granular Grain Size\" value=\"0.02\"/>";
            double steep[2] = {0, 0};
            for (int wired = 0; wired < 2; ++wired) {
                float *l = NULL, *r = NULL;
                third_from = "<PARAM id=\"LFO 1 Wave Shape\" value=\"3.0\"/>\n  <PARAM id=\"LFO 1 Level\" value=\"1.0\"/>\n  <PARAM id=\"LFO 1 Frequency\" value=\"0.09999999403953552\"/>";
                third_to = "<PARAM id=\"LFO 1 Wave Shape\" value=\"0.0\"/>\n  <PARAM id=\"LFO 1 Level\" value=\"1.0\"/>\n  <PARAM id=\"LFO 1 Frequency\" value=\"0.2\"/>";
                t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", grain,
                                       "<CONNECTION source=\"Glidetracking:0\" dest=\"Source 5:1\" weight=\"1.0\">",
                                       wired ? "<CONNECTION source=\"LFO 1:0\" dest=\"Source 4:2\" weight=\"0.3\">"
                                             : "<CONNECTION source=\"Glidetracking:0\" dest=\"Source 5:1\" weight=\"1.0\">", 48000, &two, why);
                third_from = third_to = NULL;
                CHECK(t != NULL, "the made-up moving grain opens (%s)", t ? "" : why);
                if (!t) break;
                tropic_note_on(t, 0, 2, 69, 127);
                n = play(t, 48000, .4, 256, &l, &r);
                tropic_close(t);
                for (long i = 1; i < n; ++i) steep[wired] = fmax(steep[wired], fabs(l[i] - l[i - 1]));
                free(l); free(r);
            }
            CHECK(steep[0] > .001 && steep[1] < 1.1 * steep[0], "a grain's moving pitch goes on from where it is (%.2f as steep)", steep[1] / steep[0]);
        }
        /* a grain's Shape bends its window as a wire's curve bends, to 20 at most, and makes it no louder than half as loud
           again (fixes.py, "a grain's shape bends as a wire does"); and a new grain reads an envelope where its step ends: a
           full one stands at a quarter then, which is 0.01 of the Size here and makes a grain of 0.42 s one of 0.58 s
           (fixes.py, "a new grain reads the end of a step") */
        {
            double loudest[3] = {0, 0, 0}, near_top[3] = {0, 0, 0};
            long last[3] = {0, 0, 0};
            for (int k = 0; k < 3; ++k) {
                char grain[600];
                float *l = NULL, *r = NULL;
                snprintf(grain, sizeof grain, "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular Rate\" value=\"0.0\"/>"
                    "<PARAM id=\"Source 4 Granular Grain Size\" value=\"0.02\"/><PARAM id=\"Source 4 Granular Grain Tilt\" value=\"0.5\"/>"
                    "<PARAM id=\"Source 4 Granular Grain Shape\" value=\"%s\"/>", k == 1 ? "1.0" : "0.5");
                t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", grain,
                                       "<CONNECTION source=\"Glidetracking:0\" dest=\"Source 5:1\" weight=\"1.0\">",
                                       k == 2 ? "<CONNECTION source=\"Envelope 2:0\" dest=\"Source 4:17\" weight=\"0.04\">"
                                              : "<CONNECTION source=\"Glidetracking:0\" dest=\"Source 5:1\" weight=\"1.0\">", 48000, &two, why);
                CHECK(t != NULL, "the made-up shaped grain opens (%s)", t ? "" : why);
                if (!t) break;
                tropic_note_on(t, 0, 2, 69, 127);
                n = play(t, 48000, .95, 256, &l, &r);
                tropic_close(t);
                for (long i = 0; i < n; ++i) { loudest[k] = fmax(loudest[k], fabs(l[i])); if (fabs(l[i]) > 1e-6) last[k] = i; }
                near_top[k] = rms(l + 9000, 480);
                free(l); free(r);
            }
            CHECK(loudest[0] > .001 && fabs(loudest[1] / loudest[0] - 1.5) < .06, "a sharp grain is half as loud again (%.3f)", loudest[1] / loudest[0]);
            CHECK(near_top[0] > .001 && fabs(near_top[1] / near_top[0] - .612) < .03, "and no sharper than 20 (%.3f of a straight one beside its top)", near_top[1] / near_top[0]);
            CHECK(last[0] > 15000 && fabs((last[2] - last[0]) / 48000.0 - .159) < .01, "a new grain reads an envelope at a step's end (%.3f s longer)", (last[2] - last[0]) / 48000.0);
        }
        /* a grain keeps the loudness of the Size it was born with (fixes.py, "a grain keeps its loudness"): a wire that takes
           the Size on from 0.12 to 0.42 leaves the first grain as one of 0.12. And the time to the next grain reads its wires
           a step ahead (fixes.py, "the grain clock goes in steps"): an envelope that takes four grains off the five a second
           stands at a quarter then, and the second comes after 0.252 s and not 0.202. A synced Rate halfway between two stops
           is the faster one, a sixth of a second at 120 */
        {
            const char *const set[4][3] = {{"0.12", "0.0", "0.0"}, {"0.02", "0.0", "0.0"}, {"0.02", "0.04", "0.0"}, {"0.02", "0.5", "1.0"}};
            const char *const wire[4] = {NULL, "<CONNECTION source=\"Envelope 2:0\" dest=\"Source 4:17\" weight=\"0.4\">",
                                         "<CONNECTION source=\"Envelope 2:0\" dest=\"Source 4:15\" weight=\"-0.04\">", NULL};
            double loud[4] = {0, 0, 0, 0};
            long second[4] = {0, 0, 0, 0};
            for (int k = 0; k < 4; ++k) {
                char grain[700];
                float *l = NULL, *r = NULL;
                const char *const none = "<CONNECTION source=\"Glidetracking:0\" dest=\"Source 5:1\" weight=\"1.0\">";
                snprintf(grain, sizeof grain, "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular Grain Size\" value=\"%s\"/>"
                    "<PARAM id=\"Source 4 Granular Rate\" value=\"%s\"/><PARAM id=\"Source 4 Granular BPM Sync Enabled\" value=\"%s\"/>"
                    "<PARAM id=\"Source 4 Granular Grain Tilt\" value=\"0.0\"/><PARAM id=\"Source 4 Granular Grain Shape\" value=\"0.5\"/>", set[k][0], set[k][1], set[k][2]);
                t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", grain, none, wire[k] ? wire[k] : none, 48000, &two, why);
                CHECK(t != NULL, "the made-up wired grain opens (%s)", t ? "" : why);
                if (!t) break;
                tropic_note_on(t, 0, 2, 69, 127);
                n = play(t, 48000, .6, 256, &l, &r);
                tropic_close(t);
                loud[k] = rms(l + 4800, 9600);
                for (long i = 1000, quiet = 0; i < n && !second[k]; ++i) {
                    if (fabs(l[i]) > 1e-6) { if (quiet > 400) second[k] = i; quiet = 0; }
                    else ++quiet;
                }
                free(l); free(r);
            }
            CHECK(loud[0] > .001 && fabs(loud[1] / loud[0] - 1) < .02, "a grain keeps the loudness it was born with (%.3f)", loud[1] / loud[0]);
            CHECK(labs(second[2] - 12090) < 80, "the next grain's time is read a step ahead (%ld samples)", second[2]);
            CHECK(labs(second[3] - 8000) < 60, "a synced Rate halfway is the faster stop (%ld samples)", second[3]);
        }
        /* and it glides there: after a step of the same LFO on the coarse pitch, an octave wide, the sine's half waves pass
           through the lengths between, for ten milliseconds */
        {
            float *l = NULL, *r = NULL;
            third_from = "<PARAM id=\"LFO 1 Wave Shape\" value=\"3.0\"/>\n  <PARAM id=\"LFO 1 Level\" value=\"1.0\"/>\n  <PARAM id=\"LFO 1 Frequency\" value=\"0.09999999403953552\"/>";
            third_to = "<PARAM id=\"LFO 1 Wave Shape\" value=\"0.0\"/>\n  <PARAM id=\"LFO 1 Level\" value=\"1.0\"/>\n  <PARAM id=\"LFO 1 Frequency\" value=\"0.2\"/>";
            t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>",
                                   "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular Update Grain Pitch\" value=\"1.0\"/>"
                                   "<PARAM id=\"Source 4 Granular Rate\" value=\"0.0\"/><PARAM id=\"Source 4 Granular Grain Size\" value=\"0.02\"/>",
                                   "<CONNECTION source=\"Glidetracking:0\" dest=\"Source 5:1\" weight=\"1.0\">",
                                   "<CONNECTION source=\"LFO 1:0\" dest=\"Source 4:1\" weight=\"0.25\">", 48000, &two, why);
            third_from = third_to = NULL;
            CHECK(t != NULL, "the made-up gliding grain opens (%s)", t ? "" : why);
            if (t) {
                double lengths[2000], shortest = 1e9, longest = 0, last = -1;
                int count = 0, between = 0;
                tropic_note_on(t, 0, 2, 69, 127);
                n = play(t, 48000, .4, 256, &l, &r);
                tropic_close(t);
                for (long i = 1; i < n; ++i) {
                    if (!((l[i - 1] < 0 && l[i] >= 0) || (l[i - 1] > 0 && l[i] <= 0)) || fabs(l[i] - l[i - 1]) < 1e-5) continue;
                    const double at = i - 1 + l[i - 1] / (double)(l[i - 1] - l[i]);
                    if (last > 0 && count < 2000) lengths[count++] = at - last;
                    last = at;
                }
                for (int i = 0; i < count; ++i) { shortest = fmin(shortest, lengths[i]); longest = fmax(longest, lengths[i]); }
                for (int i = 0; i < count; ++i) between += lengths[i] > 1.15 * shortest && lengths[i] < .85 * longest;
                CHECK(longest > 1.8 * shortest && between >= 12, "a grain glides to its new pitch (%.0f to %.0f samples a half wave, %d between)", shortest, longest, between);
                free(l); free(r);
            }
        }
        /* a Multi-mod that asks for an octave: a note's first grain has half of it for two steps of a hundred samples of
           44.1 kHz and then glides to the whole (fixes.py, "a grain's pitch reads where a Multi-mod is going"). And what chance
           adds to a grain's speed stays as much while the pitch moves (fixes.py, "a grain's own pitch stays as much") */
        {
            double early[4] = {0}, late[4] = {0};
            for (int k = 0; k < 4; ++k) {
                float *l = NULL, *r = NULL;
                char type[700];
                snprintf(type, sizeof type, "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular Update Grain Pitch\" value=\"1.0\"/>"
                         "<PARAM id=\"Source 4 Granular Rate\" value=\"0.0\"/><PARAM id=\"Source 4 Granular Grain Size\" value=\"0.02\"/>"
                         "<PARAM id=\"Source 4 Granular Pitch Random Depth\" value=\"%s\"/>", k & 2 ? "1.0" : "0.0");
                third_from = "<NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/>\n      <NODE x=\"0.5\" y=\"1.0\" coef=\"0.0\"/>\n      <NODE x=\"1.0\" y=\"0.0\"/>\n    </CURVE_STATE>\n  </MM_INSTANCE1>";
                third_to = "<NODE x=\"0.0\" y=\"0.25\" coef=\"0.0\"/>\n      <NODE x=\"0.5\" y=\"0.25\" coef=\"0.0\"/>\n      <NODE x=\"1.0\" y=\"0.25\"/>\n    </CURVE_STATE>\n  </MM_INSTANCE1>";
                t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", type,
                                       "<CONNECTION source=\"Glidetracking:0\" dest=\"Source 5:1\" weight=\"1.0\">",
                                       k & 1 ? "<CONNECTION source=\"Multi-mod 1:0\" dest=\"Source 4:1\" weight=\"1.0\">"
                                             : "<CONNECTION source=\"Multi-mod 1:0\" dest=\"Source 4:1\" weight=\"0.0\">", 48000, &two, why);
                third_from = third_to = NULL;
                CHECK(t != NULL, "the made-up grain with a Multi-mod on its pitch opens (%s)", t ? "" : why);
                if (!t) break;
                tropic_note_on(t, 4800, 2, 69, 127);   /* the Multi-mod runs free: past its own start */
                n = play(t, 48000, .2, 256, &l, &r);
                tropic_close(t);
                early[k] = half_wave(l, 4824, 5012);
                late[k] = half_wave(l, 5560, 7800);
                free(l); free(r);
            }
            CHECK(early[1] > 0 && late[1] > 0 && fabs(12 * log2(early[0] / early[1]) - 6) < .3 && fabs(12 * log2(late[0] / late[1]) - 12) < .1,
                  "a grain starts at half of what a Multi-mod asks of its pitch and goes to the whole (%.2f, then %.2f semitones)",
                  12 * log2(early[0] / early[1]), 12 * log2(late[0] / late[1]));
            const double before = early[3] > 0 ? 1 / early[3] - 1 / early[1] : 0, after = late[3] > 0 ? 1 / late[3] - 1 / late[1] : 0;
            CHECK(fabs(before) > .1 / late[0] && fabs(after / before - 1) < .1, "what chance adds to a grain's speed stays as much while its pitch moves (%.5f, then %.5f)", before, after);
        }
        /* grains in step with the tempo: at 120 beats a minute a rate of 0 starts one every four beats, 2 s apart, and a
           rate of 1 one every thirty-second of a beat, 750 frames apart; neither stands still */
        for (int top = 0; top < 2; ++top) {
            char to[512];
            snprintf(to, sizeof to, "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular BPM Sync Enabled\" value=\"1.0\"/>"
                     "<PARAM id=\"Source 4 Granular Rate\" value=\"%d.0\"/><PARAM id=\"Source 4 Granular Grain Size\" value=\"0.0\"/>", top);
            t = open_changed(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", to, 48000, &two, why);
            CHECK(t != NULL, "the made-up synced grains open (%s)", t ? "" : why);
            if (!t) break;
            float *l = NULL, *r = NULL;
            tropic_note_on(t, 0, 2, 69, 127);
            n = play(t, 48000, 2.5, 256, &l, &r);
            tropic_close(t);
            int starts = 0;
            long quiet = 9999;
            for (long i = 0; i < n; ++i) {
                if (fabsf(l[i]) > 1e-6f) { if (quiet > 300) ++starts; quiet = 0; } else ++quiet;
            }
            CHECK(top ? starts >= 158 && starts <= 162 : starts == 2, "synced grains start %d times in 2.5 s at rate %d", starts, top);
            free(l); free(r);
        }
    }

    /* a ladder softens a loud input at a drive of 0 too, and at a drive of 1 all inputs come out alike: a made-up wave
       through the 24 dB low-pass, its level at 0.4 and at 1, held against the state-variable low-pass, which is linear */
    {
        double loud[3][2] = {{0}};
        for (int way = 0; way < 3; ++way) for (int full = 0; full < 2; ++full) {
            char knobs[256];
            snprintf(knobs, sizeof knobs, "id=\"Filter 1 Type\" value=\"%s\"/>\n  <PARAM id=\"Filter 1 Enabled\" value=\"1.0\"/>\n"
                     "  <PARAM id=\"Filter 1 Cutoff\" value=\"0.7\"/>\n  <PARAM id=\"Filter 1 Resonance\" value=\"0.0\"/>", way ? "1.0" : "7.0");
            third_from = "id=\"Filter 1 Drive\" value=\"0.0\"";
            third_to = way == 2 ? "id=\"Filter 1 Drive\" value=\"1.0\"" : third_from;
            t = open_changed_twice(laws, "filter/type 7 res 0.7.equatorpreset",
                                   "id=\"Filter 1 Type\" value=\"7.0\"/>\n  <PARAM id=\"Filter 1 Enabled\" value=\"1.0\"/>\n"
                                   "  <PARAM id=\"Filter 1 Cutoff\" value=\"0.5\"/>\n  <PARAM id=\"Filter 1 Resonance\" value=\"0.7\"/>", knobs,
                                   "id=\"Source 1 Level\" value=\"0.6596946120262146\"", full ? "id=\"Source 1 Level\" value=\"1.0\""
                                   : "id=\"Source 1 Level\" value=\"0.4\"", 48000, NULL, why);
            third_from = third_to = NULL;
            CHECK(t != NULL, "a made-up ladder opens (%s)", t ? "" : why);
            if (!t) break;
            float *l = NULL, *r = NULL;
            tropic_note_on(t, 0, 2, 48, 100);
            n = play(t, 48000, 1.0, 256, &l, &r);
            tropic_close(t);
            loud[way][full] = rms(l + 24000, 24000);
            free(l); free(r);
        }
        const double plain = loud[0][1] / loud[0][0], soft = loud[1][1] / loud[1][0], flat = loud[2][1] / loud[2][0];
        CHECK(plain > 2 && soft < 0.992 * plain && soft > 0.9 * plain && flat < 1.3, "a ladder softens a loud input (%.2f times as loud, %.2f, %.2f)", plain, soft, flat);
    }

    /* a sharp ladder struck by a wave that stops after a few milliseconds rings on (fixes.py, "the ladder's own table") */
    {
        t = open_changed_twice(laws, "filter/type 7 res 0.7.equatorpreset", "id=\"Filter 1 Type\" value=\"7.0\"/>\n  <PARAM id=\"Filter 1 Enabled\" value=\"1.0\"/>\n"
                               "  <PARAM id=\"Filter 1 Cutoff\" value=\"0.5\"/>\n  <PARAM id=\"Filter 1 Resonance\" value=\"0.7\"/>",
                               "id=\"Filter 1 Type\" value=\"1.0\"/>\n  <PARAM id=\"Filter 1 Enabled\" value=\"1.0\"/>\n"
                               "  <PARAM id=\"Filter 1 Cutoff\" value=\"0.5\"/>\n  <PARAM id=\"Filter 1 Resonance\" value=\"1.0\"/>",
                               "source=\"Glidetracking:0\" dest=\"Source 6:1\" weight=\"1.0\"", "source=\"Envelope 2:0\" dest=\"Source 1:0\" weight=\"-1.0\"", 48000, NULL, why);
        CHECK(t != NULL, "a ringing ladder opens (%s)", t ? "" : why);
        if (t) {
            float *l = NULL, *r = NULL;
            tropic_note_on(t, 0, 2, 48, 100);
            n = play(t, 48000, 1.0, 256, &l, &r);
            tropic_close(t);
            const double first = rms(l + 2400, 2400), later = rms(l + 7200, 2400);
            CHECK(first > 1e-4 && later > 0.4 * first, "it rings on (%.5f, %.3f of it a tenth of a second later)", first, later / first);
            free(l); free(r);
        }
    }

    /* the band-pass and the notch take no drive: as loud with the knob at the top as at 0 */
    for (int type = 2; type < 4; ++type) {
        double loud[2] = {0, 0};
        for (int top = 0; top < 2; ++top) {
            size_t size = 0;
            char *text = slurp(laws, "filter/type 7 res 0.7.equatorpreset", &size);
            CHECK(text != NULL, "the made-up filter preset is there");
            if (!text) break;
            char *whole = malloc(size + 1);
            memcpy(whole, text, size);
            whole[size] = 0;
            free(text);
            char *kind = strstr(whole, "id=\"Filter 1 Type\" value=\"7"), *drive = strstr(whole, "id=\"Filter 1 Drive\" value=\"0");
            CHECK(kind && drive, "it names its filter's type and drive");
            if (kind) kind[strlen("id=\"Filter 1 Type\" value=\"")] = (char) ('0' + type);
            if (drive && top) drive[strlen("id=\"Filter 1 Drive\" value=\"")] = '1';
            t = tropic_open(whole, size, 48000, NULL, why, sizeof why);
            free(whole);
            CHECK(t != NULL, "a filter of type %d opens (%s)", type, t ? "" : why);
            if (!t) break;
            float *l = NULL, *r = NULL;
            tropic_note_on(t, 0, 2, 48, 100);
            n = play(t, 48000, 1.0, 256, &l, &r);
            tropic_close(t);
            loud[top] = rms(l, n);
            free(l); free(r);
        }
        CHECK(loud[0] > 0.001 && fabs(loud[1] - loud[0]) < 1e-6, "filter type %d takes no drive (%.4f and %.4f)", type, loud[0], loud[1]);
    }

    /* the amp envelope shapes the outputs only where it is wired to them: with its three wires on Macro 1 instead and the
       way to the effects open, a note is as loud with the envelope's Level at 0.1 as at 1 */
    {
        const tropic_assets one = {find_made, NULL, NULL};
        double loud[2] = {0, 0};
        for (int full = 0; full < 2; ++full) {
            size_t size = 0;
            char *text = slurp(laws, "sampler/key 66.equatorpreset", &size);
            CHECK(text != NULL, "the made-up sampler preset is there");
            if (!text) break;
            char *whole = malloc(size + 1);
            memcpy(whole, text, size);
            whole[size] = 0;
            free(text);
            const char *wire = "\"Amp Envelope:0\" dest=\"Output Mixer", *other = "\"Macro:0\"        dest=\"Output Mixer";
            int moved = 0;
            for (char *at = whole; (at = strstr(at, wire)) != NULL; ++moved) memcpy(at, other, strlen(other));
            char *way = strstr(whole, "id=\"Output to FX 1 Mixer Gain\" value=\"0.0"), *top = strstr(whole, "id=\"Amp Envelope Level\" value=\"1.0");
            CHECK(moved == 3 && way && top && strlen(wire) == strlen(other), "its three wires, its way to the effects and its level are there");
            if (way) way[strlen("id=\"Output to FX 1 Mixer Gain\" value=\"")] = '1';
            if (top && !full) memcpy(top + strlen("id=\"Amp Envelope Level\" value=\""), "0.1", 3);
            t = tropic_open(whole, size, 48000, &one, why, sizeof why);
            free(whole);
            CHECK(t != NULL, "a preset with the amp envelope unwired opens (%s)", t ? "" : why);
            if (!t) break;
            float *l = NULL, *r = NULL;
            tropic_note_on(t, 0, 2, 69, 100);
            n = play(t, 48000, 1.0, 256, &l, &r);
            tropic_close(t);
            loud[full] = rms(l, n);
            free(l); free(r);
        }
        CHECK(loud[1] > 0.001 && fabs(loud[0] - loud[1]) < 1e-6, "an unwired amp envelope turns nothing down (%.4f and %.4f)", loud[0], loud[1]);
    }

    /* the grain delay's time: a press that turns it down by 0.05 s gets there along a line of 0.1 s, so the grains, which
       read backwards, read at half their speed meanwhile and sound an octave down; and one turned all the way up by a
       press sounds as one whose knob stands there, for the delay has room for its routes */
    {
        float *l = NULL, *r = NULL;
        t = open_grain_delay(laws, "0.5", "-0.02631579", why);
        CHECK(t != NULL, "the made-up grain delay opens (%s)", t ? "" : why);
        if (t) {
            tropic_bend(t, 0, 2, 8192);
            tropic_note_on(t, 0, 2, 60, 100);
            tropic_press(t, 0, 2, 0);
            tropic_press(t, 144000, 2, 127);
            n = play(t, 48000, 4.0, 256, &l, &r);
            tropic_close(t);
            const double before = pitch_level(l + 139200, 4800, 130.8128), during = pitch_level(l + 144000, 4800, 130.8128),
                         after = pitch_level(l + 156000, 4800, 130.8128), note = pitch_level(l + 139200, 4800, 261.6256);
            CHECK(note > 0.001 && during > 0.2 * note && during > 5 * before && during > 5 * after,
                  "a grain delay's time slides for 0.1 s (an octave down: %.4f before, %.4f during, %.4f after; the note %.4f)",
                  before, during, after, note);
            free(l); free(r);
        }
        float *far[2][2] = {{NULL, NULL}, {NULL, NULL}};
        for (int s = 0; s < 2; ++s) {
            t = s ? open_grain_delay(laws, "1.0", "0.0", why) : open_grain_delay(laws, "0.0", "1.0", why);
            CHECK(t != NULL, "the made-up grain delay opens with its time %s (%s)", s ? "up" : "turned up", t ? "" : why);
            if (!t) break;
            tropic_bend(t, 0, 2, 8192);
            tropic_note_on(t, 0, 2, 60, 100);
            tropic_press(t, 0, 2, 127);
            n = play(t, 48000, 6.0, 256, &far[s][0], &far[s][1]);
            tropic_close(t);
        }
        if (far[0][0] && far[1][0]) {
            double rest = 0, whole = 0;
            for (long i = 24000; i < n; ++i) {
                const double d = far[0][0][i] - far[1][0][i];
                rest += d * d; whole += (double) far[1][0][i] * far[1][0][i];
            }
            const double db = whole > 0 ? 10 * log10((rest + 1e-30) / whole) : 0;
            CHECK(whole > 0 && db < -60, "a time turned up by a press has the room of one set there (rest at %.1f dB)", db);
        }
        for (int s = 0; s < 2; ++s) { free(far[s][0]); free(far[s][1]); }
    }

    /* grains play the hardest layer of the key held, however it is struck and wherever Coarse moves it, and the first of the
       zones that take turns, note after note (they went by the strike) */
    for (int way = 0; way < 3; ++way) {
        const tropic_assets layers = {find_hardest, NULL, NULL};
        float *l = NULL, *r = NULL;
        t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", "<PARAM id=\"Source 4 Type\" value=\"3.0\"/>",
                               "<PARAM id=\"Source 4 Coarse\" value=\"0.0\"/>", way == 1 ? "<PARAM id=\"Source 4 Coarse\" value=\"0.25\"/>" : "<PARAM id=\"Source 4 Coarse\" value=\"0.0\"/>",
                               48000, &layers, why);
        CHECK(t != NULL, "a made-up layered grain source opens (%s)", t ? "" : why);
        if (!t) break;
        tropic_note_on(t, 0, 2, 66, way == 0 ? 20 : 127);
        tropic_note_off(t, 24000, 2, 66, 64);
        tropic_note_on(t, 96000, 2, 66, way == 0 ? 20 : 127);
        n = play(t, 48000, 3.0, 256, &l, &r);
        tropic_close(t);
        const double first = rms(l + 4800, 14400), second = rms(l + 100800, 14400);
        CHECK(first > 1e-3 && second > 1e-3, "grains play the hardest layer %s (%.5f, then %.5f)",
              way == 0 ? "struck softly" : way == 1 ? "an octave up" : "struck hard", first, second);
        free(l); free(r);
    }

    /* grains read a zone's whole file at its own level: a start, an end and a volume marked in the set change nothing */
    {
        const tropic_assets layers = {find_hardest, NULL, NULL};
        float *z[2] = {NULL, NULL}, *r = NULL;
        long nz[2] = {0, 0};
        for (made_marked = 0; made_marked < 2; ++made_marked) {
            t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular Position\" value=\"0.3\"/>",
                                   "<PARAM id=\"Source 4 Coarse\" value=\"0.0\"/>", "<PARAM id=\"Source 4 Coarse\" value=\"0.0\"/>", 48000, &layers, why);
            CHECK(t != NULL, "a made-up marked grain source opens (%s)", t ? "" : why);
            if (!t) break;
            tropic_note_on(t, 0, 2, 66, 127);
            nz[made_marked] = play(t, 48000, 1.0, 256, &z[made_marked], &r);
            tropic_close(t);
            free(r);
        }
        made_marked = 0;
        if (z[0] && z[1]) CHECK(rms(z[0], nz[0]) > 1e-3 && nz[0] == nz[1] && memcmp(z[0], z[1], sizeof *z[0] * (size_t) nz[0]) == 0, "grains read the whole file (%.5f and %.5f)", rms(z[0], nz[0]), rms(z[1], nz[1]));
        free(z[0]); free(z[1]);
    }

    /* a note's random value: a voice walks its own list of numbers (0, 0.794, 0.157), only up with its switch at 0 and both
       ways at 1; the flip flop, whose first note is the high one, the same; and what is wired to an output or to a filter's
       output adds to the gain itself, not to the knob's place */
    {
        static const struct { const char *what, *source, *change_from, *change_to; double gain[3]; } kinds[4] = {
            {"random, only up", "Note On Randomise 1:0", "id=\"Randomise 1\" value=\"0.0\"", "id=\"Randomise 1\" value=\"0.0\"", {0.2, 0.2 + 0.4 * 0.79439, 0.2 + 0.4 * 0.15689}},
            {"random, both ways", "Note On Randomise 1:0", "id=\"Randomise 1\" value=\"0.0\"", "id=\"Randomise 1\" value=\"1.0\"", {0, 0.2 + 0.4 * 0.58878, 0}},
            {"flip flop, only up", "Note On Flip Flop 1:0", "id=\"Flip Flop 1\" value=\"0.0\"", "id=\"Flip Flop 1\" value=\"0.0\"", {0.6, 0.2, 0.6}},
            {"flip flop, both ways", "Note On Flip Flop 1:0", "id=\"Flip Flop 1\" value=\"0.0\"", "id=\"Flip Flop 1\" value=\"1.0\"", {0.6, 0, 0.6}}};
        const char *wire = "<CONNECTION source=\"Amp Envelope:0\" dest=\"Output Mixer Gain:0\" weight=\"1.0\">";
        const char *curve = "<CURVE_STATE><NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/><NODE x=\"1.0\" y=\"1.0\" coef=\"0.0\"/></CURVE_STATE></CONNECTION>";
        double whole = 0;
        for (int k = -1; k < 5; ++k) {   /* -1: the wave as it is, 4: through a filter's output */
            char to[1024];
            float *l = NULL, *r = NULL;
            if (k < 0) snprintf(to, sizeof to, "%s", wire);
            else if (k < 4) snprintf(to, sizeof to, "<CONNECTION source=\"%s\" dest=\"Output Mixer Gain:0\" weight=\"0.4\">%s<CONNECTION source=\"Amp Envelope:0\" dest=\"Output Mixer Gain:0\" weight=\"0.2\">", kinds[k].source, curve);
            else snprintf(to, sizeof to, "<CONNECTION source=\"Note On Flip Flop 1:0\" dest=\"Filter 1 Mixer Gain:0\" weight=\"0.4\">%s%s", curve, wire);
            t = open_changed_twice(laws, "wave/sine.equatorpreset", wire, to,
                                   k < 0 ? "id=\"Voice Count\"" : k < 4 ? kinds[k].change_from : "id=\"Input 1 to FX 1 Mixer Gain\" value=\"1.0\"",
                                   k < 0 ? "id=\"Voice Count\"" : k < 4 ? kinds[k].change_to : "id=\"Input 1 to FX 1 Mixer Gain\" value=\"0.0\"",
                                   48000, NULL, why);
            CHECK(t != NULL, "a sine with a wire to its output opens (%s)", t ? "" : why);
            if (!t) continue;
            for (int i = 0; i < 3; ++i) { tropic_note_on(t, 48000 * i, 2, 60, 100); tropic_note_off(t, 48000 * i + 19200, 2, 60, 64); }
            play(t, 48000, 3.0, 256, &l, &r);
            tropic_close(t);
            if (k < 0) whole = rms(l + 4800, 9600);
            for (int i = 0; i < 3 && k >= 0; ++i) {
                const double want = k < 4 ? kinds[k].gain[i] : i == 1 ? 0 : 0.4, got = rms(l + 48000 * i + 4800, 9600) / (whole > 0 ? whole : 1);
                CHECK(fabs(got - want) < 0.004, "%s, note %d: %.4f of the whole (%.4f)", k < 4 ? kinds[k].what : "a wire to a filter's output", i + 1, got, want);
            }
            free(l); free(r);
        }
    }

    /* random LFOs move together: two of one note, wired opposite ways, leave the level alone, and two voices struck together
       for the first time are twice one; yet the values do change */
    {
        double step[3][8] = {{0}};
        for (int k = 0; k < 3; ++k) {   /* 0: one LFO on the output, 1: a second against it, 2: one LFO, two voices */
            char to[2048];
            float *l = NULL, *r = NULL;
            const char *curve = "<CURVE_STATE><NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/><NODE x=\"1.0\" y=\"1.0\" coef=\"0.0\"/></CURVE_STATE></CONNECTION>";
            snprintf(to, sizeof to, "<CONNECTION source=\"LFO 1:0\" dest=\"Output Mixer Gain:0\" weight=\"0.4\">%s<CONNECTION source=\"LFO 2:0\" dest=\"Output Mixer Gain:0\" weight=\"%s\">%s"
                     "<CONNECTION source=\"Amp Envelope:0\" dest=\"Output Mixer Gain:0\" weight=\"0.5\">", curve, k == 1 ? "-0.4" : "0.0", curve);
            t = open_random_lfos(laws, to, why);
            CHECK(t != NULL, "a sine with random LFOs opens (%s)", t ? "" : why);
            if (!t) continue;
            tropic_note_on(t, 0, 2, 60, 100);
            if (k == 2) tropic_note_on(t, 0, 3, 60, 100);
            play(t, 48000, 2.0, 256, &l, &r);
            tropic_close(t);
            for (int i = 0; i < 8; ++i) step[k][i] = rms(l + 12000 * i + 3000, 6000);
            free(l); free(r);
        }
        double low = 1e9, high = 0, still = 0, twice = 0;
        for (int i = 0; i < 8; ++i) {
            low = fmin(low, step[0][i]); high = fmax(high, step[0][i]);
            still = fmax(still, fabs(step[1][i] / step[1][0] - 1)); twice = fmax(twice, fabs(step[2][i] / step[0][i] - 2));
        }
        CHECK(high > 1.2 * low, "a random LFO moves the level (%.4f to %.4f)", low, high);
        /* the values are Studio's: a 32-bit generator that starts at 0 and moves on once a step of 100 samples of 44.1 kHz, read
           at the step a turn is seen at, here 4 Hz (fixes.py, "random LFOs draw from Studio's list") */
        static const int seen[7] = {111, 221, 331, 442, 552, 662, 772};   /* (441 is an edge, where single precision falls short) */
        double apart = 0;
        for (int i = 0; i < 7; ++i) {
            uint32_t state = 0;
            for (int s = 0; s <= seen[i]; ++s) state = state * 1664525u + 1013904223u;
            apart = fmax(apart, fabs(step[0][i + 1] / step[0][0] - (0.5 + 0.4 * state / 4294967296.0) / 0.5));
        }
        CHECK(apart < 0.01, "a random LFO draws Studio's own numbers (%.4f apart)", apart);
        CHECK(still < 0.01, "a second one against it cancels it (%.5f left)", still);
        CHECK(twice < 0.01, "two voices struck together move as one (%.5f apart)", twice);
    }

    /* a modulator wired to itself reads what it gave last (fixes.py, "a modulator that drives itself"): an envelope that
       stands at 0.95 and takes half of itself off its own level comes to 0.95 / 1.475, as loud as with its Level there */
    {
        static const char *const wires[2] = {"source=\"Envelope 2:0\" dest=\"Envelope 2:4\" weight=\"-0.5\"", "source=\"Envelope 2:0\" dest=\"Envelope 2:4\" weight=\"0.0\""};
        double level[2] = {0, 0};
        for (int k = 0; k < 2; ++k) {
            float *l = NULL, *r = NULL;
            third_from = "\"Envelope 2 Level\" value=\"1.0\"";
            third_to = k ? "\"Envelope 2 Level\" value=\"0.677966\"" : third_from;
            t = open_changed_twice(laws, "wave/sine.equatorpreset", "source=\"Amp Envelope:0\" dest=\"Output Mixer Gain:0\" weight=\"1.0\"",
                                   "source=\"Envelope 2:0\" dest=\"Output Mixer Gain:0\" weight=\"1.0\"",
                                   "source=\"Glidetracking:0\" dest=\"Source 6:1\" weight=\"1.0\"", wires[k], 48000, NULL, why);
            third_from = third_to = NULL;
            CHECK(t != NULL, "an envelope wired to itself opens (%s)", t ? "" : why);
            if (!t) break;
            tropic_note_on(t, 0, 2, 60, 100);
            play(t, 48000, 8.0, 256, &l, &r);
            tropic_close(t);
            level[k] = rms(l + 360000, 24000);
            free(l); free(r);
        }
        CHECK(level[1] > 0.001 && fabs(20 * log10(level[0] / level[1])) < 0.02, "it settles where it holds itself (%+.3f dB)", 20 * log10(level[0] / level[1]));
    }

    /* a note's envelopes go in steps of 100 samples of 44.1 kHz (fixes.py, "envelopes go in steps", "a note's envelopes fade
       in"): one that loops falls to nothing whatever its Sustain; one whose attack is nothing waits at a quarter of its Level knob
       for its first two steps, and one with an attack of a step or more waits at nothing */
    {
        static const char *const attacks[3] = {"\"Envelope 2 Attack\" value=\"0.0\"", "\"Envelope 2 Attack\" value=\"0.0\"", "\"Envelope 2 Attack\" value=\"0.01\""};
        double low = 1e9, high = 0, early[3] = {0, 0, 0}, late[3] = {0, 0, 0};
        for (int k = 0; k < 3; ++k) {
            float *l = NULL, *r = NULL;
            third_from = k ? "\"Envelope 2 Attack\" value=\"0.0\"" : "\"Envelope 2 Repeat Type\" value=\"0.0\"";
            third_to = k ? attacks[k] : "\"Envelope 2 Repeat Type\" value=\"2.0\"";
            t = open_changed_twice(laws, "wave/sine.equatorpreset", "source=\"Amp Envelope:0\" dest=\"Output Mixer Gain:0\" weight=\"1.0\"",
                                   "source=\"Envelope 2:0\" dest=\"Output Mixer Gain:0\" weight=\"1.0\"",
                                   "\"Envelope 2 Decay\" value=\"0.3066279292106628\"", "\"Envelope 2 Decay\" value=\"0.1\"", 48000, NULL, why);
            third_from = third_to = NULL;
            CHECK(t != NULL, "an envelope that loops or starts at once opens (%s)", t ? "" : why);
            if (!t) break;
            tropic_note_on(t, 0, 2, 108, 100);
            play(t, 48000, 2.0, 256, &l, &r);
            tropic_close(t);
            if (k == 0)
                for (long i = 24000; i + 240 <= 96000; i += 240) { low = fmin(low, rms(l + i, 240)); high = fmax(high, rms(l + i, 240)); }
            early[k] = rms(l + 110, 70); late[k] = rms(l + 600, 240);
            free(l); free(r);
        }
        CHECK(high > .001 && low < .05 * high, "an envelope's loop falls to nothing (%.3f of the top)", low / high);
        CHECK(late[1] > .001 && early[1] > .02 * late[1] && early[1] < .5 * late[1], "an attack of nothing waits at a quarter (%.3f of what follows)", early[1] / late[1]);
        CHECK(late[2] > .001 && early[2] < .005 * late[2], "a longer attack waits at nothing (%.4f of what follows)", early[2] / late[2]);
    }

    /* the volume envelope starts the same way, its Level knob coming in over four steps; what is wired to its Level is there at once
       (fixes.py, "a note's envelopes fade in", "the volume envelope goes in steps") */
    {
        static const double waits[3] = {0.25, 1.0, 0.0};
        for (int k = 0; k < 3; ++k) {
            float *l = NULL, *r = NULL;
            t = open_changed_twice(laws, "wave/sine.equatorpreset",
                                   k == 1 ? "\"Amp Envelope Level\" value=\"1.0\"" : "\"Amp Envelope Attack\" value=\"0.0\"",
                                   k == 1 ? "\"Amp Envelope Level\" value=\"0.0\"" : k ? "\"Amp Envelope Attack\" value=\"0.02\"" : "\"Amp Envelope Attack\" value=\"0.0\"",
                                   "source=\"Glidetracking:0\" dest=\"Source 6:1\" weight=\"1.0\"",
                                   k == 1 ? "source=\"Strike 1:0\" dest=\"Amp Envelope:4\" weight=\"1.0\"" : "source=\"Glidetracking:0\" dest=\"Source 6:1\" weight=\"1.0\"", 48000, NULL, why);
            CHECK(t != NULL, "a volume envelope opens (%s)", t ? "" : why);
            if (!t) break;
            tropic_note_on(t, 0, 2, 108, 100);
            play(t, 48000, 0.2, 256, &l, &r);
            tropic_close(t);
            const double early = rms(l + 125, 70), late = rms(l + 4800, 240);
            CHECK(late > .001 && fabs(early / late - waits[k]) < .03, "a note's second step is at %.2f of its level (%.3f)", waits[k], early / late);
            free(l); free(r);
        }
    }

    /* an LFO and a filter's cutoff go in the same steps, with a line between: the first starts from nothing, or from the knob
       (fixes.py, "an LFO goes in steps", "a cutoff goes in straight lines of Hz"). Each against the same note without its wire */
    {
        static const char *const spare = "source=\"Glidetracking:0\" dest=\"Source 6:1\" weight=\"1.0\"", *const straight = "<PRESS0>\n    <CURVE_STATE/>";
        static const char *const bent = "<PRESS0>\n    <CURVE_STATE>\n      <NODE x=\"0.0\" y=\"0.0\" coef=\"-1.0\"/>\n      <NODE x=\"1.0\" y=\"1.0\"/>\n    </CURVE_STATE>";
        static const char *const wires[3] = {"source=\"LFO 1:0\" dest=\"Source 1:0\" weight=\"-0.6\"", "source=\"Envelope 2:0\" dest=\"Filter 1:0\" weight=\"-1.0\"",
                                             "source=\"Press 1:0\" dest=\"Source 1:0\" weight=\"-0.6\""};
        for (int k = 0; k < 3; ++k) {
            float *l[2] = {NULL, NULL}, *r = NULL;
            for (int wired = 0; wired < 2; ++wired) {
                if (k == 1) { third_from = "id=\"Filter 1 Cutoff\" value=\"0.5\""; third_to = "id=\"Filter 1 Cutoff\" value=\"0.9\""; }
                t = k == 1 ? open_changed_twice(laws, "filter/type 7 res 0.7.equatorpreset", "id=\"Filter 1 Resonance\" value=\"0.7\"", "id=\"Filter 1 Resonance\" value=\"0.1\"",
                                                spare, wired ? wires[k] : spare, 44100, NULL, why)
                           : open_changed_twice(laws, "wave/sine.equatorpreset", straight, k == 2 && wired ? bent : straight,
                                                spare, wired || k == 2 ? wires[k] : spare, 44100, NULL, why);
                third_from = third_to = NULL;
                CHECK(t != NULL, "a sound for the steps opens (%s)", t ? "" : why);
                if (!t) break;
                tropic_note_on(t, 0, 2, 108, 100);
                if (k == 2) { play(t, 44100, 0.2, 256, &l[wired], &r); free(l[wired]); free(r); tropic_press(t, 0, 2, 127); }
                play(t, 44100, 0.1, 256, &l[wired], &r);
                tropic_close(t);
                free(r);
            }
            if (l[0] && l[1]) {
                const double first = rms(l[1], 42) / rms(l[0], 42), second = rms(l[1] + 130, 42) / rms(l[0] + 130, 42);
                if (k == 0) CHECK(first > 1.5 * second, "an LFO comes from nothing in a note's first step (%.3f, then %.3f)", first, second);
                if (k == 1) CHECK(rms(l[1] + 63, 21) / rms(l[0] + 63, 21) > 2.5 * second,   /* (on a line of the knob it is down far sooner) */
                                  "a cutoff goes down on a straight line of Hz (%.3f, then %.3f)", rms(l[1] + 63, 21) / rms(l[0] + 63, 21), second);
                /* a press goes to its new place in a straight line, whatever its curve (fixes.py, "a touch's curve bends where it goes, not its way") */
                if (k == 2) CHECK(fabs(left_over(l[1], l[0], 1200)) < 0.01, "a bent press goes there as a straight one does (%.4f left over)", left_over(l[1], l[0], 1200));
            }
            free(l[0]); free(l[1]);
        }
    }

    /* a ladder is made louder with its resonance where the sound comes in: what its poles hold keeps the loudness it had
       (fixes.py, "the ladder's gain is at its input", "a resonance goes in straight lines") */
    {
        static const char *const spare = "source=\"Glidetracking:0\" dest=\"Source 6:1\" weight=\"1.0\"";
        float *l[2] = {NULL, NULL}, *r = NULL;
        for (int wired = 0; wired < 2; ++wired) {
            third_from = "id=\"Filter 1 Cutoff\" value=\"0.5\""; third_to = "id=\"Filter 1 Cutoff\" value=\"0.25\"";
            t = open_changed_twice(laws, "filter/type 7 res 0.7.equatorpreset", "id=\"Filter 1 Type\" value=\"7.0\"", "id=\"Filter 1 Type\" value=\"0.0\"",
                                   spare, wired ? "source=\"Envelope 2:0\" dest=\"Filter 1:1\" weight=\"-0.9\"" : spare, 44100, NULL, why);
            third_from = third_to = NULL;
            CHECK(t != NULL, "a ladder for the moving resonance opens (%s)", t ? "" : why);
            if (!t) break;
            tropic_note_on(t, 0, 2, 72, 100);
            play(t, 44100, 0.1, 256, &l[wired], &r);
            tropic_close(t);
            free(r);
        }
        if (l[0] && l[1]) {
            const double held = rms(l[1] + 252, 126) / rms(l[0] + 252, 126);
            CHECK(held > 0.55, "a ladder keeps the loudness it was filled with while its resonance falls (%.3f)", held);
        }
        free(l[0]); free(l[1]);
    }

    /* a shaper's bias is a soft push under the note's start, and what is shaped comes back 6.25 samples late
       (fixes.py, "a bias is heard as it comes", "a bias rises on one slope", "the shaper comes back late") */
    {
        static const char *const spare = "source=\"Glidetracking:0\" dest=\"Source 6:1\" weight=\"1.0\"";
        float *l[3] = {NULL, NULL, NULL}, *r = NULL;
        for (int k = 0; k < 3; ++k) {
            third_from = k == 2 ? "id=\"Filter 1 Enabled\" value=\"1.0\"" : "id=\"Filter 1 Waveshaper Bias\" value=\"0.0\"";
            third_to = k == 2 ? "id=\"Filter 1 Enabled\" value=\"0.0\"" : k ? "id=\"Filter 1 Waveshaper Bias\" value=\"1.0\"" : third_from;
            t = open_changed_twice(laws, "filter/type 7 res 0.7.equatorpreset", "id=\"Filter 1 Type\" value=\"7.0\"", "id=\"Filter 1 Type\" value=\"14.0\"",
                                   spare, spare, 44100, NULL, why);
            third_from = third_to = NULL;
            CHECK(t != NULL, "a shaper opens (%s)", t ? "" : why);
            if (!t) break;
            tropic_note_on(t, 0, 2, 60, 100);
            play(t, 44100, 0.2, 256, &l[k], &r);
            tropic_close(t);
            free(r);
        }
        if (l[0] && l[1] && l[2]) {
            double push = 0, best = 0; int late = -1;
            for (int i = 0; i < 1685; ++i) push += (l[1][i] - l[0][i]) / 1685;   /* ten turns of the note */
            for (int by = 0; by < 20; ++by) {
                double sum = 0;
                for (int i = 4000; i < 8000; ++i) sum += l[0][i] * l[2][i - by];
                if (sum > best) { best = sum; late = by; }
            }
            CHECK(push > 0.15 * rms(l[0], 1685), "a shaper's bias pushes as a note begins (%.4f of %.4f)", push, rms(l[0], 1685));
            CHECK(late == 6, "what is shaped is 6 samples late (%d)", late);
        }
        for (int k = 0; k < 3; ++k) free(l[k]);
    }

    /* a Multi-mod that runs free moves another one's speed; one of a note's cannot, so that wire is left out and counted */
    {
        float *heard[3] = {NULL, NULL, NULL};
        int left[3] = {-1, -1, -1};
        for (int k = 0; k < 3; ++k) {
            float *r = NULL;
            third_from = "\"Multi-mod 1 Trigger Enabled\" value=\"0.0\"";
            third_to = k == 2 ? "\"Multi-mod 1 Trigger Enabled\" value=\"1.0\"" : third_from;
            t = open_changed_twice(laws, "wave/sine.equatorpreset", "source=\"Glidetracking:0\" dest=\"Source 1:1\"", "source=\"Multi-mod 2:0\" dest=\"Source 1:1\"",
                                   "source=\"Glidetracking:0\" dest=\"Source 6:1\" weight=\"1.0\"",
                                   k ? "source=\"Multi-mod 1:0\" dest=\"Multi-mod 2:0\" weight=\"-0.4\"" : "source=\"Multi-mod 1:0\" dest=\"Multi-mod 2:0\" weight=\"0.0\"", 48000, NULL, why);
            third_from = third_to = NULL;
            CHECK(t != NULL, "two Multi-mods wired together open (%s)", t ? "" : why);
            if (!t) break;
            left[k] = tropic_left_out(t);
            tropic_note_on(t, 0, 2, 60, 100);
            n = play(t, 48000, 1.0, 256, &heard[k], &r);
            tropic_close(t);
            free(r);
        }
        if (heard[0] && heard[1] && heard[2]) {
            double moved = 0, same = 0;
            for (long i = 0; i < n; ++i) { moved = fmax(moved, fabs(heard[1][i] - heard[0][i])); same = fmax(same, fabs(heard[2][i] - heard[0][i])); }
            CHECK(left[0] == 0 && left[1] == 0 && moved > 0.01, "a free Multi-mod moves another's speed (%.4f, left out %d)", moved, left[1]);
            CHECK(left[2] == 1 && same < 1e-6, "one of a note's does not, and is counted as left out (%.4f, %d)", same, left[2]);
        }
        for (int k = 0; k < 3; ++k) free(heard[k]);
    }

    /* unison goes out from the note: two voices are the note and one step above it, three have one a step below too; and once a
       source's FM amount is above 0, though nothing modulates it, they all play in the middle */
    for (int k = 0; k < 4; ++k) {
        char from[400], to[400];
        const char *const shape = "<PARAM id=\"Source 1 Wavetable Stereo Spread\" value=\"%s\"/>\n  <PARAM id=\"Source 1 Wavetable Unison\" value=\"%s\"/>";
        const char *const fm = "<PARAM id=\"Source 1 FM Source Amount 1\" value=\"0.0\"/>";
        snprintf(from, sizeof from, shape, "0.0", "0.0");
        snprintf(to, sizeof to, shape, k < 2 ? "0.0" : "1.0", k == 1 ? "0.5" : "0.15");
        third_from = "<PARAM id=\"Source 1 Wavetable Detune\" value=\"0.1000000014901161\"/>";
        third_to = "<PARAM id=\"Source 1 Wavetable Detune\" value=\"0.5\"/>";
        t = open_changed_twice(laws, "wave/sine.equatorpreset", from, to, fm, k == 3 ? "<PARAM id=\"Source 1 FM Source Amount 1\" value=\"0.001\"/>" : fm, 48000, NULL, why);
        third_from = third_to = NULL;
        CHECK(t != NULL, "a sine with unison opens (%s)", t ? "" : why);
        if (!t) break;
        float *l = NULL, *r = NULL;
        tropic_note_on(t, 0, 2, 69, 127);
        n = play(t, 48000, 1.0, 256, &l, &r);
        tropic_close(t);
        if (k < 2) {
            const double note = pitch_level(l + 9600, 24000, 440), above = pitch_level(l + 9600, 24000, 440 * 1.025),
                below = pitch_level(l + 9600, 24000, 440 / 1.025), middle = pitch_level(l + 9600, 24000, 440 * sqrt(1.025));
            CHECK(note > 0.001 && above > 0.8 * note && middle < 0.1 * note && (k ? below > 0.8 * note : below < 0.1 * note),
                  "%d unison voices: %.4f on the note, %.4f a step above, %.4f a step below", k + 2, note, above, below);
        }
        else {
            const double apart = left_over(l + 9600, r + 9600, 24000);
            CHECK(rms(l + 9600, 24000) > 0.001 && (k == 3 ? apart < 1e-4 : apart > 0.5), "unison %s (%.4f between the ears)", k == 3 ? "closes with FM" : "spreads", apart);
        }
        free(l); free(r);
    }

    /* a note's Multi-mod goes in steps of a hundred samples of 44.1 kHz: five semitones up for its first half and back, which
       leaves the note ahead by 7.36 turns, for it comes in at a quarter, a half and then in full (fixes.py, "a note's
       Multi-mods fade in"); one more point on its left edge holds it for a step more, 0.33 of a turn */
    {
        double ahead[3] = {0, 0, 0};
        const char *const multi = "<PARAM id=\"Multi-mod 1 Mode\" value=\"%d.0\"/>\n  <PARAM id=\"Multi-mod 1 Trigger Enabled\" value=\"%d.0\"/>\n"
            "  <PARAM id=\"Multi-mod 1 Release Enabled\" value=\"0.0\"/>\n  <PARAM id=\"Multi-mod 1 Level\" value=\"1.0\"/>\n"
            "  <PARAM id=\"Multi-mod 1 BPM Sync Enabled\" value=\"0.0\"/>\n  <PARAM id=\"Multi-mod 1 Polarity\" value=\"0.0\"/>\n"
            "  <PARAM id=\"Multi-mod 1 Frequency\" value=\"%s\"/>";
        for (int k = 0; k < 3; ++k) {
            char from[700], to[700];
            snprintf(from, sizeof from, multi, 2, 0, "0.4999999701976776"); snprintf(to, sizeof to, multi, 0, 1, "0.25");
            third_from = "<NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/>\n      <NODE x=\"0.5\" y=\"1.0\" coef=\"0.0\"/>\n      <NODE x=\"1.0\" y=\"0.0\"/>";
            third_to = k < 2 ? "<NODE x=\"0.0\" y=\"1.0\" coef=\"0.0\"/><NODE x=\"0.5\" y=\"1.0\" coef=\"0.0\"/><NODE x=\"0.5\" y=\"0.0\" coef=\"0.0\"/><NODE x=\"1.0\" y=\"0.0\"/>"
                : "<NODE x=\"0.0\" y=\"1.0\" coef=\"0.0\"/><NODE x=\"0.0\" y=\"1.0\" coef=\"0.0\"/><NODE x=\"0.5\" y=\"1.0\" coef=\"0.0\"/><NODE x=\"0.5\" y=\"0.0\" coef=\"0.0\"/><NODE x=\"1.0\" y=\"0.0\"/>";
            t = open_changed_twice(laws, "wave/sine.equatorpreset", from, to, "source=\"Glidetracking:0\" dest=\"Source 6:1\" weight=\"1.0\"",
                                   k ? "source=\"Multi-mod 1:0\" dest=\"Source 1:1\" weight=\"0.1041666667\"" : "source=\"Multi-mod 1:0\" dest=\"Source 1:1\" weight=\"0.0\"", 48000, NULL, why);
            third_from = third_to = NULL;
            CHECK(t != NULL, "a Multi-mod on a pitch opens (%s)", t ? "" : why);
            if (!t) break;
            float *l = NULL, *r = NULL;
            tropic_note_on(t, 0, 2, 69, 127);
            play(t, 48000, 1.0, 256, &l, &r);
            tropic_close(t);
            double re = 0, im = 0;
            for (long i = 12000; i < 36000; ++i) { const double a = 2 * 3.141592653589793 * 440 * i / 48000; re += l[i] * cos(a); im += l[i] * sin(a); }
            ahead[k] = atan2(re, im) / (2 * 3.141592653589793);
            free(l); free(r);
        }
        const double once = ahead[1] - ahead[0], twice = ahead[2] - ahead[1];
        CHECK(fabs(once - floor(once) - 0.356) < 0.012, "a Multi-mod goes in steps (%.3f of a turn ahead)", once - floor(once));
        CHECK(fabs(twice - floor(twice) - 0.334) < 0.012, "a second point on its edge holds it for a step (%.3f of a turn more)", twice - floor(twice));
    }

    /* a bend c in a wire's curve turns the way f along its segment into f / (f + (1 - f) (1 + c) / (1 - 0.9 c)), whether the segment
       rises or falls: a half-hard note's strike moves the pitch through a quarter, an octave */
    {
        static const struct { const char *from, *bend, *to; double c; } bent[4] = {{"0.0", "0.0", "1.0", 0}, {"0.0", "0.6", "1.0", 0.6}, {"0.0", "-0.6", "1.0", -0.6}, {"1.0", "0.6", "0.0", 0.6}};
        const char *const spare = "<CONNECTION source=\"Glidetracking:0\" dest=\"Source 6:1\" weight=\"1.0\">";
        double half = 0;
        for (int k = 0; k < 4; ++k) {
            char wire[500];
            snprintf(wire, sizeof wire, "<CONNECTION source=\"Strike 1:0\" dest=\"Source 1:1\" weight=\"0.25\"><CURVE_STATE><NODE x=\"0.0\" y=\"%s\" coef=\"%s\"/>"
                     "<NODE x=\"1.0\" y=\"%s\" coef=\"0.0\"/></CURVE_STATE></CONNECTION>%s", bent[k].from, bent[k].bend, bent[k].to, spare);
            t = open_changed(laws, "wave/sine.equatorpreset", spare, wire, 48000, NULL, why);
            CHECK(t != NULL, "a bent wire opens (%s)", t ? "" : why);
            if (!t) break;
            float *l = NULL, *r = NULL;
            tropic_note_on(t, 0, 2, 57, 64);
            play(t, 48000, 1.0, 256, &l, &r);
            tropic_close(t);
            const double up = log2(pitch(l + 9600, 36000, 48000) / 220.0);
            if (k == 0) half = up;
            const double way = half / (half + (1 - half) * (1 + fabs(bent[k].c)) / (1 - 0.9 * fabs(bent[k].c))),
                back = half / (half + (1 - half) * (1 - 0.9 * fabs(bent[k].c)) / (1 + fabs(bent[k].c)));
            const double due = k == 0 ? half : k == 1 ? way : k == 2 ? back : 1 - way;
            CHECK(half > 0.1 && half < 0.9 && fabs(up - due) < 0.004, "a bend of %.1f gives %.3f of an octave, not %.3f", bent[k].c, up, due);
            free(l); free(r);
        }
    }

    /* a grain source's rate rises half a second into the note, from 1 grain a second to 10.9: the next grain comes a whole new gap,
       4403 frames, after the rate has risen, not at once */
    {
        const tropic_assets noise = {find_noise, NULL, NULL};
        t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>",
                               "<PARAM id=\"Source 4 Type\" value=\"3.0\"/><PARAM id=\"Source 4 Granular Rate\" value=\"0.0\"/><PARAM id=\"Source 4 Granular Grain Size\" value=\"0.0\"/>",
                               "source=\"Glidetracking:0\" dest=\"Source 5:1\" weight=\"1.0\"", "source=\"Press 1:0\" dest=\"Source 4:15\" weight=\"0.1\"", 48000, &noise, why);
        CHECK(t != NULL, "grains with a press on their rate open (%s)", t ? "" : why);
        if (t) {
            float *a = NULL, *b = NULL, *r = NULL;
            tropic_note_on(t, 0, 2, 69, 127);
            const long before = play(t, 48000, 0.5, 256, &a, &r);
            free(r);
            tropic_press(t, 0, 2, 127);
            const long after = play(t, 48000, 0.5, 256, &b, &r);
            tropic_close(t);
            long second = 0;
            while (second < after && fabsf(b[second]) < 1e-6f) ++second;
            CHECK(rms(a, before) > 0.0001 && rms(a + before - 4800, 4800) < 1e-6 && second > 4403 && second < 4403 + 1400,
                  "a shorter gap between grains counts from the moment the rate rises (%ld frames after the press)", second);
            free(a); free(b); free(r);
        }
    }

    /* a key curve is read a hair above the key (fixes.py, "key tracking reads a hair above the key"): one that jumps up between
       key 60 and that hair is up on key 60 already, and still down on key 59 */
    {
        double level[2] = {0, 0};
        for (int k = 0; k < 2; ++k) {
            float *l = NULL, *r = NULL;
            t = open_changed(laws, "keytrack/kind 0 on the level.equatorpreset", "dest=\"Source 1:0\" weight=\"0.6\">\n      <CURVE_STATE>\n        <NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/>\n",
                             "dest=\"Source 1:0\" weight=\"0.6\">\n      <CURVE_STATE>\n        <NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/>\n"
                             "        <NODE x=\"0.47250\" y=\"0.0\" coef=\"0.0\"/>\n        <NODE x=\"0.47255\" y=\"1.0\" coef=\"0.0\"/>\n", 48000, NULL, why);
            CHECK(t != NULL, "a key curve with a jump opens (%s)", t ? "" : why);
            if (!t) break;
            tropic_note_on(t, 0, 2, 59 + k, 127);
            play(t, 48000, 0.5, 256, &l, &r);
            tropic_close(t);
            level[k] = rms(l + 12000, 12000);
            free(l); free(r);
        }
        CHECK(level[1] > 1.2 * level[0], "a key curve is read a hair above the key (%.4f on 60, %.4f on 59)", level[1], level[0]);
    }

    /* the state-variable filters (fixes.py, "the state-variable filters are Studio's own"): what comes out of types 7 to 12 is
       the open sound put through the two written out here, a plain loop and two trapezoidal stages, at Cutoff 0.8 and Resonance 0.95 */
    {
        float *open = NULL;
        for (int type = 6; type < 13; ++type) {
            size_t size = 0;
            char *text = slurp(laws, "filter/type 7 res 0.7.equatorpreset", &size);
            char *whole = text ? calloc(size + 128, 1) : NULL;
            if (whole) memcpy(whole, text, size);
            free(text);
            static const char *const names[4] = {"Type", "Cutoff", "Resonance", "Enabled"};
            char values[4][8] = {"", "0.8", "0.95", "1.0"};
            snprintf(values[0], sizeof values[0], "%d.0", type == 6 ? 7 : type);
            if (type == 6) strcpy(values[3], "0.0");
            for (int k = 0; whole && k < 4; ++k) {
                char name[48];
                snprintf(name, sizeof name, "id=\"Filter 1 %s\" value=\"", names[k]);
                char *at = strstr(whole, name);
                CHECK(at != NULL, "the made-up filter preset has its filter's %s", names[k]);
                if (!at) continue;
                at += strlen(name);
                char *end = strchr(at, '"');
                memmove(at + strlen(values[k]), end, strlen(end) + 1);
                memcpy(at, values[k], strlen(values[k]));
            }
            t = whole ? tropic_open(whole, strlen(whole), 48000, NULL, why, sizeof why) : NULL;
            free(whole);
            CHECK(t != NULL, "a filter of type %d opens (%s)", type, t ? "" : why);
            if (!t) break;
            float *l = NULL, *r = NULL;
            tropic_note_on(t, 0, 2, 36, 100);
            n = play(t, 48000, 2.0, 256, &l, &r);
            tropic_close(t);
            free(r);
            if (type == 6) { open = l; continue; }
            const double w = 2 * 3.141592653589793 * 20 * pow(750, 0.8) / 48000;
            const double f = w * (0.94390865 + w * (0.05672443 + w * (0.02333388 - 0.00159265 * w))), g = tan(w / 2);
            double band[2] = {0, 0}, low[2] = {0, 0}, left = 0, all = 0;
            for (int i = 0; i < n; ++i) {
                double x = open[i];
                if (type < 10) {
                    low[0] += f * band[0];
                    const double rest = x - low[0] - (2 - 1.9 * 0.95) * band[0];
                    band[0] += f * rest;
                    x = type == 7 ? low[0] : type == 8 ? 2 * band[0] : rest;
                } else for (int k = 0; k < 2; ++k) {
                    const double d = k ? 1 / 0.95 : 2 - 1.98 * 0.95, b = (band[k] + g * (x - low[k])) / (1 + g * (g + d)), lo = low[k] + g * b;
                    band[k] = 2 * b - band[k]; low[k] = 2 * lo - low[k];
                    x = type == 10 ? lo : type == 11 ? 1.2 * b : x - d * b - lo;
                }
                if (i >= 48000) { left += (l[i] - x) * (l[i] - x); all += x * x; }
            }
            CHECK(all > 0 && sqrt(left / all) < 0.01, "a filter of type %d is Studio's (%.5f of it left over)", type, sqrt(left / all));
            free(l);
        }
        free(open);
    }

    /* the square and the pulse begin each turn with their low half (fixes.py, "the pulse starts low"), so held against the
       sine, which begins going up, they run against it */
    for (int way = 0; way < 2; ++way) {
        static const char *const wave[2] = {"<SLOT%d id=\"square\" name=\"\"/>", "<SLOT%d id=\"pulse\" name=\"\"/>"};
        float *l[2] = {NULL, NULL}, *r = NULL;
        int opened = 1;
        for (int k = 0; k < 2 && opened; ++k) {
            size_t size = 0;
            char *text = slurp(laws, "wave/sine.equatorpreset", &size);
            char *whole = text ? calloc(size + 65, 1) : NULL;
            if (whole) memcpy(whole, text, size);
            free(text);
            for (int slot = 0; whole && k && slot < 6; ++slot) {
                char from[48], to[48];
                snprintf(from, sizeof from, "<SLOT%d id=\"sine\" name=\"\"/>", slot);
                snprintf(to, sizeof to, wave[way], slot);
                char *at = strstr(whole, from);
                if (!at) continue;
                memmove(at + strlen(to), at + strlen(from), strlen(at + strlen(from)) + 1);
                memcpy(at, to, strlen(to));
            }
            t = whole ? tropic_open(whole, strlen(whole), 48000, NULL, why, sizeof why) : NULL;
            free(whole);
            CHECK(t != NULL, "a %s opens (%s)", k == 0 ? "sine" : way ? "pulse" : "square", t ? "" : why);
            opened = t != NULL;
            if (!t) break;
            tropic_note_on(t, 0, 2, 60, 100);
            play(t, 48000, 0.5, 256, &l[k], &r);
            tropic_close(t);
            free(r); r = NULL;
        }
        if (opened) {
            double both = 0, alone = 0;
            for (int i = 4800; i < 24000; ++i) { both += (double) l[0][i] * l[1][i]; alone += (double) l[0][i] * l[0][i]; }
            CHECK(alone > 0 && both / alone < -0.5, "the %s begins low, against a sine (%.2f of it)", way ? "pulse" : "square", both / alone);
        }
        free(l[0]); free(l[1]);
    }

    /* zones that take turns sound one after another, note after note: the first here is a sine, the second silent */
    {
        const tropic_assets turns = {find_hardest, NULL, NULL};
        float *l = NULL, *r = NULL;
        t = open_changed(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>", 48000, &turns, why);
        CHECK(t != NULL, "made-up zones that take turns open (%s)", t ? "" : why);
        if (t) {
            double loud[4];
            for (int k = 0; k < 4; ++k) { tropic_note_on(t, 48000 * k, 2, 66, 127); tropic_note_off(t, 48000 * k + 19200, 2, 66, 64); }
            n = play(t, 48000, 4.0, 256, &l, &r);
            tropic_close(t);
            for (int k = 0; k < 4; ++k) loud[k] = rms(l + 48000 * k + 4800, 9600);
            CHECK(loud[0] > 1e-3 && loud[1] < 1e-5 && loud[2] > 1e-3 && loud[3] < 1e-5, "zones take turns (%.5f, %.5f, %.5f, %.5f)", loud[0], loud[1], loud[2], loud[3]);
            free(l); free(r);
        }
    }

    /* the tape delay brightens what comes round again as it does what comes in: at Feedback 0.5 each echo of a high note is
       half as loud as the one before (it was a quarter) */
    {
        float *l = NULL, *r = NULL;
        t = open_changed(laws, "fx moved/press on the chorus mix.equatorpreset", "<PARAM id=\"Effect 1 Type\" value=\"4.0\"/>",
                         "<PARAM id=\"Effect 1 Type\" value=\"6.0\"/><PARAM id=\"Effect 1 Model Delay Model\" value=\"2.0\"/>"
                         "<PARAM id=\"Effect 1 Model Delay Feedback\" value=\"0.5\"/><PARAM id=\"Effect 1 Model Delay Dry / Wet\" value=\"1.0\"/><PARAM id=\"Effect 1 Model Delay Slew\" value=\"0.0\"/>"
                         "<PARAM id=\"Effect 1 Delay Left Length\" value=\"0.25\"/><PARAM id=\"Effect 1 Delay Right Length\" value=\"0.25\"/>"
                         "<PARAM id=\"Effect 1 Delay BPM Sync Enabled\" value=\"0.0\"/>", 48000, NULL, why);
        CHECK(t != NULL, "a made-up tape delay opens (%s)", t ? "" : why);
        if (t) {
            tropic_bend(t, 0, 2, 8192);
            tropic_note_on(t, 96000, 2, 96, 100);   /* once its time has settled */
            tropic_note_off(t, 105600, 2, 96, 64);
            n = play(t, 48000, 5.0, 256, &l, &r);
            tropic_close(t);
            const double second = pitch_level(l + 96000 + 48000, 14400, 2093.0045), third = pitch_level(l + 96000 + 72000, 14400, 2093.0045);
            CHECK(second > 1e-4 && fabs(20 * log10(third / second) + 6.02) < 0.5, "a tape echo loses 6 dB each time round (%.6f, then %.6f)", second, third);
            free(l); free(r);
        }
    }

    /* the model delay's time, Tone and ping pong. In step with the tempo it takes one of 29 note lengths: at 120 beats a
       minute 0.57254 is a beat and 0.54215 a dotted eighth (it was one of 17). Tone in model 1 is how long each value is
       held, 64 samples for each second of delay at Tone 0 (it was 32 at any length); in model 0 it is how many bits are kept,
       so at Tone 0 the least sound is a square of 1/256. In ping pong the first echo stays on its own side at Width 1, and at
       Width 0 it comes from the middle (fixes.py, "the delay's width in ping pong") */
    for (int way = 0; way < 8; ++way) {
        static const struct { const char *model, *length, *sync, *tone, *pong, *level; int key; double held; } is[8] = {
            {"1.0", "0.57254", "1.0", "1.0", "0.0", "0.66", 72, 0.1}, {"1.0", "0.54215", "1.0", "1.0", "0.0", "0.66", 72, 0.1},
            {"1.0", "0.5", "0.0", "0.0", "0.0", "0.66", 60, 2.0}, {"1.0", "0.25", "0.0", "0.0", "0.0", "0.66", 60, 2.0},
            {"0.0", "0.1", "0.0", "0.0", "0.0", "0.0001", 60, 2.0}, {"0.0", "0.1", "0.0", "1.0", "0.0", "0.0001", 60, 2.0},
            {"1.0", "0.25", "0.0", "1.0", "1.0", "0.66", 36, 0.3}, {"1.0", "0.25", "0.0", "1.0", "1.0", "0.66", 36, 0.3}};
        char more[1024], level[80];
        snprintf(more, sizeof more, "<PARAM id=\"Effect 1 Type\" value=\"6.0\"/><PARAM id=\"Effect 1 Model Delay Model\" value=\"%s\"/>"
                 "<PARAM id=\"Effect 1 Model Delay Feedback\" value=\"0.0\"/><PARAM id=\"Effect 1 Model Delay Dry / Wet\" value=\"1.0\"/>"
                 "<PARAM id=\"Effect 1 Model Delay Slew\" value=\"0.0\"/><PARAM id=\"Effect 1 Model Delay Tone\" value=\"%s\"/>"
                 "<PARAM id=\"Effect 1 Model Delay Ping Pong Enabled\" value=\"%s\"/><PARAM id=\"Effect 1 Model Delay Width\" value=\"%s\"/>"
                 "<PARAM id=\"Effect 1 Delay Left Length\" value=\"%s\"/><PARAM id=\"Effect 1 Delay Right Length\" value=\"%s\"/>"
                 "<PARAM id=\"Effect 1 Delay BPM Sync Enabled\" value=\"%s\"/>", is[way].model, is[way].tone, is[way].pong, way == 7 ? "0.0" : "1.0", is[way].length, is[way].length, is[way].sync);
        snprintf(level, sizeof level, "<PARAM id=\"Source 1 Level\" value=\"%s\"/>", is[way].level);
        float *l = NULL, *r = NULL;
        t = open_changed_twice(laws, "fx moved/press on the chorus mix.equatorpreset", "<PARAM id=\"Effect 1 Type\" value=\"4.0\"/>", more,
                               "<PARAM id=\"Source 1 Level\" value=\"0.6596946120262146\"/>", level, 48000, NULL, why);
        CHECK(t != NULL, "a made-up delay by its Tone opens (%s)", t ? "" : why);
        if (!t) break;
        tropic_bend(t, 0, 2, 8192);
        tropic_note_on(t, 96000, 2, is[way].key, 127);
        tropic_note_off(t, 96000 + (long) (48000 * is[way].held), 2, is[way].key, 64);
        n = play(t, 48000, 5.0, 256, &l, &r);
        tropic_close(t);
        if (way < 2) {
            long at = 96000;
            while (at < n && fabsf(l[at]) < 1e-3f) ++at;
            CHECK(fabs((at - 96000) / 48000.0 - (way ? 0.375 : 0.5)) < 0.003, "a synced delay of %s comes after %.4f s", is[way].length, (at - 96000) / 48000.0);
        } else if (way < 4) {
            const double note = pitch_level(l + 158400, 28800, 261.6255653), coarse = pitch_level(l + 158400, 28800, 750 - 261.6255653),
                         fine = pitch_level(l + 158400, 28800, 1500 - 261.6255653);
            CHECK(way == 2 ? coarse > 0.1 * note : coarse < 0.05 * note && fine > 0.07 * note, "a delay of %s s holds %d samples at Tone 0 (%.4f, %.4f, %.4f)",
                  way == 2 ? "1" : "0.5", way == 2 ? 64 : 32, note, coarse, fine);
        } else if (way < 6) {
            const double level = rms(l + 144000, 24000), after = rms(l + 220800, 9600);
            CHECK(way == 4 ? fabs(20 * log10(level * 256)) < 0.5 && after < 1e-6 : level < 1e-4, "model 0 at Tone %s keeps %s (%.7f, then %.9f)", is[way].tone,
                  way == 4 ? "8 bits" : "them all", level, after);
        } else {
            const double left = rms(l + 120000, 14400), right = rms(r + 120000, 14400);
            CHECK(left > 1e-3 && (way == 6 ? 20 * log10(left / right) > 15 : fabs(20 * log10(left / right)) < 0.01), "the first echo of ping pong %s (%.1f dB)",
                  way == 6 ? "stays left" : "is in the middle at Width 0", 20 * log10(left / right));
        }
        free(l); free(r);
    }

    /* the delay's crossover sends the average of the two sides back to both, in each of its three models: of an echo that
       came from the left alone, Crossover 0.5 brings back three quarters left and one quarter right. And the tape driven all
       the way gives way at 1.33, not at 0.5 */
    for (int way = 0; way < 4; ++way) {
        char more[1024];
        snprintf(more, sizeof more, "<PARAM id=\"Effect 1 Type\" value=\"6.0\"/><PARAM id=\"Effect 1 Model Delay Model\" value=\"%d.0\"/>"
                 "<PARAM id=\"Effect 1 Model Delay Feedback\" value=\"%s\"/><PARAM id=\"Effect 1 Model Delay Dry / Wet\" value=\"1.0\"/>"
                 "<PARAM id=\"Effect 1 Model Delay Crossover\" value=\"0.5\"/><PARAM id=\"Effect 1 Model Delay Slew\" value=\"0.0\"/>"
                 "<PARAM id=\"Effect 1 Model Delay Drive\" value=\"%s\"/>"
                 "<PARAM id=\"Effect 1 Delay Left Length\" value=\"0.25\"/><PARAM id=\"Effect 1 Delay Right Length\" value=\"0.25\"/>"
                 "<PARAM id=\"Effect 1 Delay BPM Sync Enabled\" value=\"0.0\"/>", way < 3 ? way : 2, way < 3 ? "0.5" : "0.0", way < 3 ? "0.0" : "1.0");
        float *l = NULL, *r = NULL;
        t = open_changed_twice(laws, "fx moved/press on the chorus mix.equatorpreset", "<PARAM id=\"Effect 1 Type\" value=\"4.0\"/>", more,
                               "<PARAM id=\"Source 1 Pan\" value=\"0.0\"/>", way < 3 ? "<PARAM id=\"Source 1 Pan\" value=\"-1.0\"/>" : "<PARAM id=\"Source 1 Pan\" value=\"0.0\"/>",
                               48000, NULL, why);
        CHECK(t != NULL, "a made-up delay opens (%s)", t ? "" : why);
        if (!t) break;
        tropic_bend(t, 0, 2, 8192);
        tropic_note_on(t, 96000, 2, 60, 127);
        tropic_note_off(t, 105600, 2, 60, 64);
        n = play(t, 48000, 4.0, 256, &l, &r);
        tropic_close(t);
        if (way < 3) {
            const double left = rms(l + 144000, 14400), right = rms(r + 144000, 14400);
            CHECK(right > 1e-4 && fabs(20 * log10(left / right) - 9.54) < 0.6, "model %d brings an echo back a quarter across (left over right %.3f)", way, left / right);
        } else {
            float top = 0;
            for (int i = 120000; i < 134400; ++i) if (fabsf(l[i]) > top) top = fabsf(l[i]);
            CHECK(top > 0.8f, "a tape driven all the way gives way late (top %.3f)", top);
        }
        free(l); free(r);
    }

    /* a touch and a strike of 64 are exactly half way: wired to Fine eight times over they raise the note by 396 cents, half
       of what 127 does (they were read as 64 of 127, 3 cents more) */
    for (int way = 0; way < 2; ++way) {
        float *l = NULL, *r = NULL;
        t = open_changed(laws, "fx moved/press on the chorus mix.equatorpreset", "<CONNECTION source=\"Press 1:0\" dest=\"Effect 1:16\" weight=\"1.0\">",
                         way ? "<CONNECTION source=\"Strike 2:0\" dest=\"Source 1:2\" weight=\"8.0\">" : "<CONNECTION source=\"Press 1:0\" dest=\"Source 1:2\" weight=\"8.0\">", 48000, NULL, why);
        CHECK(t != NULL, "a made-up %s on the pitch opens (%s)", way ? "strike" : "press", t ? "" : why);
        if (!t) break;
        tropic_bend(t, 0, 2, 8192);
        tropic_note_on(t, 0, 2, 60, way ? 64 : 100);
        tropic_press(t, 0, 2, way ? 0 : 64);
        n = play(t, 48000, 2.0, 256, &l, &r);
        tropic_close(t);
        const double cents = 1200 * log2(pitch(l + 48000, 36000, 48000) / 261.6255653);
        CHECK(fabs(cents - 396.0) < 0.6, "a %s of 64 is half way (%.2f cents)", way ? "strike" : "press", cents);
        free(l); free(r);
    }

    /* a wire's curve runs outward from a slide at rest, and upside down below it: one that is at 0.75 a quarter of the way
       moves the pitch by nothing at 64, up 74 cents at 80 and down as far at 48 (it was up 66 at rest) */
    for (int way = 0; way < 3; ++way) {
        static const double want[3] = {0.0, 74.4, -74.25};
        float *l = NULL, *r = NULL;
        t = open_changed(laws, "fx moved/press on the chorus mix.equatorpreset", "<CONNECTION source=\"Press 1:0\" dest=\"Effect 1:16\" weight=\"1.0\">",
                         "<CONNECTION source=\"Slide 1:0\" dest=\"Source 1:2\" weight=\"1.0\"><CURVE_STATE><NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/>"
                         "<NODE x=\"0.25\" y=\"0.75\" coef=\"0.0\"/><NODE x=\"1.0\" y=\"1.0\" coef=\"0.0\"/></CURVE_STATE></CONNECTION>\n"
                         "<CONNECTION source=\"Press 1:0\" dest=\"Effect 1:16\" weight=\"0.0\">", 48000, NULL, why);
        CHECK(t != NULL, "a made-up bent slide opens (%s)", t ? "" : why);
        if (!t) break;
        tropic_bend(t, 0, 2, 8192);
        tropic_cc(t, 0, 2, 74, 64);
        tropic_note_on(t, 0, 2, 60, 100);
        tropic_cc(t, 4800, 2, 74, way == 0 ? 64 : way == 1 ? 80 : 48);
        n = play(t, 48000, 2.0, 256, &l, &r);
        tropic_close(t);
        const double cents = 1200 * log2(pitch(l + 48000, 36000, 48000) / 261.6255653);
        CHECK(fabs(cents - want[way]) < 0.6, "a bent wire on the slide runs outward from rest (%.2f cents, %.2f wanted)", cents, want[way]);
        free(l); free(r);
    }

    /* 0.446 of what is wired to the level of a source's own shaper reaches it */
    {
        double loud[2] = {0, 0};
        for (int s = 0; s < 2; ++s) {
            float *l = NULL, *r = NULL;
            char knobs[512];
            snprintf(knobs, sizeof knobs, "<PARAM id=\"Source 1 Filter Enabled\" value=\"1.0\"/><PARAM id=\"Source 1 Filter Type\" value=\"14.0\"/>"
                     "<PARAM id=\"Source 1 Filter Cutoff\" value=\"0.6\"/><PARAM id=\"Source 1 Filter Resonance\" value=\"0.0\"/>"
                     "<PARAM id=\"Source 1 Filter Drive\" value=\"0.0\"/><PARAM id=\"Source 1 Filter Waveshaper Bias\" value=\"0.0\"/>"
                     "<PARAM id=\"Source 1 Filter Waveshaper Level\" value=\"%s\"/>", s ? "0.446" : "0.0");
            t = open_changed_twice(laws, "fx moved/press on the chorus mix.equatorpreset",
                                   "<PARAM id=\"Source 1 Filter Enabled\" value=\"0.0\"/>\n"
                                   "  <PARAM id=\"Source 1 Filter Type\" value=\"0.0\"/>\n"
                                   "  <PARAM id=\"Source 1 Filter Cutoff\" value=\"0.5973366498947144\"/>\n"
                                   "  <PARAM id=\"Source 1 Filter Resonance\" value=\"0.1000000014901161\"/>\n"
                                   "  <PARAM id=\"Source 1 Filter Drive\" value=\"0.0\"/>\n"
                                   "  <PARAM id=\"Source 1 Filter Comb Delay\" value=\"0.5\"/>\n"
                                   "  <PARAM id=\"Source 1 Filter Comb Mix\" value=\"0.0\"/>\n"
                                   "  <PARAM id=\"Source 1 Filter Comb Feedback\" value=\"0.0\"/>\n"
                                   "  <PARAM id=\"Source 1 Filter Waveshaper Bias\" value=\"0.0\"/>\n"
                                   "  <PARAM id=\"Source 1 Filter Waveshaper Level\" value=\"1.0\"/>", knobs,
                                   "<CONNECTION source=\"Press 1:0\" dest=\"Effect 1:16\" weight=\"1.0\">",
                                   s ? "<CONNECTION source=\"Press 1:0\" dest=\"Effect 1:16\" weight=\"0.0\">"
                                     : "<CONNECTION source=\"Press 1:0\" dest=\"Source 1 Filter:7\" weight=\"1.0\">", 48000, NULL, why);
            CHECK(t != NULL, "a made-up shaper opens (%s)", t ? "" : why);
            if (!t) break;
            tropic_bend(t, 0, 2, 8192);
            tropic_note_on(t, 0, 2, 60, 100);
            tropic_press(t, 0, 2, 127);
            n = play(t, 48000, 2.0, 256, &l, &r);
            tropic_close(t);
            loud[s] = rms(l + 48000, 36000);
            free(l); free(r);
        }
        CHECK(loud[1] > 1e-4 && fabs(20 * log10(loud[0] / loud[1])) < 0.1, "0.446 of a wire reaches a shaper's level (%.5f, %.5f by the knob)", loud[0], loud[1]);
    }

    /* an oscillator's unison counts the same under its older name (presets from before 2.0.9): one to five voices */
    {
        double loud[2] = {0, 0};
        for (int s = 0; s < 2; ++s) {
            float *l = NULL, *r = NULL;
            t = open_changed_twice(laws, "fx moved/press on the chorus mix.equatorpreset", "<PARAM id=\"Source 1 Wavetable Unison\" value=\"0.0\"/>",
                                   s ? "<PARAM id=\"Source 1 Wavetable Unison\" value=\"1.0\"/>" : "<PARAM id=\"Source 1 Oscillator Unison\" value=\"1.0\"/>",
                                   "version=\"2.0.11\"", "version=\"2.0.8\"", 48000, NULL, why);
            CHECK(t != NULL, "a made-up older preset opens (%s)", t ? "" : why);
            if (!t) break;
            tropic_bend(t, 0, 2, 8192);
            tropic_note_on(t, 0, 2, 60, 100);
            n = play(t, 48000, 2.0, 256, &l, &r);
            tropic_close(t);
            loud[s] = rms(l + 4800, 4800);
            free(l); free(r);
        }
        CHECK(loud[1] > 1e-4 && fabs(loud[0] / loud[1] - 1) < 1e-4, "an older preset has as many unison voices (%.5f, %.5f by the newer name)", loud[0], loud[1]);
    }

    /* the chorus mixes by its table alone: with the mix at 0.5 the sound out is 0.621729 of the dry sound and 0.610870
       of the wet one (the sound at mix 1), to the last rounding; and with its mix at 0 the chorus runs on, so a press
       that turns the mix up to 1 later finds it as a chorus that sat at 1 all along */
    {
        const char *chorus = "fx chorus/dry  wet 0.5.equatorpreset";
        const char *mix_from = "id=\"Effect 1 Chorus Dry / Wet\" value=\"0.5\"";
        const char *mix_to[3] = {"id=\"Effect 1 Chorus Dry / Wet\" value=\"0.0\"", mix_from,
                                 "id=\"Effect 1 Chorus Dry / Wet\" value=\"1.0\""};
        float *at[3][2] = {{NULL, NULL}, {NULL, NULL}, {NULL, NULL}};
        for (int m = 0; m < 3; ++m) {
            t = open_changed(laws, chorus, mix_from, mix_to[m], 48000, NULL, why);
            CHECK(t != NULL, "the made-up chorus opens at mix %s (%s)", m == 0 ? "0" : m == 1 ? "0.5" : "1", t ? "" : why);
            if (!t) break;
            tropic_bend(t, 0, 2, 8192);
            tropic_cc(t, 0, 2, 74, 64);
            tropic_note_on(t, 0, 2, 48, 127);
            tropic_press(t, 480, 2, 64);
            n = play(t, 48000, 1.0, 256, &at[m][0], &at[m][1]);
            tropic_close(t);
        }
        if (at[0][0] && at[1][0] && at[2][0]) {
            double rest = 0, whole = 0;
            for (int c = 0; c < 2; ++c)
                for (long i = 12000; i < n; ++i) {
                    const double d = at[1][c][i] - (0.621729 * at[0][c][i] + 0.610870 * at[2][c][i]);
                    rest += d * d; whole += (double) at[1][c][i] * at[1][c][i];
                }
            const double db = rest > 0 && whole > 0 ? 10 * log10(rest / whole) : (whole > 0 ? -300 : 0);
            CHECK(whole > 0 && db < -90, "the chorus at mix 0.5 is its table's mix of the dry and the wet sound (rest at %.1f dB)", db);
        }
        for (int m = 0; m < 3; ++m) { free(at[m][0]); free(at[m][1]); }

        const char *moved = "fx moved/press on the chorus mix.equatorpreset";
        float *pressed[2][2] = {{NULL, NULL}, {NULL, NULL}};
        for (int s = 0; s < 2; ++s) {
            t = s == 0 ? open_made(laws, moved, 48000, NULL, why)
                       : open_changed(laws, moved, mix_to[0], mix_to[2], 48000, NULL, why);
            CHECK(t != NULL, "the made-up chorus moved by a press opens%s (%s)", s ? " at mix 1" : "", t ? "" : why);
            if (!t) break;
            tropic_bend(t, 0, 2, 8192);
            tropic_cc(t, 0, 2, 74, 64);
            tropic_note_on(t, 0, 2, 48, 127);
            tropic_press(t, 0, 2, 0);
            tropic_press(t, 24000, 2, 127);
            n = play(t, 48000, 2.0, 256, &pressed[s][0], &pressed[s][1]);
            tropic_close(t);
        }
        if (pressed[0][0] && pressed[1][0]) {
            double rest = 0, whole = 0;
            for (int c = 0; c < 2; ++c)
                for (long i = 72000; i < n; ++i) {
                    const double d = pressed[0][c][i] - pressed[1][c][i];
                    rest += d * d; whole += (double) pressed[1][c][i] * pressed[1][c][i];
                }
            const double db = rest > 0 && whole > 0 ? 10 * log10(rest / whole) : (whole > 0 ? -300 : 0);
            CHECK(whole > 0 && db < -60, "a chorus at mix 0 runs on: pressed up to mix 1 it plays as one at 1 all along (%.1f dB apart)", db);
        }
        for (int s = 0; s < 2; ++s) { free(pressed[s][0]); free(pressed[s][1]); }
    }

    /* a route to a place the engine does not have is left out, and the rest plays as it does with that route led nowhere */
    {
        size_t len = 0;
        char *text = slurp(laws, "wave/sine.equatorpreset", &len), *made[2] = {NULL, NULL};
        const char *to[2] = {"Multi-mod 1:0", "No Modulation:0"};
        float *heard[2][2] = {{NULL, NULL}, {NULL, NULL}};
        int left[2] = {-1, -1};
        const long n = 24000;
        for (int k = 0; text && k < 2; ++k) {
            const char *at = NULL;
            for (size_t i = 0; !at && i + 17 < len; ++i) if (!memcmp(text + i, "dest=\"Source 1:1\"", 17)) at = text + i + 6;
            if (!at) break;
            const size_t before = (size_t) (at - text), after = len - before - 10, word = strlen(to[k]);
            made[k] = malloc(before + word + after);
            memcpy(made[k], text, before); memcpy(made[k] + before, to[k], word); memcpy(made[k] + before + word, at + 10, after);
            t = tropic_open(made[k], before + word + after, 48000, NULL, why, sizeof why);
            if (!t) break;
            left[k] = tropic_left_out(t);
            for (int c = 0; c < 2; ++c) heard[k][c] = calloc((size_t) n, sizeof(float));
            tropic_note_on(t, 0, 1, 60, 100);
            for (long i = 0; i < n; i += 480) tropic_render(t, heard[k][0] + i, heard[k][1] + i, 480);
            tropic_close(t);
        }
        CHECK(left[0] == 1 && left[1] == 0, "a route the engine does not have is left out, and counted (%d, %d) %s", left[0], left[1], why);
        CHECK(heard[0][0] && heard[1][0] && rms(heard[1][0], n) > 1e-4 && !memcmp(heard[0][0], heard[1][0], (size_t) n * sizeof(float)), "and the rest plays as it does without it");
        for (int k = 0; k < 2; ++k) { free(made[k]); free(heard[k][0]); free(heard[k][1]); }
        free(text);
    }

    /* what real presets hold here and there: a setting that stands there twice, the first time without a value; a tiny
       number with an exponent; two modulators that move each other, where the weaker way round is left out */
    {
        static const char *const odd[3][3] = {
            {"  <PARAM id=\"Transpose\" value=\"0.0\"/>", "  <PARAM id=\"Transpose\"/>\n  <PARAM id=\"Transpose\" value=\"0.0\"/>", "a setting twice, once empty"},
            {"<NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/>", "<NODE x=\"0.0\" y=\"0.0\" coef=\"-2.98e-8\"/>", "a tiny number in a curve"},
            {"  <MODMATRIX>",
             "  <MODMATRIX>\n    <CONNECTION source=\"Envelope 2:0\" dest=\"Envelope 3:1\" weight=\"0.1\"><CURVE_STATE><NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/><NODE x=\"1.0\" y=\"1.0\" coef=\"0.0\"/></CURVE_STATE></CONNECTION>\n"
             "    <CONNECTION source=\"Envelope 3:0\" dest=\"Envelope 2:1\" weight=\"0.2\"><CURVE_STATE><NODE x=\"0.0\" y=\"0.0\" coef=\"0.0\"/><NODE x=\"1.0\" y=\"1.0\" coef=\"0.0\"/></CURVE_STATE></CONNECTION>", "two envelopes that move each other"}};
        for (int k = 0; k < 3; ++k) {
            t = open_changed(laws, "wave/sine.equatorpreset", odd[k][0], odd[k][1], 48000, NULL, why);
            float *a = calloc(24000, sizeof(float)), *b = calloc(24000, sizeof(float));
            if (t) { tropic_note_on(t, 0, 1, 60, 100); for (long i = 0; i < 24000; i += 480) tropic_render(t, a + i, b + i, 480); }
            CHECK(t && tropic_left_out(t) == (k == 2) && rms(a, 24000) > 1e-4, "%s: it plays (%d left out) %s", odd[k][2], t ? tropic_left_out(t) : -1, t ? "" : why);
            tropic_close(t); free(a); free(b);
        }
    }

    /* a sampler: the host hands over a made-up set by its id */
    t = open_made(laws, "sampler/key 66.equatorpreset", 44100, NULL, why);
    CHECK(t == NULL && strstr(why, "a11ce000-0000-4000-8000-000000000003") != NULL, "a set the host does not hand over is refused, by its id (%s)", why);
    tropic_assets host = {find_made, NULL, NULL};
    t = open_made(laws, "sampler/key 66.equatorpreset", 44100, &host, why);
    CHECK(t != NULL, "the sampler opens with the made-up set (%s)", t ? "" : why);
    if (t) {
        tropic_note_on(t, 0, 2, 69, 127);
        n = play(t, 44100, 0.8, 512, &l, &r);
        hz = pitch(l + 4410, 22050, 44100);
        CHECK(fabs(hz - 440.0) < 1.0, "its root key plays the sample at 440 Hz (%.2f)", hz);
        free(l); free(r);
        tropic_note_off(t, 0, 2, 69, 64);
        l = calloc(44100, sizeof(float)); r = calloc(44100, sizeof(float));
        tropic_render(t, l, r, 44100);
        free(l); free(r);
        tropic_note_on(t, 0, 2, 81, 127);
        n = play(t, 44100, 0.8, 512, &l, &r);
        hz = pitch(l + 4410, 22050, 44100);
        CHECK(fabs(hz - 880.0) < 2.0, "an octave up plays 880 Hz (%.2f)", hz);
        free(l); free(r);
        tropic_close(t);
    }

    /* the same set handed over as 16-bit samples plays every sample as the floats of those values */
    tropic_assets host16 = {find_made16, NULL, NULL}, host_rounded = {find_made_rounded, NULL, NULL};
    tropic *a = open_made(laws, "sampler/key 66.equatorpreset", 44100, &host16, why);
    tropic *b = open_made(laws, "sampler/key 66.equatorpreset", 44100, &host_rounded, why);
    CHECK(a != NULL && b != NULL, "the sampler opens with the set as 16-bit samples and as floats");
    if (a && b) {
        float *l2, *r2;
        tropic_note_on(a, 0, 2, 69, 127); tropic_note_on(b, 0, 2, 69, 127);
        tropic_note_off(a, 30000, 2, 69, 64); tropic_note_off(b, 30000, 2, 69, 64);
        long n1 = play(a, 44100, 1.0, 512, &l, &r), n2 = play(b, 44100, 1.0, 512, &l2, &r2);
        CHECK(n1 == n2 && memcmp(l, l2, (size_t) n1 * sizeof(float)) == 0 && memcmp(r, r2, (size_t) n1 * sizeof(float)) == 0
              && rms(l + 4410, 22050) > 0.01, "16-bit samples play to the last bit as their floats do (rms %.4f)", rms(l + 4410, 22050));
        free(l); free(r); free(l2); free(r2);
    }
    tropic_close(a); tropic_close(b);

    /* a wavetable the host hands over by its id: refused without it, played with it */
    const char *table_id = "<SLOT0 id=\"7ab1e5000000000000000000000000ab\"";
    t = open_changed(laws, "wave/sine.equatorpreset", "<SLOT0 id=\"sine\"", table_id, 48000, NULL, why);
    CHECK(t == NULL && strstr(why, "7ab1e5") != NULL, "a wavetable the host does not hand over is refused, by its id (%s)", why);
    tropic_close(t);
    tropic_assets tables = {NULL, NULL, find_table};
    t = open_changed(laws, "wave/sine.equatorpreset", "<SLOT0 id=\"sine\"", table_id, 48000, &tables, why);
    CHECK(t != NULL, "the made-up wavetable opens (%s)", t ? "" : why);
    if (t) {
        tropic_bend(t, 0, 2, 8192);
        tropic_note_on(t, 0, 2, 69, 127);
        n = play(t, 48000, 1.0, 256, &l, &r);
        hz = pitch(l + 9600, 24000, 48000);
        double level = rms(l + 9600, 24000);
        CHECK(fabs(hz - 440.0) < 0.5, "its first wave plays key 69 at 440 Hz (%.3f)", hz);
        CHECK(fabs(20 * log10(level / sine_level) + 6.02) < 0.1, "at half the plain sine's level (%.2f dB)", 20 * log10(level / sine_level));
        free(l); free(r);
        tropic_close(t);
    }

    /* a wavetable's low keys (fixes.py, "low keys as they are"): as loud as the high ones, and as loud at their start as later */
    {
        double level[2] = {0, 0}, start[2] = {0, 0};
        for (int k = 0; k < 2; ++k) {
            float *x = NULL, *y = NULL;
            t = open_changed(laws, "wave/sine.equatorpreset", "<SLOT0 id=\"sine\"", table_id, 48000, &tables, why);
            CHECK(t != NULL, "the made-up wavetable opens again (%s)", t ? "" : why);
            if (!t) continue;
            tropic_note_on(t, 0, 2, k ? 60 : 24, 100);
            play(t, 48000, 1.0, 256, &x, &y);
            level[k] = rms(x + 14400, 29356);   /* twenty turns of key 24 */
            start[k] = rms(x + 1000, 2936) / rms(x + 14400, 2936);
            free(x); free(y);
            tropic_close(t);
        }
        CHECK(level[1] > 0 && fabs(20 * log10(level[0] / level[1])) < 0.1, "a wavetable is as loud on key 24 as on key 60 (%.2f dB)", 20 * log10(level[0] / level[1]));
        CHECK(start[1] > 0 && fabs(20 * log10(start[0] / start[1])) < 0.1, "and no softer as it begins (%.2f dB)", 20 * log10(start[0] / start[1]));
    }

    /* grains wired to Strike, struck softly and let go fast (fixes.py, "a soft note rings on"): they ring on as when let go slowly */
    {
        const tropic_assets noise = {find_noise, NULL, NULL};
        double rings[2] = {0, 0};
        for (int k = 0; k < 2; ++k) {
            float *x = NULL, *y = NULL;
            third_from = "id=\"Amp Envelope Release\" value=\"0.01\""; third_to = "id=\"Amp Envelope Release\" value=\"0.4\"";
            t = open_changed_twice(laws, "sampler/key 66.equatorpreset", "<PARAM id=\"Source 4 Type\" value=\"1.0\"/>",
                                   "<PARAM id=\"Source 4 Type\" value=\"3.0\"/>", "source=\"Glidetracking:0\" dest=\"Source 5:1\" weight=\"1.0\"",
                                   "source=\"Strike 1:0\" dest=\"Amp Envelope:4\" weight=\"0.5\"", 48000, &noise, why);
            third_from = third_to = NULL;
            CHECK(t != NULL, "the made-up grains with a strike open (%s)", t ? "" : why);
            if (!t) continue;
            tropic_note_on(t, 0, 2, 69, 20);
            tropic_note_off(t, 24000, 2, 69, k ? 127 : 1);
            play(t, 48000, 1.0, 256, &x, &y);
            rings[k] = rms(x + 24480, 4800) / rms(x + 12000, 9600);
            free(x); free(y);
            tropic_close(t);
        }
        CHECK(rings[0] > 0.05 && fabs(rings[1] / rings[0] - 1) < 0.01, "a soft note let go fast rings on (%.3f of its level, %.3f let go slowly)", rings[1], rings[0]);
    }

    /* Equator 1 (fixes.py, "Equator 1's FM", "pulse starts low", "the bitcrusher's level", "fine tuning", "key tracking on a modulator", "strike is only what is wired", "pink noise", "key-up", "lift", "half way", "envelope loop" and "three ways out"; "Studio's band-pass and notch"): an oscillator drives the FM the
       same wherever it is panned; the pulse begins with its low part, so beside a sine it takes away; the bitcrusher's
       Level turns the whole sound down, also where its Blend is 0; a route to the fine tuning adds its share of 99 cents; a key curve
       of the "highest" kind holds back what else moves an envelope's decay */
    {
        static float a[24000], b[24000], c[24000], other[24000];
        static const char plain[] = "</MODMATRIX>\n";
        if (play_equator1(1, -1, 0, 0.05, 0, 1, 0, plain, 127, a, other) && play_equator1(1, 0, 0, 0.05, 0, 1, 0, plain, 127, b, other)
            && play_equator1(1, 0, 0, 0, 0, 1, 0, plain, 127, c, other)) {
            double panned = 0, driven = 0;
            for (int i = 0; i < 24000; ++i) { panned = fmax(panned, fabs(a[i] - b[i])); driven = fmax(driven, fabs(a[i] - c[i])); }
            CHECK(driven > 0.01 && panned < 1e-5, "Equator 1: FM is as deep from the middle as from one side (apart %.2g, FM itself %.2g)", panned, driven);
        }
        if (play_equator1(0, 0, 1, 0, 0, 1, 0, plain, 127, a, other)) {
            double together = 0, alone = 0;
            for (int i = 4800; i < 24000; ++i) { together += (double) (a[i] - c[i]) * c[i]; alone += (double) c[i] * c[i]; }
            CHECK(alone > 0 && together / alone < -0.5, "Equator 1: the pulse begins low, against a sine (%.2f of it)", together / alone);
        }
        if (play_equator1(1, 0, 0, 0, 1, 1, 0, plain, 127, a, other) && play_equator1(1, 0, 0, 0, 1, 0.5, 0, plain, 127, b, other)) {
            double down = 20 * log10(rms(b + 4800, 19200) / rms(a + 4800, 19200));
            CHECK(down < -6, "Equator 1: the bitcrusher's Level turns the unmixed sound down too (%.1f dB at half)", down);
        }
        if (play_equator1(1, 0, 1, 0, 0, 1, 0.25, plain, 127, a, other)) {
            for (int i = 0; i < 24000; ++i) a[i] -= c[i];   /* (oscillator 2 taken away) */
            double cents = 1200 * log2(pitch(a + 4800, 19200, 48000) / 220.0);
            CHECK(fabs(cents - 24.75) < 1.5, "Equator 1: a route of 0.25 to the fine tuning is 25 cents (%.1f)", cents);
        }
        for (int kind = 0; kind <= 2; kind += 2) {   /* 0 adds, 2 is the highest the rest may reach: here 0, so Strike lengthens nothing */
            char more[1024];
            snprintf(more, sizeof more,
                "<CONNECTION source=\"Envelope 2:0\" dest=\"Oscillator Fine:0\" weight=\"1\" mapping=\"0\"/>\n"
                "<CONNECTION source=\"Strike 1:0\" dest=\"Envelope 2:1\" weight=\"0.6\" mapping=\"0\"/>\n"
                "<CONNECTION source=\"Keytracking 1:0\" dest=\"Envelope 2:1\" weight=\"0.5\" mapping=\"0\"/>\n</MODMATRIX>\n"
                "<KEYTRACKING mode=\"%d\">\n<NODE pitch=\"0\" amount=\"0\"/>\n<NODE pitch=\"1\" amount=\"0\"/>\n</KEYTRACKING>\n"
                "<STRIKE0>\n<Point X=\"0\" Y=\"0\" Coefficient=\"0\"/>\n<Point X=\"1\" Y=\"1\"/>\n</STRIKE0>\n"
                "<PARAM id=\"Envelope 2Attack\" value=\"0\"/>\n<PARAM id=\"Envelope 2Decay\" value=\"0.1\"/>\n"
                "<PARAM id=\"Envelope 2Sustain\" value=\"0\"/>\n<PARAM id=\"Envelope 2Level\" value=\"1\"/>\n", kind);
            if (!play_equator1(1, 0, 1, 0, 0, 1, 0, more, 127, a, other)) continue;
            for (int i = 0; i < 24000; ++i) a[i] -= c[i];
            double cents = 1200 * log2(pitch(a + 9600, 14400, 48000) / 220.0);
            CHECK(kind ? fabs(cents) < 2 : cents > 30, "Equator 1: a key curve that %s an envelope's decay (%.1f cents still up)",
                  kind ? "limits holds Strike back from" : "adds leaves Strike to", cents);
        }
        /* a key curve left blank is a straight line of its kind, and with no kind written it limits; a and b are the blank
           one and the line written out */
        static const char *const blank[4][2] = {{"<KEYTRACKING/>", "2"}, {"<KEYTRACKING mode=\"2\"/>", "2"}, {"<KEYTRACKING mode=\"3\"/>", "3"}, {"<KEYTRACKING/>", "0"}};
        for (int i = 0; i < 4; ++i) {
            static const char routes[] = "<CONNECTION source=\"Envelope 2:0\" dest=\"Oscillator Fine:0\" weight=\"1\" mapping=\"0\"/>\n"
                "<CONNECTION source=\"Strike 1:0\" dest=\"Envelope 2:1\" weight=\"0.6\" mapping=\"0\"/>\n"
                "<CONNECTION source=\"Keytracking 1:0\" dest=\"Envelope 2:1\" weight=\"0.5\" mapping=\"0\"/>\n</MODMATRIX>\n%s\n"
                "<STRIKE0>\n<Point X=\"0\" Y=\"0\" Coefficient=\"0\"/>\n<Point X=\"1\" Y=\"1\"/>\n</STRIKE0>\n"
                "<PARAM id=\"Envelope 2Attack\" value=\"0\"/>\n<PARAM id=\"Envelope 2Decay\" value=\"0.1\"/>\n"
                "<PARAM id=\"Envelope 2Sustain\" value=\"0\"/>\n<PARAM id=\"Envelope 2Level\" value=\"1\"/>\n";
            char more[1200], line[200];
            snprintf(line, sizeof line, "<KEYTRACKING mode=\"%s\">\n<NODE pitch=\"0\" amount=\"0\"/>\n<NODE pitch=\"1\" amount=\"1\"/>\n</KEYTRACKING>", blank[i][1]);
            snprintf(more, sizeof more, routes, blank[i][0]);
            if (!play_equator1(1, 0, 1, 0, 0, 1, 0, more, 127, a, other)) continue;
            snprintf(more, sizeof more, routes, line);
            if (!play_equator1(1, 0, 1, 0, 0, 1, 0, more, 127, b, other)) continue;
            double apart = 0;
            for (int j = 0; j < 24000; ++j) apart = fmax(apart, fabs(a[j] - b[j]));
            if (i < 3) CHECK(apart < 1e-6, "Equator 1: a blank key curve (%s) is a straight line of kind %s (apart %.2g)", blank[i][0], blank[i][1], apart);
            else CHECK(apart > 0.01, "Equator 1: a blank key curve with no kind does not add (apart %.2g)", apart);
        }
        /* a pitch pushed up goes on past 48 semitones, as far as 12,600 Hz */
        if (play_equator1(1, 0, 1, 0, 0, 1, 0, "<CONNECTION source=\"Strike 1:0\" dest=\"Oscillator Coarse:0\" weight=\"1\" mapping=\"0\"/>\n</MODMATRIX>\n"
                "<STRIKE0>\n<Point X=\"0\" Y=\"0\" Coefficient=\"0\"/>\n<Point X=\"1\" Y=\"1\"/>\n</STRIKE0>\n"
                "<PARAM id=\"OSC 1Coarse\" value=\"0.7\"/>\n", 127, a, other)) {
            double at[2] = {0, 0};
            for (int k = 0; k < 2; ++k) {
                double w = 2 * 3.141592653589793 * (k ? 3520.0 : 12600.0) / 48000, c = 0, s = 0;
                for (int i = 12000; i < 21600; ++i) { c += a[i] * cos(w * i); s += a[i] * sin(w * i); }
                at[k] = hypot(c, s) / 4800;
            }
            CHECK(at[0] > 0.02 && at[1] < 0.1 * at[0], "Equator 1: a pitch pushed far up stops at 12,600 Hz (%.4f there, %.4f at 3,520 Hz)", at[0], at[1]);
        }
        /* a touch closes the gap by the same share all the time (10 ms); the pan of a square shows it, the sine in the middle cancels */
        finger_press = 127; press_frame = 12000;
        if (play_equator1(0, 0, 1, 0, 0, 1, 0, "<CONNECTION source=\"Press 1:0\" dest=\"Oscillator Pan:0\" weight=\"0.3\" mapping=\"0\"/>\n</MODMATRIX>\n"
                "<PRESS0>\n<Point X=\"0\" Y=\"0\" Coefficient=\"0\"/>\n<Point X=\"1\" Y=\"1\"/>\n</PRESS0>\n", 127, a, b)) {
            double way[3];
            static const int when[3] = {12000 + 288, 12000 + 1008, 22000};
            for (int k = 0; k < 3; ++k) { way[k] = 0; for (int i = 0; i < 24; ++i) way[k] = fmax(way[k], fabs(a[when[k] + i] - b[when[k] + i])); }
            CHECK(way[0] > 0.30 * way[2] && way[0] < 0.55 * way[2] && way[1] > 0.78 * way[2] && way[1] < 0.93 * way[2],
                  "Equator 1: a press is under half way after 6 ms and not there after 21 (%.2f, %.2f)", way[0] / way[2], way[1] / way[2]);
        }
        /* envelopes a route changes, read as the pan of a square: once through they keep the time spent (a longer fall jumps up),
           a synced knob goes to its step before the route adds to it, and a loop keeps its place in the whole turn */
        for (int k = 0; k < 3; ++k) {
            static const char *moved[3][2] = {
                {"Press 1:0\" dest=\"Envelope 2:1\" weight=\"0.1\"", "<PARAM id=\"Envelope 2Attack\" value=\"0\"/>\n<PARAM id=\"Envelope 2Decay\" value=\"0.3\"/>\n"},
                {"Strike 1:0\" dest=\"Envelope 2:1\" weight=\"0.04643\"", "<PARAM id=\"Envelope 2Attack\" value=\"0\"/>\n<PARAM id=\"Envelope 2Decay\" value=\"0.40714\"/>\n<PARAM id=\"Envelope 2BPM Sync Enabled\" value=\"1\"/>\n"},
                {"Press 1:0\" dest=\"Envelope 2:1\" weight=\"-0.2\"", "<PARAM id=\"Envelope 2Attack\" value=\"0.2\"/>\n<PARAM id=\"Envelope 2Decay\" value=\"0.3\"/>\n<PARAM id=\"Envelope 2RepeatType\" value=\"2\"/>\n"}};
            static const int when[3][2] = {{11900, 14400}, {4800, 10080}, {11900, 15120}};
            char more[2048];
            double pan[2];
            snprintf(more, sizeof more, "<CONNECTION source=\"Envelope 2:0\" dest=\"Oscillator Pan:0\" weight=\"0.3\" mapping=\"0\"/>\n<CONNECTION source=\"%s mapping=\"0\"/>\n</MODMATRIX>\n"
                "<PRESS0>\n<Point X=\"0\" Y=\"0\" Coefficient=\"0\"/>\n<Point X=\"1\" Y=\"1\"/>\n</PRESS0>\n<STRIKE0>\n<Point X=\"0\" Y=\"0\" Coefficient=\"0\"/>\n<Point X=\"1\" Y=\"1\"/>\n</STRIKE0>\n"
                "<PARAM id=\"Envelope 2Level\" value=\"1\"/>\n<PARAM id=\"Envelope 2Sustain\" value=\"0\"/>\n%s", moved[k][0], moved[k][1]);
            if (!play_equator1(0, 0, 1, 0, 0, 1, 0, more, 127, a, b)) continue;
            for (int j = 0; j < 2; ++j) { pan[j] = 0; for (int i = 0; i < 24; ++i) pan[j] = fmax(pan[j], fabs(a[when[k][j] + i] - b[when[k][j] + i])); }
            double kept = pan[1] / pan[0];
            if (k == 0) CHECK(kept > 1.3, "Equator 1: a fall made longer keeps the time spent, and so jumps up (%.2f of before)", kept);
            else if (k == 1) CHECK(kept < 0.01, "Equator 1: a synced knob goes to its step before a route adds to it (%.2f left)", kept);
            else CHECK(kept > 0.7 && kept < 1.0, "Equator 1: a loop made shorter keeps its place in the whole turn (%.2f of before)", kept);
        }
        /* a loop stands at its beginning for a step before it moves: 10 ms into a rise of 1.28 s it is 8.2 / 38.2 of where it is at 40 */
        if (play_equator1(0, 0, 1, 0, 0, 1, 0, "<CONNECTION source=\"Envelope 2:0\" dest=\"Oscillator Pan:0\" weight=\"0.3\" mapping=\"0\"/>\n</MODMATRIX>\n"
                "<PARAM id=\"Envelope 2Level\" value=\"1\"/>\n<PARAM id=\"Envelope 2Sustain\" value=\"0\"/>\n<PARAM id=\"Envelope 2Attack\" value=\"0.2\"/>\n"
                "<PARAM id=\"Envelope 2Decay\" value=\"0.3\"/>\n<PARAM id=\"Envelope 2RepeatType\" value=\"2\"/>\n", 127, a, b)) {
            double early = 0, late = 0;
            for (int i = 0; i < 24; ++i) { early = fmax(early, fabs(a[480 + i] - b[480 + i])); late = fmax(late, fabs(a[1920 + i] - b[1920 + i])); }
            CHECK(early / late > 0.19 && early / late < 0.235, "Equator 1: a loop waits a step before it moves (%.3f)", early / late);
        }
        /* a synced LFO's knob too: 13.4 steps and 2.3 more is the 15th, whose first half lasts 167 ms and not the 16th's 125 */
        if (play_equator1(0, 0, 1, 0, 0, 1, 0, "<CONNECTION source=\"LFO 1:0\" dest=\"Oscillator Pan:0\" weight=\"0.3\" mapping=\"0\"/>\n"
                "<CONNECTION source=\"Strike 1:0\" dest=\"LFO 1:0\" weight=\"0.082143\" mapping=\"0\"/>\n</MODMATRIX>\n"
                "<STRIKE0>\n<Point X=\"0\" Y=\"0\" Coefficient=\"0\"/>\n<Point X=\"1\" Y=\"1\"/>\n</STRIKE0>\n"
                "<PARAM id=\"LFO 1BPM Sync Enabled\" value=\"1\"/>\n<PARAM id=\"LFO 1Trigger\" value=\"1\"/>\n<PARAM id=\"LFO 1WaveShape\" value=\"0\"/>\n"
                "<PARAM id=\"LFO 1Level\" value=\"1\"/>\n<PARAM id=\"LFO 1Fade\" value=\"0\"/>\n<PARAM id=\"LFO 1Frequency\" value=\"0.478571\"/>\n", 127, a, b)) {
            double early = 0, late = 0;
            for (int i = 0; i < 24; ++i) { early = fmax(early, fabs(a[7000 + i] - b[7000 + i])); late = fmax(late, fabs(a[10000 + i] - b[10000 + i])); }
            CHECK(late > 0.05 && early < 0.1 * late, "Equator 1: a synced LFO's knob goes to its stop before a route adds to it (%.3f, %.3f)", early, late);
        }
        /* a comb whose delay is moved does not click: no step of the wave is much larger than in the still sound */
        if (play_equator1(1, 0, 0, 0, 0, 1, 0, "<CONNECTION source=\"Press 1:0\" dest=\"Filter 1 Comb Delay:0\" weight=\"0.8\" mapping=\"0\"/>\n</MODMATRIX>\n"
                "<PRESS0>\n<Point X=\"0\" Y=\"0\" Coefficient=\"0\"/>\n<Point X=\"1\" Y=\"1\"/>\n</PRESS0>\n"
                "<PARAM id=\"Filter 1Enabled\" value=\"1\"/>\n<PARAM id=\"Filter 1Type\" value=\"6\"/>\n<PARAM id=\"Filter 1CutOff\" value=\"1\"/>\n"
                "<PARAM id=\"Filter 1CombDelay\" value=\"0.1\"/>\n<PARAM id=\"Filter 1CombMix\" value=\"1\"/>\n", 127, a, b)) {
            double still = 0, moved = 0;
            for (int i = 6000; i < 23000; ++i) {
                double step = fabs(a[i + 1] - 2.0 * a[i] + a[i - 1]);
                if (i < 11900 || i > 18000) still = fmax(still, step); else moved = fmax(moved, step);
            }
            CHECK(still > 0 && moved < 40 * still, "Equator 1: a comb moved by a press does not click (%.2g against %.2g)", moved, still);
        }
        finger_press = press_frame = 0;
        static float d[24000];
        static const char pink[] = "<CONNECTION source=\"Amp Envelope:0\" dest=\"Noise Level:0\" weight=\"1\" mapping=\"0\"/>\n</MODMATRIX>\n"
            "<PARAM id=\"NoiseEnabled\" value=\"1\"/>\n<PARAM id=\"NoiseWaveform\" value=\"1\"/>\n<PARAM id=\"NoiseWidth\" value=\"1\"/>\n"
            "<PARAM id=\"NoiseLevel\" value=\"1\"/>\n<PARAM id=\"NoiseFilter 1\" value=\"1\"/>\n";
        if (play_equator1(1, 0, 0, 0, 0, 1, 0, pink, 127, a, b) && play_equator1(1, 0, 0, 0, 0, 1, 0, pink, 20, d, other)) {
            double ll = 0, rr = 0, lr = 0, apart = 0;
            for (int i = 0; i < 24000; ++i) {
                apart = fmax(apart, fabs(a[i] - d[i]));
                a[i] -= c[i]; b[i] -= c[i]; ll += (double) a[i] * a[i]; rr += (double) b[i] * b[i]; lr += (double) a[i] * b[i];
            }
            CHECK(ll > 0 && apart < 1e-6, "Equator 1: noise is as loud from a soft strike as from a hard one (apart %.2g)", apart);
            CHECK(ll > 0 && fabs(lr / sqrt(ll * rr)) < 0.25, "Equator 1: wide pink noise shares nothing between left and right (%.2f of it)", lr / sqrt(ll * rr));
        }
        static const char to_pan[] = "<CONNECTION source=\"Strike 1:0\" dest=\"Oscillator Pan:0\" weight=\"0.5\" mapping=\"0\"/>\n</MODMATRIX>\n"
            "<STRIKE0>\n<Point X=\"0\" Y=\"0\" Coefficient=\"0\"/>\n<Point X=\"1\" Y=\"1\"/>\n</STRIKE0>\n";
        if (play_equator1(1, 0, 1, 0, 0, 1, 0, to_pan, 127, a, other) && play_equator1(1, 0.5, 1, 0, 0, 1, 0, plain, 127, b, other)) {
            double apart = 0;
            for (int i = 4800; i < 24000; ++i) apart = fmax(apart, fabs(a[i] - b[i]));
            CHECK(apart < 1e-3, "Equator 1: a route of 0.5 to the pan is the pan at 0.5 (apart %.2g)", apart);
        }
        static const char held[] = "<CONNECTION source=\"Press 1:0\" dest=\"Oscillator Fine:0\" weight=\"1\" mapping=\"0\"/>\n</MODMATRIX>\n"
            "<PRESS0>\n<Point X=\"0\" Y=\"0\" Coefficient=\"0\"/>\n<Point X=\"1\" Y=\"1\"/>\n</PRESS0>\n<PARAM id=\"Amp EnvelopeRelease\" value=\"0.6\"/>\n";
        static const char lifted[] = "<CONNECTION source=\"Envelope 2:0\" dest=\"Oscillator Fine:0\" weight=\"1\" mapping=\"0\"/>\n"
            "<CONNECTION source=\"Lift 1:0\" dest=\"Envelope 2:4\" weight=\"1\" mapping=\"0\"/>\n</MODMATRIX>\n"
            "<LIFT0>\n<Point X=\"0\" Y=\"0\" Coefficient=\"0\"/>\n<Point X=\"1\" Y=\"1\"/>\n</LIFT0>\n<PARAM id=\"Amp EnvelopeRelease\" value=\"0.6\"/>\n"
            "<PARAM id=\"Envelope 2Level\" value=\"0\"/>\n<PARAM id=\"Envelope 2Sustain\" value=\"1\"/>\n<PARAM id=\"Envelope 2Release\" value=\"1\"/>\n";
        finger_up = 9600;
        for (int kind = 0; kind < 3; ++kind) {   /* pressed all the way, half way, and let go fast */
            const char *more = kind < 2 ? held : lifted;
            finger_press = kind == 0 ? 127 : kind == 1 ? 64 : 0;
            if (!play_equator1(1, 0, 1, 0, 0, 1, 0, more, 127, a, other) || !play_equator1(1, 0, 0, 0, 0, 1, 0, more, 127, b, other)) continue;
            for (int i = 0; i < 24000; ++i) a[i] -= b[i];
            double cents = 1200 * log2(pitch(a + 10800, 9600, 48000) / 220.0);
            if (kind < 2) CHECK(fabs(cents - (kind ? 49.5 : 99)) < 0.4, "Equator 1: the pitch pressed %s stays after the key-up (%.2f cents)", kind ? "half way" : "up", cents);
            else CHECK(cents > 80, "Equator 1: the lift sets an envelope's level at the key-up (%.1f cents)", cents);
        }
        finger_press = finger_up = 0;
        static const char loops[] = "<CONNECTION source=\"Envelope 2:0\" dest=\"Oscillator Fine:0\" weight=\"1\" mapping=\"0\"/>\n</MODMATRIX>\n"
            "<PARAM id=\"Envelope 2RepeatType\" value=\"2\"/>\n<PARAM id=\"Envelope 2Level\" value=\"1\"/>\n<PARAM id=\"Envelope 2Sustain\" value=\"1\"/>\n"
            "<PARAM id=\"Envelope 2Attack\" value=\"0\"/>\n<PARAM id=\"Envelope 2Decay\" value=\"0\"/>\n<PARAM id=\"Envelope 2BPM Sync Enabled\" value=\"%d\"/>\n";
        for (int sync = 0; sync < 2; ++sync) {
            char more[1024];
            snprintf(more, sizeof more, loops, sync);
            if (!play_equator1(1, 0, 1, 0, 0, 1, 0, more, 127, a, other) || !play_equator1(1, 0, 0, 0, 0, 1, 0, more, 127, b, other)) continue;
            for (int i = 0; i < 24000; ++i) a[i] -= b[i];
            double cents = 1200 * log2(pitch(a + 4800, 16800, 48000) / 220.0);
            CHECK(cents > 20 && cents < 40, "Equator 1: a looping envelope with no length ripples low%s (%.1f of 99 cents)", sync ? ", synced" : "", cents);
            /* its turn is a hair longer than two of ROLI's steps, so it creeps back through its fall and the pitch with it */
            const double crept = 1200 * log2(pitch(a + 19200, 4800, 48000) / pitch(a + 4800, 4800, 48000));
            CHECK(crept > 1.5 && crept < 6, "Equator 1: and creeps through its shape (%.1f cents in 0.3 s)", crept);
        }
        static const char dry[] = "</MODMATRIX>\n<PARAM id=\"Input 1 to Output\" value=\"1\"/>\n<PARAM id=\"Output gain to Dry\" value=\"1\"/>\n";
        if (play_equator1(1, 0, 1, 0, 1, 0, 0, dry, 127, a, other) && play_equator1(1, 0, 1, 0, 0, 1, 0, plain, 127, b, other)) {
            double apart = 0;
            for (int i = 4800; i < 24000; ++i) apart = fmax(apart, fabs(a[i] - b[i]));
            CHECK(apart < 1e-3, "Equator 1: the dry way passes the effects by (apart %.2g)", apart);
        }
        /* the first note a voice plays brings the envelope's Level knob in over four steps of 1/441 s, the second is there
           at once, and so is what Strike adds; Strike wired to an attack of nothing makes it longer; and an envelope
           wired to the noise's level begins with the note */
        static const char struck[] = "<CONNECTION source=\"Strike 1:0\" dest=\"Amp Envelope:%d\" weight=\"%g\" mapping=\"0\"/>\n</MODMATRIX>\n"
            "<STRIKE0>\n<Point X=\"0\" Y=\"0\" Coefficient=\"0\"/>\n<Point X=\"1\" Y=\"1\"/>\n</STRIKE0>\n";
        static const char bed[] = "<CONNECTION source=\"Envelope 2:0\" dest=\"Noise Level:0\" weight=\"1\" mapping=\"0\"/>\n</MODMATRIX>\n"
            "<PARAM id=\"NoiseEnabled\" value=\"%d\"/>\n<PARAM id=\"NoiseWaveform\" value=\"0\"/>\n<PARAM id=\"NoiseLevel\" value=\"1\"/>\n<PARAM id=\"NoiseFilter 1\" value=\"1\"/>\n"
            "<PARAM id=\"Envelope 2Attack\" value=\"0\"/>\n<PARAM id=\"Envelope 2Sustain\" value=\"1\"/>\n<PARAM id=\"Envelope 2Level\" value=\"1\"/>\n";
        char wired[1024];
        key_again = 12000;
        if (play_equator1(1, 0, 1, 0, 0, 1, 0, plain, 127, a, other))
            CHECK(rms(a, 96) > 0 && rms(a + 12000, 96) > 2 * rms(a, 96), "Equator 1: only a voice's first note comes in softly (the second %.1f times as loud)", rms(a + 12000, 96) / rms(a, 96));
        snprintf(wired, sizeof wired, struck, 4, 1.0);
        if (play_equator1(1, 0, 1, 0, 0, 1, 0, wired, 127, a, other))
            CHECK(rms(a, 96) > 0.9 * rms(a + 12000, 96), "Equator 1: what Strike adds to the level is there at once (%.2f of the second note)", rms(a, 96) / rms(a + 12000, 96));
        if (play_equator1(1, 0, 0, 0, 0, 1, 0, (snprintf(wired, sizeof wired, bed, 1), wired), 127, a, other)
            && play_equator1(1, 0, 0, 0, 0, 1, 0, (snprintf(wired, sizeof wired, bed, 0), wired), 127, b, other)) {
            for (int i = 0; i < 24000; ++i) a[i] -= b[i];
            CHECK(rms(a + 12000, 48) > 0.6 * rms(a + 14400, 9600), "Equator 1: an envelope with no attack begins at its top (%.2f of it in the first ms)", rms(a + 12000, 48) / rms(a + 14400, 9600));
        }
        key_again = 0;
        snprintf(wired, sizeof wired, struck, 0, 0.3);
        if (play_equator1(1, 0, 1, 0, 0, 1, 0, wired, 127, a, other))
            CHECK(rms(a + 1200, 1200) < 0.3 * rms(a + 21600, 2400), "Equator 1: Strike lengthens an attack of nothing (%.2f of the level after 50 ms)", rms(a + 1200, 1200) / rms(a + 21600, 2400));
        /* a stepped random LFO on the pitch, 10 Hz: the first note begins at the bottom of its swing (-24), the next anywhere, no two notes step
           to the same value, and it steps every half turn */
        static const char stepped[] = "<CONNECTION source=\"LFO 1:0\" dest=\"Oscillator Coarse:1\" weight=\"0.5\" mapping=\"0\"/>\n</MODMATRIX>\n"
            "<PARAM id=\"LFO 1WaveShape\" value=\"6\"/>\n<PARAM id=\"LFO 1Polarity\" value=\"1\"/>\n<PARAM id=\"LFO 1Level\" value=\"1\"/>\n"
            "<PARAM id=\"LFO 1Trigger\" value=\"1\"/>\n<PARAM id=\"LFO 1Frequency\" value=\"0.25\"/>\n";   /* 10 Hz: a step every 2400 frames */
        key_again = 12000;
        if (play_equator1(0, 0, 0, 0, 0, 1, 0, stepped, 127, a, other)) {
            double at[6]; const int from[6] = {600, 3000, 5400, 12600, 15000, 17400};
            for (int i = 0; i < 6; ++i) at[i] = 12 * log2(pitch(a + from[i], 1500, 48000) / 220.0);
            CHECK(fabs(at[0] + 24) < 0.1 && at[3] > -23.5, "Equator 1: only a voice's first note finds a random LFO at its lowest (%.1f, then %.1f semitones)", at[0], at[3]);
            CHECK(fabs(at[1] - at[0]) > 0.5 && fabs(at[2] - at[1]) > 0.5, "Equator 1: a stepped random LFO steps every half turn (%.1f, %.1f, %.1f)", at[0], at[1], at[2]);
            CHECK(fabs(at[4] - at[1]) > 0.5, "a random LFO is not the same on every note (%.1f, %.1f)", at[1], at[4]);
        }
        key_again = 0;
        /* two loud sines on the band-pass's peak: its own saturation holds full resonance down; and half an octave below
           a notch at full resonance they pass nearly whole (0.96 of a quiet sound, less of a loud one) */
        static const char filter[] = "</MODMATRIX>\n<PARAM id=\"Filter 1Enabled\" value=\"%d\"/>\n<PARAM id=\"Filter 1Type\" value=\"%d\"/>\n"
            "<PARAM id=\"Filter 1CutOff\" value=\"%g\"/>\n<PARAM id=\"Filter 1Resonance\" value=\"%g\"/>\n";
        static const struct { int on, type; double cutoff, resonance; } filters[4] = {{1, 2, 0.3622, 0.4}, {1, 2, 0.3622, 1}, {1, 3, 0.4145, 1}, {0, 3, 0.4145, 1}};
        double loud[4] = {0, 0, 0, 0};
        for (int i = 0; i < 4; ++i) {
            char more[1024];
            snprintf(more, sizeof more, filter, filters[i].on, filters[i].type, filters[i].cutoff, filters[i].resonance);
            if (play_equator1(1, 0, 1, 0, 0, 1, 0, more, 127, a, other)) loud[i] = rms(a + 12000, 12000);
        }
        CHECK(loud[0] > 0 && loud[1] > 1.2 * loud[0] && loud[1] < 1.7 * loud[0], "a driven band-pass is held down at full resonance (%.2f times)", loud[1] / loud[0]);
        CHECK(loud[3] > 0 && loud[2] > 0.8 * loud[3] && loud[2] < 1.05 * loud[3], "a notch at full resonance is narrow (%.2f of the sound passes)", loud[2] / loud[3]);
    }

    /* what eight held notes cost here, at 48 kHz in buffers of 256 (the apps' budget is 25 % of one core); the two
       busy ones (busy.py) are wired as densely as real sounds, the made-up sample set standing in for the open one */
    static const char *usual[] = {"wave/sine.equatorpreset", "unison/voices 0.5.equatorpreset",
                                  "filter/type 7 res 0.7.equatorpreset", "fx big reverb/as it comes, held saw.equatorpreset",
                                  "bench/busy grains.equatorpreset", "bench/busy waves.equatorpreset"};
    tropic_assets made_host = {find_made, NULL, NULL};
    int many = argc > 2 ? argc - 2 : 6;
    for (int p = 0; p < many; ++p) {
        const char *heavy = argc > 2 ? argv[2 + p] : usual[p];
        t = open_made(laws, heavy, 48000, &made_host, why);
        if (!t) { printf("cost  not measured for '%s': %s\n", heavy, why); continue; }
        float bl[256], br[256];
        for (int k = 0; k < 8; ++k) tropic_note_on(t, 0, 2 + k, 48 + 4 * k, 100);
        clock_t c0 = clock();
        for (int b = 0; b < 48000 * 10 / 256; ++b) tropic_render(t, bl, br, 256);
        double used = (double) (clock() - c0) / CLOCKS_PER_SEC;
        printf("cost  eight notes of '%s': %.1f %% of one core\n", heavy, 100.0 * used / 10.0);
        tropic_close(t);
    }

    printf("%s: %d failed\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
