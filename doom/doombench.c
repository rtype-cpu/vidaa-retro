/* Off-screen speed test for PrBoom on the TV. Nothing is shown and no sound is played: the game is
   run as fast as it will go, left alone so it plays its own recorded demos, and each frame is timed.

   doombench <folder> <wad> [frames] [resolution] [threads] [colours] [picture every N frames]
     folder      holds the WAD and prboom.wad; pictures (shot-N.ppm) are written there
     resolution  320x200 ... 2560x1600, or WxH with "auto" (we then report that display size)
     threads     OFF, Auto, 2, 4, 8
     colours     16 or 24 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "libretro.h"

static const char *folder, *resolution = "320x200", *threads = "OFF", *colours = "16";
static enum retro_pixel_format format = RETRO_PIXEL_FORMAT_0RGB1555;
static unsigned frame_no, shot_every, last_w, last_h, no_picture;
static uint32_t picture_sum;
static long sound_frames;
static int auto_w, auto_h;

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

static void on_log(enum retro_log_level level, const char *fmt, ...)
{
    va_list ap;
    if (level < RETRO_LOG_WARN && !getenv("BENCH_VERBOSE")) return;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

static bool on_environment(unsigned cmd, void *data)
{
    switch (cmd) {
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        format = *(enum retro_pixel_format *)data;
        return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        *(const char **)data = folder;
        return true;
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        ((struct retro_log_callback *)data)->log = on_log;
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable *v = data;
        v->value = NULL;
        if (!strcmp(v->key, "prboom-resolution")) v->value = auto_w ? "auto" : resolution;
        else if (!strcmp(v->key, "prboom-render_threads")) v->value = threads;
        else if (!strcmp(v->key, "prboom-color_format")) v->value = colours[0] == '2' ? "24bits (truecolor)" : "16bits";
        return v->value != NULL;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
        *(bool *)data = false;
        return true;
    case RETRO_ENVIRONMENT_SET_GEOMETRY:
    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
    case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
    case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
        return true;
    }
    return false;
}

static void save_picture(const void *data, unsigned w, unsigned h, size_t pitch)
{
    char name[512];
    FILE *f;
    unsigned x, y;
    snprintf(name, sizeof name, "%s/shot-%u.ppm", folder, frame_no);
    f = fopen(name, "wb");
    if (!f) return;
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (y = 0; y < h; y++) {
        const uint8_t *row = (const uint8_t *)data + y * pitch;
        for (x = 0; x < w; x++) {
            uint8_t rgb[3];
            if (format == RETRO_PIXEL_FORMAT_XRGB8888) {
                uint32_t p = ((const uint32_t *)row)[x];
                rgb[0] = p >> 16; rgb[1] = p >> 8; rgb[2] = p;
            } else {
                uint16_t p = ((const uint16_t *)row)[x];
                rgb[0] = (p >> 11) << 3; rgb[1] = (p >> 5) << 2; rgb[2] = p << 3;
            }
            fwrite(rgb, 1, 3, f);
        }
    }
    fclose(f);
}

static void on_video(const void *data, unsigned w, unsigned h, size_t pitch)
{
    if (!data) { no_picture++; return; }
    last_w = w; last_h = h;
    if (frame_no % 60 == 0) {           /* a cheap fingerprint, so two settings can be compared */
        unsigned y;
        for (y = 0; y < h; y += 16) {
            const uint32_t *row = (const uint32_t *)((const uint8_t *)data + y * pitch);
            picture_sum = picture_sum * 31 + row[w / 8] + row[w / 5];
        }
    }
    if (shot_every && frame_no && frame_no % shot_every == 0) save_picture(data, w, h, pitch);
}

static size_t on_sound(const int16_t *data, size_t frames) { sound_frames += frames; return frames; }
static void on_sound_one(int16_t l, int16_t r) { sound_frames++; }
static void on_poll(void) {}
static int16_t on_input(unsigned port, unsigned device, unsigned index, unsigned id) { return 0; }

static int by_size(const void *a, const void *b)
{
    float d = *(const float *)a - *(const float *)b;
    return d < 0 ? -1 : d > 0;
}

int main(int argc, char **argv)
{
    struct retro_game_info game = {0};
    struct retro_system_av_info av;
    char path[512];
    unsigned frames, block = 600, i, n = 0;
    float *times;
    double start, sum = 0;

    if (argc < 3) { fprintf(stderr, "usage: doombench <folder> <wad> [frames] [resolution] [threads] [16|24] [shots]\n"); return 2; }
    folder = argv[1];
    frames = argc > 3 ? atoi(argv[3]) : 3600;
    if (argc > 4) resolution = argv[4];
    if (argc > 5) threads = argv[5];
    if (argc > 6) colours = argv[6];
    if (argc > 7) shot_every = atoi(argv[7]);
    if (getenv("BENCH_AUTO")) sscanf(getenv("BENCH_AUTO"), "%dx%d", &auto_w, &auto_h);
    times = malloc(frames * sizeof *times);
    snprintf(path, sizeof path, "%s/%s", folder, argv[2]);

    retro_set_environment(on_environment);
    retro_set_video_refresh(on_video);
    retro_set_audio_sample(on_sound_one);
    retro_set_audio_sample_batch(on_sound);
    retro_set_input_poll(on_poll);
    retro_set_input_state(on_input);
    retro_init();
    game.path = path;
    start = now();
    if (!retro_load_game(&game)) { fprintf(stderr, "the game did not load: %s\n", path); return 1; }
    retro_get_system_av_info(&av);
    printf("loaded in %.0f ms; picture %ux%u (limit %ux%u), %.2f frames/s, sound %.0f Hz, colours %s, threads %s\n",
           now() - start, av.geometry.base_width, av.geometry.base_height, av.geometry.max_width,
           av.geometry.max_height, av.timing.fps, av.timing.sample_rate,
           format == RETRO_PIXEL_FORMAT_XRGB8888 ? "24-bit" : "16-bit", threads);
    fflush(stdout);

    for (frame_no = 0; frame_no < frames; frame_no++) {
        double t = now();
        retro_run();
        times[frame_no] = now() - t;
        sum += times[frame_no];
        if ((frame_no + 1) % block == 0) {
            float worst = 0, total = 0;
            for (i = frame_no + 1 - block; i <= frame_no; i++) { total += times[i]; if (times[i] > worst) worst = times[i]; }
            printf("frames %5u-%5u: average %6.2f ms (%6.1f a second), slowest %6.2f ms\n", frame_no + 1 - block,
                   frame_no, total / block, 1000.0 * block / total, worst);
            fflush(stdout);
        }
    }
    if (getenv("BENCH_LATE")) {              /* where the slow frames are: frame number and ms */
        for (i = 0; i < frames; i++) if (times[i] > 16.7f) printf("%u:%.0f ", i, times[i]);
        printf("\n");
    }
    /* The first 600 frames are the title picture; the demo that follows is the real load. */
    for (i = frames > 1200 ? 600 : 0, sum = 0; i < frames; i++, n++) { times[n] = times[i]; sum += times[i]; }
    qsort(times, n, sizeof *times, by_size);
    printf("RESULT %s threads=%s colours=%s size=%ux%u: average %.2f ms = %.1f frames/s; 99%% of frames under %.2f ms; "
           "slowest %.2f ms; frames over 16.7 ms: %u of %u; sound %ld; no-picture frames %u; fingerprint %08x\n",
           auto_w ? "auto" : resolution, threads, colours, last_w, last_h, sum / n, 1000.0 * n / sum,
           times[n * 99 / 100], times[n - 1], (unsigned)(n - (unsigned)(
               ({ unsigned k = 0; while (k < n && times[k] <= 16.7f) k++; k; }))), n, sound_frames, no_picture, picture_sum);
    return 0;
}
