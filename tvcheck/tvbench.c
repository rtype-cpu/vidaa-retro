/* tvbench: tries a VIDAA TV's screen, GPU, sound and controller for real, and measures how fast it is
 * next to the TV vidaa-retro was built on (a Hisense 100U7: 4 x Cortex-A73, Mali-G57).
 *
 *   tvbench probe      shows nothing: loads the TV's libraries, opens the sound output, times the processor
 *   tvbench            the on-screen test on the 1920x1080 graphics layer: a screen saying what the TV has,
 *                      then, after a button press, about a minute of tests (add `auto` to skip the wait)
 *   tvbench 4k         the same on the 3840x2160 layer (only if the plain test worked: switching the
 *                      layer's size is the riskiest thing these programs do on an unknown TV)
 *
 *   tvbench shots      also saves a picture of every screen as tvbench-shot-N.bmp (for checking the layout)
 *   tvbench stuck      a test of the way out: it ignores every button, so only pressing Back five times quickly
 *                      (handled by the screen driver, not by this program) can close it
 *
 * Everything it finds goes to tvbench-report.txt in the current folder: the report to send to anyone
 * trying to make these programs work on another TV. It holds no addresses or serial numbers.
 * Back or Home on the remote, or Start on a controller, ends it early; pressing Back five times
 * quickly always closes it (that is the screen driver's doing, and works even if this program hangs).
 *
 * If the TV's GPU cannot be used it draws without it (processor tests only); if that is refused too,
 * nothing is shown and what it found is printed and saved in the report.
 *
 * Built on SDL2 with the sdl2-vidaa drivers; it uses only SDL's ordinary 2D renderer, so it is also a
 * small example of an SDL program for this TV.
 */
#include <dlfcn.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "SDL.h"
#include "../native-host/font.h"

/* What the reference TV scored (Hisense 100U7SAU, firmware V02.09.50U.Q0311, 28 November 2026). */
#define REF_CPU1 2530.0     /* processor work units a second, one thread */
#define REF_CPUN 8000.0     /* the same on all cores */
#define REF_FILL 1300.0     /* million pixels a second, blended fill, 1080 layer */
#define REF_SPRITES 4750.0  /* sprites drawn while holding 60 frames a second, 1080 layer */
#define REF_SPRITES_4K 950.0  /* the same on the 3840x2160 layer, where each sprite covers four times the pixels */
#define ref_sprites (H >= 2000 ? REF_SPRITES_4K : REF_SPRITES)

static FILE *out;
static void say(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    if (out) { vfprintf(out, fmt, ap); fputc('\n', out); fflush(out); }
    va_end(ap);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    putchar('\n');
    fflush(stdout);
    va_end(ap);
}

/* ---- processor work: a mix of whole-number and floating-point arithmetic, about what emulators do ---- */
static volatile int work_stop;
static unsigned work_unit(unsigned seed)
{
    unsigned h = seed, i;
    float x = 0.0f, y = 0.0f, cx = -0.7f + (float)(seed & 255) * 0.001f, cy = 0.27f;
    static unsigned char mem[65536];
    for (i = 0; i < 20000; i++) {                 /* table look-ups and bit work */
        h ^= h << 13; h ^= h >> 17; h ^= h << 5;
        mem[h & 65535] = (unsigned char)(mem[(h >> 8) & 65535] + (h >> 24));
    }
    for (i = 0; i < 20000; i++) {                 /* floating point */
        float t = x * x - y * y + cx;
        y = 2.0f * x * y + cy;
        x = t;
        if (x * x + y * y > 4.0f) { x = 0.0f; y = 0.0f; }
    }
    return h + (unsigned)(x * 1000.0f) + mem[h & 65535];
}
static int work_thread(void *arg)
{
    unsigned long *count = (unsigned long *)arg;
    unsigned seed = 12345;
    while (!work_stop) { seed = work_unit(seed); (*count)++; }
    return 0;
}
/* Starts `threads` workers; the caller keeps the screen alive and calls work_end after `seconds`. */
static SDL_Thread *workers[16];
static unsigned long counts[16];
static Uint64 work_t0;
static int work_n;
static void work_begin(int threads)
{
    int i;
    work_stop = 0;
    work_n = threads > 16 ? 16 : threads;
    for (i = 0; i < work_n; i++) { counts[i] = 0; workers[i] = SDL_CreateThread(work_thread, "work", &counts[i]); }
    work_t0 = SDL_GetPerformanceCounter();
}
static double work_end(void)
{
    double secs, total = 0;
    int i;
    work_stop = 1;
    secs = (double)(SDL_GetPerformanceCounter() - work_t0) / (double)SDL_GetPerformanceFrequency();
    for (i = 0; i < work_n; i++) { SDL_WaitThread(workers[i], NULL); total += counts[i]; }
    return total / secs;
}

/* ---- what this TV is: a short table for the screen, and the long version for the report ---- */
enum { GOOD, DIFFERENT, MISSING, PLAIN };
static struct { char label[16], value[120]; int status; } rows[24];
static int nrows;
static void row(int status, const char *label, const char *fmt, ...)
{
    static const char *mark[] = { "ok   ", "DIFF ", "STOP ", "     " };
    va_list ap;
    if (nrows >= 24) return;
    va_start(ap, fmt);
    vsnprintf(rows[nrows].value, sizeof(rows[nrows].value), fmt, ap);
    va_end(ap);
    SDL_strlcpy(rows[nrows].label, label, sizeof(rows[nrows].label));
    rows[nrows].status = status;
    say("%s %-12s %s", mark[status], label, rows[nrows].value);
    nrows++;
}
static void detail(const char *fmt, ...)      /* to the report only */
{
    va_list ap;
    if (!out) return;
    va_start(ap, fmt);
    vfprintf(out, fmt, ap);
    fputc('\n', out);
    va_end(ap);
}
static int first_line(const char *path, char *buf, int size)
{
    FILE *f = fopen(path, "r");
    int n;
    buf[0] = 0;
    if (!f) return 0;
    n = (int)fread(buf, 1, (size_t)size - 1, f);
    fclose(f);
    buf[n > 0 ? n : 0] = 0;
    for (n = 0; buf[n]; n++) if (buf[n] == '\n' || buf[n] == '\r') { buf[n] = 0; break; }
    return buf[0] != 0;
}
static int find_in_file(const char *path, const char *key, char *buf, int size)   /* "key ... : value" */
{
    FILE *f = fopen(path, "r");
    char line[512];
    buf[0] = 0;
    if (!f) return 0;
    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, key, strlen(key))) {
            char *v = strchr(line, ':');
            if (v) { v++; while (*v == ' ' || *v == '\t') v++; SDL_strlcpy(buf, v, (size_t)size); buf[strcspn(buf, "\r\n")] = 0; }
            break;
        }
    }
    fclose(f);
    return buf[0] != 0;
}
static const char *search_dirs(void)
{
    static char dirs[4096];
    const char *e = getenv("LD_LIBRARY_PATH");
    SDL_snprintf(dirs, sizeof(dirs), "%s:/lib:/usr/lib:/vendor/lib:/basic/lib:/system/lib", e ? e : "");
    return dirs;
}
#include <dirent.h>
#include <sys/statvfs.h>
#include <gnu/libc-version.h>
/* Lists, in the report, every library whose name starts with one of the given words. */
static void list_libraries(void)
{
    static const char *want[] = { "libdirectfb", "libEGL", "libGLES", "libmali", "libasound", "libdrm", "libgbm", "libwayland-client",
                                  "libvulkan", "libSDL", "libpulse", "libtinyalsa", "libhwcomposer", "libgui", "libui" };
    char dirs[4096], *d, *save = NULL;
    SDL_strlcpy(dirs, search_dirs(), sizeof(dirs));
    detail("\n== libraries of interest (name starts with a graphics or sound library's name) ==");
    for (d = strtok_r(dirs, ":", &save); d; d = strtok_r(NULL, ":", &save)) {
        DIR *dir = opendir(d);
        struct dirent *e;
        if (!dir) continue;
        while ((e = readdir(dir))) {
            unsigned i;
            for (i = 0; i < sizeof(want) / sizeof(want[0]); i++)
                if (!strncmp(e->d_name, want[i], strlen(want[i]))) { detail("  %s/%s", d, e->d_name); break; }
        }
        closedir(dir);
    }
}
static void copy_file_to_report(const char *title, const char *path, const char *skip)
{
    FILE *f = fopen(path, "r");
    char line[512];
    int n = 0;
    detail("\n== %s (%s) ==", title, path);
    if (!f) { detail("  (cannot be read)"); return; }
    while (fgets(line, sizeof(line), f) && n++ < 200) {
        line[strcspn(line, "\r\n")] = 0;
        if (skip && !strncmp(line, skip, strlen(skip))) continue;       /* serial numbers stay out of the report */
        if (!strncmp(line, "P: Phys", 7) || !strncmp(line, "U: Uniq", 7)) continue;   /* so do device addresses */
        detail("  %s", line);
    }
    fclose(f);
}
static void list_dir(const char *title, const char *path)
{
    DIR *dir = opendir(path);
    struct dirent *e;
    char line[1024] = "";
    detail("\n== %s (%s) ==", title, path);
    if (!dir) { detail("  (not there)"); return; }
    while ((e = readdir(dir))) {
        if (e->d_name[0] == '.') continue;
        if (strlen(line) + strlen(e->d_name) > 100) { detail("  %s", line); line[0] = 0; }
        SDL_strlcat(line, e->d_name, sizeof(line)); SDL_strlcat(line, " ", sizeof(line));
    }
    if (line[0]) detail("  %s", line);
    closedir(dir);
}
static int have_lib(const char *name)
{
    void *l = dlopen(name, RTLD_NOW | RTLD_GLOBAL);
    return l != NULL;
}
static int sound_opens(const char **which)
{
    void *alsa = dlopen("libasound.so.2", RTLD_NOW), *pcm = NULL;
    int (*open_)(void **, const char *, int, int), (*close_)(void *);
    *which = "none";
    if (!alsa) return 0;
    *(void **)&open_ = dlsym(alsa, "snd_pcm_open");
    *(void **)&close_ = dlsym(alsa, "snd_pcm_close");
    if (!open_ || !close_) return 0;
    if (open_(&pcm, "tvavs", 0, 0) >= 0) { close_(pcm); *which = "tvavs"; return 1; }
    if (open_(&pcm, "plug:sharespeakout", 0, 0) >= 0) { close_(pcm); *which = "plug:sharespeakout"; return 2; }
    return 0;
}
/* Everything that can be learned without touching the screen. Returns how many needed things are missing. */
static int gather_system(void)
{
    char a[256], b[256], part[32];
    const char *cpu = "unknown processor", *snd;
    int cores = SDL_GetCPUCount(), mhz = 0, neon, s, missing = 0;
    long total = 0, avail = 0;
    struct statvfs fs;
    FILE *f;

    detail("tvbench report. It holds no network addresses, serial numbers or account details.");
    detail("Reference TV: Hisense 100U7SAU, firmware V02.09.50U.Q0311, MediaTek MT5896, 4 x Cortex-A73, Mali-G57.\n");
    if (first_line("/proc/device-tree/model", a, sizeof(a))) row(PLAIN, "Chip", "%s", a);
    find_in_file("/proc/cpuinfo", "CPU part", part, sizeof(part));
    {
        static const char *known[][2] = { { "0xd09", "Cortex-A73" }, { "0xd03", "Cortex-A53" }, { "0xd04", "Cortex-A35" }, { "0xd05", "Cortex-A55" },
            { "0xd07", "Cortex-A57" }, { "0xd08", "Cortex-A72" }, { "0xd0a", "Cortex-A75" }, { "0xd0b", "Cortex-A76" }, { "0xc07", "Cortex-A7" },
            { "0xc09", "Cortex-A9" }, { "0xc0f", "Cortex-A15" } };
        unsigned i;
        for (i = 0; i < sizeof(known) / sizeof(known[0]); i++) if (!strcmp(part, known[i][0])) cpu = known[i][1];
    }
    if (first_line("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", a, sizeof(a))) mhz = atoi(a) / 1000;
    find_in_file("/proc/cpuinfo", "Features", b, sizeof(b));
    neon = strstr(b, "neon") || strstr(b, "asimd");
    s = !neon ? MISSING : (!strcmp(part, "0xd09") && cores >= 4) ? GOOD : DIFFERENT;
    if (!neon) missing++;
    row(s, "Processor", "%d x %s%s%s, %d MHz%s", cores, cpu, cpu[0] == 'u' ? " " : "", cpu[0] == 'u' ? part : "", mhz, neon ? ", NEON" : ", NO NEON");
    if (find_in_file("/proc/meminfo", "MemTotal", a, sizeof(a))) total = atol(a) / 1024;
    if (find_in_file("/proc/meminfo", "MemAvailable", a, sizeof(a))) avail = atol(a) / 1024;
    row(avail >= 600 ? GOOD : DIFFERENT, "Memory", "%ld MB, %ld MB free now%s", total, avail, avail >= 600 ? "" : " (Dreamcast and GZDoom may not fit)");
    first_line("/proc/version", a, sizeof(a));
    { char *p = strstr(a, " ("); if (p) *p = 0; }
    row(GOOD, "System", "%s, 32-bit ARM, glibc %s", a + (strncmp(a, "Linux version ", 14) ? 0 : 14), gnu_get_libc_version());
    s = have_lib("libdirectfb-1.4.so.0");
    if (!s) missing++;
    row(s ? GOOD : MISSING, "Screen", s ? "DirectFB 1.4 library present" : "NO DirectFB 1.4 library: the screen code cannot work here");
    s = have_lib("libmali.so");
    row(s ? GOOD : DIFFERENT, "GPU driver", s ? "ARM Mali library present (libmali.so)" : "no libmali.so: GPU drawing needs work for this TV");
    s = sound_opens(&snd);
    row(s == 1 ? GOOD : s == 2 ? DIFFERENT : MISSING, "Sound", s ? "ALSA, output '%s' opens" : "no ALSA output opens: programs would be silent", snd);
    if (statvfs("/APPS", &fs) == 0)
        row(GOOD, "Storage", "/APPS, %lu MB free (programs need about 65 MB, games extra)", (unsigned long)((double)fs.f_bavail * fs.f_frsize / 1048576.0));
    else row(DIFFERENT, "Storage", "no /APPS folder: the programs need a place they may run from");
    if (first_line("/sys/fs/selinux/enforce", a, sizeof(a))) row(PLAIN, "Security", a[0] == '1' ? "SELinux enforcing (programs run from /APPS)" : "SELinux present, not enforcing");
    else row(PLAIN, "Security", "no SELinux");
    f = fopen("/APPS/launcher/allowlist", "r");
    row(PLAIN, "Home tiles", f ? "launcher installed: programs can have Home-screen tiles" : "launcher not installed: programs start over SSH only");
    if (f) fclose(f);

    copy_file_to_report("processor", "/proc/cpuinfo", "Serial");
    copy_file_to_report("kernel", "/proc/version", NULL);
    copy_file_to_report("memory", "/proc/meminfo", NULL);
    copy_file_to_report("sound cards", "/proc/asound/cards", NULL);
    copy_file_to_report("input devices", "/proc/bus/input/devices", "U: Uniq");
    list_dir("devices", "/dev");
    list_dir("graphics devices", "/dev/dri");
    list_libraries();
    detail("\n== library search path ==\n  %s", search_dirs());
    detail("");
    return missing;
}

/* ---- probe: nothing on screen ---- */
static int probe(void)
{
    int missing, cores;
    double one, all;
    say("tvbench probe: nothing is shown on the screen");
    SDL_Init(SDL_INIT_TIMER);
    missing = gather_system();
    cores = SDL_GetCPUCount();
    work_begin(1); SDL_Delay(3000); one = work_end();
    work_begin(cores); SDL_Delay(3000); all = work_end();
    say("processor, one thread: %.0f units a second (%.0f%% of the reference TV)", one, one * 100.0 / REF_CPU1);
    say("processor, %d threads: %.0f units a second (%.0f%% of the reference TV)", cores, all, all * 100.0 / REF_CPUN);
    if (missing) say("VERDICT: %d thing(s) the programs need are missing (the STOP lines). Do not run the on-screen test.", missing);
    else say("VERDICT: what the programs need is here. Next: ./tvbench   (the on-screen test, about a minute)");
    say("The full report is in tvbench-report.txt in this folder.");
    return missing ? 1 : 0;
}
/* ---- drawing text ---- */
static SDL_Renderer *ren;
static SDL_Texture *font_tex, *ball;
static int W, H, scale;
static void text(int x, int y, float size, Uint8 r, Uint8 g, Uint8 b, const char *fmt, ...)
{
    char line[200];
    va_list ap;
    int i;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    SDL_SetTextureColorMod(font_tex, r, g, b);
    for (i = 0; line[i]; i++) {
        int c = (unsigned char)line[i];
        SDL_Rect src, dst;
        if (c < 32 || c > 126) c = '?';
        src.x = (c - 32) * FONT_W; src.y = 0; src.w = FONT_W; src.h = FONT_H;
        dst.x = x + (int)(i * FONT_W * size); dst.y = y; dst.w = (int)(FONT_W * size + 0.999f); dst.h = (int)(FONT_H * size);
        SDL_RenderCopy(ren, font_tex, &src, &dst);
    }
}
static void make_textures(void)
{
    static Uint32 px[95 * FONT_W * FONT_H], bp[64 * 64];
    int c, x, y;
    for (c = 0; c < 95; c++)
        for (y = 0; y < FONT_H; y++)
            for (x = 0; x < FONT_W; x++)
                px[y * 95 * FONT_W + c * FONT_W + x] = 0x00ffffffu | ((Uint32)font_bits[c][y * FONT_W + x] << 24);
    font_tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 95 * FONT_W, FONT_H);
    SDL_UpdateTexture(font_tex, NULL, px, 95 * FONT_W * 4);
    SDL_SetTextureBlendMode(font_tex, SDL_BLENDMODE_BLEND);
    for (y = 0; y < 64; y++)
        for (x = 0; x < 64; x++) {
            float dx = (x - 31.5f) / 31.5f, dy = (y - 31.5f) / 31.5f, d = dx * dx + dy * dy;
            float lx = dx + 0.35f, ly = dy + 0.35f, light = 1.0f - (lx * lx + ly * ly) * 0.55f;
            Uint32 v = (Uint32)((light < 0.25f ? 0.25f : light) * 255.0f);
            bp[y * 64 + x] = d <= 1.0f ? (0xff000000u | (v << 16) | (v << 8) | v) : 0;
        }
    ball = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 64, 64);
    SDL_UpdateTexture(ball, NULL, bp, 64 * 4);
    SDL_SetTextureBlendMode(ball, SDL_BLENDMODE_BLEND);
}

/* ---- the on-screen stages ---- */
static void (*gl_finish)(void);
static int quit_asked, play_dead;      /* play_dead: a test switch, the program ignores every request to stop */
static void events(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (play_dead) continue;
        if (e.type == SDL_QUIT) quit_asked = 1;
        if (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) quit_asked = 1;
        if (e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.button == SDL_CONTROLLER_BUTTON_START) quit_asked = 1;
        if (e.type == SDL_JOYBUTTONDOWN && e.jbutton.button == 9) quit_asked = 1;
    }
}
static double now(void) { return (double)SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency(); }
/* `tvbench shots` saves a picture of every screen (tvbench-shot-N.bmp), for checking the layout
 * without standing in front of the TV: each time the title changes, the frame 1.5 seconds later is kept. */
static int shots_on, shot_number;
static char shot_title[64];
static double shot_due;
static double now(void);
static void shot_check(void)
{
    char name[64];
    SDL_Surface *pic;
    if (!shots_on || shot_due == 0 || now() < shot_due) return;
    shot_due = 0;
    pic = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!pic) return;
    if (SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ARGB8888, pic->pixels, pic->pitch) == 0) {
        SDL_snprintf(name, sizeof(name), "tvbench-shot-%d.bmp", ++shot_number);
        SDL_SaveBMP(pic, name);
        say("picture saved: %s (%s)", name, shot_title);
    }
    SDL_FreeSurface(pic);
}
static void header(const char *title, const char *what)
{
    SDL_Rect bar = { 0, 0, W, 44 * scale };
    if (shots_on && strcmp(title, shot_title)) { SDL_strlcpy(shot_title, title, sizeof(shot_title)); shot_due = now() + 1.5; }
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 170);
    SDL_RenderFillRect(ren, &bar);
    text(24 * scale, 8 * scale, scale, 255, 220, 120, "%s", title);
    text(24 * scale + (int)(strlen(title) + 2) * FONT_W * scale, 8 * scale, scale, 220, 220, 220, "%s", what);
}
static void finish_frame(void)
{
    shot_check();
    SDL_RenderPresent(ren);
    if (gl_finish) gl_finish();           /* wait for the GPU, so that the time measured is the real one */
}

static struct { float x, y, vx, vy; Uint8 r, g, b; } *sp;
#define MAX_SPRITES 400000

int main(int argc, char **argv)
{
    int four_k = 0, wait_for_button = 1, cores, i, frames, gpu_ok = 1, missing;
    SDL_Window *win;
    SDL_RendererInfo info;
    SDL_AudioSpec want, got;
    SDL_AudioDeviceID dev;
    const unsigned char *(*gl_string)(unsigned) = NULL;
    double cpu1 = 0, cpun = 0, fill = 0, held = 0, pace_fps = 0, pace_gap = 0, t0, t;
    int sprites_held = 0, sound_ok = 0, pads;
    char pad_name[80] = "none", gpu_name[100] = "", gpu_error[240] = "";

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "4k")) four_k = 1;
        if (!strcmp(argv[i], "auto")) wait_for_button = 0;      /* do not wait on the first screen (for scripts) */
        if (!strcmp(argv[i], "shots")) shots_on = 1;            /* save a picture of every screen */
        if (!strcmp(argv[i], "stuck")) play_dead = 1;           /* test of the way out: ignore the remote and every quit request */
    }
    out = fopen("tvbench-report.txt", "w");
    if (argc > 1 && !strcmp(argv[1], "probe")) return probe();
    if (!four_k) setenv("SDL_VIDAA_MODE", "1080", 1);
    say("tvbench: the on-screen test");
    missing = gather_system();
    if (missing) {
        say("VERDICT: %d thing(s) the programs need are missing (the STOP lines), so nothing can be shown on this TV's screen.", missing);
        say("The report in tvbench-report.txt is what a developer would need to look at.");
        return 1;
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        say("STOP  SDL could not start: %s", SDL_GetError());
        return 1;
    }
    win = SDL_CreateWindow("tvbench", 0, 0, 1280, 720, SDL_WINDOW_FULLSCREEN_DESKTOP);
    if (!win) {
        say("STOP  the TV's screen layer could not be taken: %s", SDL_GetError());
        say("Nothing can be shown. The report in tvbench-report.txt is what a developer would need to look at.");
        SDL_Quit();
        return 1;
    }
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    if (!ren) {
        /* The GPU cannot be used. Find out why, then try to draw without it: the screen driver can copy
         * a picture into a DirectFB window of its own (never into the screen layer itself: that
         * panicked the kernel of the reference TV). If that is refused too, the answer is text only. */
        char soft_error[240];
        SDL_strlcpy(gpu_error, SDL_GetError(), sizeof(gpu_error));
        if (SDL_GL_LoadLibrary(NULL) != 0)         /* SDL's own message is general: ask the driver why */
            SDL_strlcpy(gpu_error, SDL_GetError(), sizeof(gpu_error));
        else
            SDL_strlcat(gpu_error, " (the GPU library loads; the failure came when making the drawing surface or context: see the sdl-vidaa lines printed above)", sizeof(gpu_error));
        gpu_ok = 0;
        detail("");
        detail("== GPU ==");
        detail("  not usable: %s", gpu_error);
        SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");     /* or SDL would look for the GPU again */
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
        if (!ren) {
            SDL_Surface *probe_surface = SDL_GetWindowSurface(win);  /* asks the driver directly, for its own reason */
            SDL_strlcpy(soft_error, probe_surface ? "SDL's software renderer did not start" : SDL_GetError(), sizeof(soft_error));
            row(MISSING, "GPU", "NOT USABLE: %.110s", gpu_error);
            row(MISSING, "No-GPU draw", "NOT USABLE: %.110s", soft_error);
            detail("  drawing without the GPU: not usable: %s", soft_error);
            say("VERDICT: the screen layer was taken, but neither the GPU nor drawing without it could be used, so");
            say("nothing can be shown and the programs cannot run on this TV as they are. Every program here draws");
            say("through the GPU (OpenGL ES from ARM's Mali driver, given the DirectFB layer as its window).");
            say("What would help someone add support: the file tvbench-report.txt in this folder. It lists the");
            say("processor, the graphics and sound libraries found, the device files, and the exact errors above.");
            SDL_Quit();
            if (out) fclose(out);
            return 2;
        }
    }
    SDL_GetRendererInfo(ren, &info);
    SDL_GetRendererOutputSize(ren, &W, &H);
    scale = H >= 2000 ? 4 : 2;
    row(GOOD, "Picture", "%dx%d graphics layer taken", W, H);
    if (!gpu_ok) {
        row(MISSING, "GPU", "NOT USABLE: %.110s", gpu_error);
        row(DIFFERENT, "No-GPU draw", "works: this screen is drawn by the processor into a window");
        row(PLAIN, "", "Simple 2D programs can run this way. GZDoom and Dreamcast need the GPU;");
        row(PLAIN, "", "the report file is what someone adding GPU support would start from.");
        detail("  drawing without the GPU: works (a DirectFB window)");
    }
    if (gpu_ok) {
        const char *version, *ext;
        int es_major = 2, clamp, packed;
        *(void **)&gl_string = SDL_GL_GetProcAddress("glGetString");
        *(void **)&gl_finish = SDL_GL_GetProcAddress("glFinish");
        version = gl_string ? (const char *)gl_string(0x1F02) : "";
        ext = gl_string ? (const char *)gl_string(0x1F03) : "";
        if (!version) version = "";
        if (!ext) ext = "";
        SDL_snprintf(gpu_name, sizeof(gpu_name), "%s (%s)", gl_string ? (const char *)gl_string(0x1F01) : "?", gl_string ? (const char *)gl_string(0x1F00) : "?");
        if (!strncmp(version, "OpenGL ES ", 10)) es_major = atoi(version + 10);
        clamp = strstr(ext, "GL_OES_texture_npot") != NULL || es_major >= 3;     /* textures of any size */
        packed = strstr(ext, "GL_OES_packed_depth_stencil") != NULL || es_major >= 3;
        row(strstr(gpu_name, "Mali-G57") ? GOOD : DIFFERENT, "GPU", "%s", gpu_name);
        {
            char v[40];
            SDL_strlcpy(v, version, sizeof(v));
            if (strstr(v, " v")) *strstr(v, " v") = 0;         /* drop the driver's build name */
            row(es_major >= 3 ? GOOD : DIFFERENT, "OpenGL ES", "%s%s", v, es_major >= 3 ? "" : " (Dreamcast needs 3.0)");
        }
        row(clamp && packed && info.max_texture_width >= 4096 ? GOOD : DIFFERENT, "GPU features", "depth+stencil %s, any-size textures %s, textures to %d",
            packed ? "yes" : "NO", clamp ? "yes" : "NO", info.max_texture_width);
        detail("\n== GPU ==\n  vendor: %s\n  renderer: %s\n  version: %s\n  shading language: %s\n  extensions: %s\n",
               (const char *)gl_string(0x1F00), (const char *)gl_string(0x1F01), version, (const char *)gl_string(0x8B8C), ext);
    }
    make_textures();
    cores = SDL_GetCPUCount();
    SDL_zero(want);
    want.freq = 48000; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
    dev = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);       /* silence is queued: only that it opens is tested */
    sound_ok = dev != 0;
    if (!sound_ok) row(DIFFERENT, "Sound (SDL)", "does not open through SDL: %.80s", SDL_GetError());
    pads = SDL_NumJoysticks();
    if (pads > 0) {
        SDL_snprintf(pad_name, sizeof(pad_name), "%s%s", SDL_JoystickNameForIndex(0), SDL_IsGameController(0) ? " (layout known)" : " (no layout: raw buttons)");
        if (SDL_IsGameController(0)) SDL_GameControllerOpen(0); else SDL_JoystickOpen(0);
    }
    row(pads > 0 && SDL_IsGameController(0) ? GOOD : pads > 0 ? DIFFERENT : PLAIN, "Controller", "%s", pads > 0 ? pad_name : "none plugged in (the remote works for this test)");
    if (out) fflush(out);

    /* the first screen: what this TV has, and a button to go on */
    {
        int go = 0, top = 54 * scale, lh = (H - 108 * scale - top) / (nrows > 0 ? nrows : 1);
        float small = scale * 0.75f;
        if (lh > 25 * scale) lh = 25 * scale;
        static const Uint8 colour[4][3] = { { 110, 230, 130 }, { 240, 200, 90 }, { 255, 110, 110 }, { 200, 200, 200 } };
        static const char *word[4] = { "ok", "DIFF", "STOP", "" };
        SDL_RenderSetVSync(ren, 1);
        t0 = now();
        while (!go && !quit_asked) {
            SDL_Event e;
            t = now() - t0;
            while (SDL_PollEvent(&e)) {
                if (play_dead) continue;
                if (e.type == SDL_QUIT) quit_asked = 1;
                else if (e.type == SDL_KEYDOWN && !e.key.repeat) { if (e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) quit_asked = 1; else go = 1; }
                else if (e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_JOYBUTTONDOWN) go = 1;
            }
            if (!wait_for_button && t > 4.0) go = 1;
            if (t > 600.0) quit_asked = 1;                         /* nobody there: do not sit on the screen for ever */
            SDL_SetRenderDrawColor(ren, 10, 14, 34, 255);
            SDL_RenderClear(ren);
            header("This TV", "next to the TV these programs were made on");
            for (i = 0; i < nrows; i++) {
                int s = rows[i].status, y = top + i * lh;
                text(W / 24, y, small, colour[s][0], colour[s][1], colour[s][2], "%-5s", word[s]);
                text(W / 24 + (int)(6 * FONT_W * small), y, small, 150, 190, 255, "%-13s", rows[i].label);
                text(W / 24 + (int)(20 * FONT_W * small), y, small, 235, 235, 235, "%.82s", rows[i].value);
            }
            text(W / 24, H - 100 * scale, small, 150, 150, 150,
                 "ok = same as the reference TV.  DIFF = different, may need work.  Report: tvbench-report.txt");
            text(W / 24, H - 72 * scale, small, 120, 210, 255,
                 "The remote controls this program now, not the TV. Back 5 times quickly always closes it.");
            if (wait_for_button) {
                Uint8 v = (Uint8)(170 + 80 * sin(t * 4.0));
                text(W / 24, H - 40 * scale, scale, v, v, 120, "Press OK or any controller button to start the tests (about a minute).");
            } else text(W / 24, H - 40 * scale, scale, 200, 200, 120, "Starting the tests...");
            shot_check();
            SDL_RenderPresent(ren);
        }
    }

    /* 1 and 2: the processor, while a bar moves so that the screen is seen to be alive */
    for (i = 0; i < 2 && !quit_asked; i++) {
        int threads = i == 0 ? 1 : cores;
        SDL_RenderSetVSync(ren, 1);
        work_begin(threads);
        t0 = now();
        while ((t = now() - t0) < 6.0 && !quit_asked) {
            SDL_Rect bar;
            events();
            SDL_SetRenderDrawColor(ren, 10, 14, 34, 255);
            SDL_RenderClear(ren);
            header(i == 0 ? "1/5 Processor, one core" : "2/5 Processor, all cores", "arithmetic of the kind emulators do");
            bar.x = W / 10; bar.y = H / 2; bar.h = H / 20; bar.w = (int)(W * 0.8 * t / 6.0);
            SDL_SetRenderDrawColor(ren, 90, 200, 255, 255);
            SDL_RenderFillRect(ren, &bar);
            text(W / 10, H / 2 - 40 * scale, scale, 230, 230, 230, "%d thread%s working...", threads, threads == 1 ? "" : "s");
            finish_frame();
        }
        if (i == 0) cpu1 = work_end(); else cpun = work_end();
    }
    say("processor, one thread: %.0f units a second (%.0f%% of the reference TV)", cpu1, cpu1 * 100.0 / REF_CPU1);
    say("processor, %d threads: %.0f units a second (%.0f%% of the reference TV)", cores, cpun, cpun * 100.0 / REF_CPUN);

    /* 3: GPU fill rate: see-through full-screen layers, as many as the GPU can paint in a second */
    SDL_RenderSetVSync(ren, 0);
    for (i = 0; i < 3 && !quit_asked && gpu_ok; i++) {
        int layers = 6 << i, k;
        double rate;
        frames = 0;
        t0 = now();
        while ((t = now() - t0) < 2.5 && !quit_asked) {
            events();
            SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
            SDL_RenderClear(ren);
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            for (k = 0; k < layers; k++) {
                double a = t * 1.3 + k * 0.7;
                SDL_SetRenderDrawColor(ren, (Uint8)(128 + 127 * sin(a)), (Uint8)(128 + 127 * sin(a * 1.3 + 2)), (Uint8)(128 + 127 * sin(a * 0.7 + 4)), 28);
                SDL_RenderFillRect(ren, NULL);
            }
            header("3/5 GPU fill rate", "painting the whole screen over and over");
            text(W / 10, H / 2, scale, 255, 255, 255, "%d see-through layers a frame", layers);
            finish_frame();
            frames++;
        }
        rate = (double)frames / t * layers * W * H / 1e6;
        say("GPU fill, %d layers: %.1f frames a second, %.0f million pixels a second", layers, frames / t, rate);
        if (rate > fill) fill = rate;
    }

    /* 4: sprites: more and more until 60 frames a second can no longer be held */
    sp = malloc(sizeof(*sp) * MAX_SPRITES);
    if (sp && !quit_asked && gpu_ok) {
        int count = H >= 2000 ? 200 : 1000, size = H / 22, failed = 0;
        for (i = 0; i < MAX_SPRITES; i++) {
            sp[i].x = (float)(rand() % (W - size)); sp[i].y = (float)(rand() % (H - size));
            sp[i].vx = (float)(rand() % 600 - 300) * H / 1080.0f; sp[i].vy = (float)(rand() % 600 - 300) * H / 1080.0f;
            sp[i].r = (Uint8)(100 + rand() % 156); sp[i].g = (Uint8)(100 + rand() % 156); sp[i].b = (Uint8)(100 + rand() % 156);
        }
        while (!quit_asked && failed < 2 && count <= MAX_SPRITES) {
            double last = now(), dt, fps;
            frames = 0;
            t0 = last;
            while ((t = now() - t0) < 1.0 && !quit_asked) {
                double n = now();
                dt = n - last; last = n;
                events();
                SDL_SetRenderDrawColor(ren, 8, 10, 26, 255);
                SDL_RenderClear(ren);
                for (i = 0; i < count; i++) {
                    SDL_Rect d;
                    sp[i].x += sp[i].vx * (float)dt; sp[i].y += sp[i].vy * (float)dt;
                    if (sp[i].x < 0) { sp[i].x = 0; sp[i].vx = -sp[i].vx; }
                    if (sp[i].x > W - size) { sp[i].x = (float)(W - size); sp[i].vx = -sp[i].vx; }
                    if (sp[i].y < 0) { sp[i].y = 0; sp[i].vy = -sp[i].vy; }
                    if (sp[i].y > H - size) { sp[i].y = (float)(H - size); sp[i].vy = -sp[i].vy; }
                    d.x = (int)sp[i].x; d.y = (int)sp[i].y; d.w = d.h = size;
                    SDL_SetTextureColorMod(ball, sp[i].r, sp[i].g, sp[i].b);
                    SDL_RenderCopy(ren, ball, NULL, &d);
                }
                header("4/5 Sprites", "adding more until 60 frames a second is lost");
                {                                     /* a dark strip, so the count can be read through the sprites */
                    SDL_Rect strip = { 0, H - 70 * scale, W, 44 * scale };
                    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
                    SDL_SetRenderDrawColor(ren, 0, 0, 0, 170);
                    SDL_RenderFillRect(ren, &strip);
                }
                text(W / 10, H - 60 * scale, scale, 255, 255, 255, "%d sprites, best so far at 60: %d", count, sprites_held);
                finish_frame();
                frames++;
            }
            fps = frames / t;
            say("sprites: %d at %.1f frames a second", count, fps);
            if (fps >= 59.0) { sprites_held = count; held = fps; failed = 0; count += count / 4; }
            else { failed++; if (failed < 2) count -= count / 10; }
        }
    }
    say("sprites held at 60 frames a second: %d (%.0f%% of the reference TV)", sprites_held, sprites_held * 100.0 / ref_sprites);
    (void)held;

    /* 5: steady 60: the driver's own frame pacing */
    if (!quit_asked) {
        double last, longest = 0;
        SDL_RenderSetVSync(ren, 1);
        frames = 0;
        t0 = last = now();
        while ((t = now() - t0) < 6.0 && !quit_asked) {
            SDL_Rect bar;
            double n = now();
            if (frames > 2 && n - last > longest) longest = n - last;
            last = n;
            events();
            SDL_SetRenderDrawColor(ren, 10, 14, 34, 255);
            SDL_RenderClear(ren);
            header("5/5 Steady 60", "the bar should cross evenly once a second");
            bar.w = W / 60; bar.h = H / 5; bar.y = H / 2 - H / 10; bar.x = (int)((t - floor(t)) * (W - bar.w));
            SDL_SetRenderDrawColor(ren, 240, 240, 240, 255);
            SDL_RenderFillRect(ren, &bar);
            shot_check();
            SDL_RenderPresent(ren);
            frames++;
        }
        pace_fps = frames / t; pace_gap = longest * 1000.0;
        say("steady 60: %.1f frames a second, longest wait between frames %.0f ms", pace_fps, pace_gap);
    }

    /* results, with what they probably mean for each system */
    {
        double c1 = cpu1 / REF_CPU1, cn = cpun / REF_CPUN, g = fill / REF_FILL, s = sprites_held / ref_sprites;
        double gpu = g < s ? g : s;
        struct { const char *name; double need_cpu, need_all, need_gpu; } sys[] = {
            { "NES, Super Nintendo", 0.30, 0.0, 0.10 },
            { "PlayStation", 0.50, 0.0, 0.25 },
            { "Doom (PrBoom, 1600x1000)", 0.75, 0.70, 0.25 },
            { "GZDoom (1080 layer)", 0.75, 0.0, 0.60 },
            { "Dreamcast and Naomi", 0.90, 0.80, 0.70 },
        };
        int n = (int)(sizeof(sys) / sizeof(sys[0])), line = 0, lh = 30 * scale, y;
        char verdict[5][24];
        for (i = 0; i < n; i++) {
            double m = c1 / sys[i].need_cpu;
            if (sys[i].need_all > 0 && cn / sys[i].need_all < m) m = cn / sys[i].need_all;
            if (gpu / sys[i].need_gpu < m) m = gpu / sys[i].need_gpu;
            strcpy(verdict[i], !gpu_ok ? (i < 3 ? "no GPU needed, untested" : "needs the GPU") : m >= 1.0 ? "should be fine" : m >= 0.8 ? "borderline" : "probably too slow");
            say("estimate: %s: %s", sys[i].name, verdict[i]);
        }
        say("These estimates come from one TV's results and are a guide only.");
        SDL_RenderSetVSync(ren, 1);
        t0 = now();
        while (now() - t0 < 20.0 && !quit_asked) {
            events();
            SDL_SetRenderDrawColor(ren, 10, 14, 34, 255);
            SDL_RenderClear(ren);
            header("Results", "next to the reference TV (Hisense 100U7 = 100%)");
            line = 0;
            y = 62 * scale;
#define ROW(...) (text(W / 12, y, scale, 230, 230, 230, __VA_ARGS__), y += lh)
            ROW("Picture     %dx%d, %s", W, H, gpu_ok ? gpu_name : "drawn without the GPU");
            ROW("Sound       %s", sound_ok ? "opens" : "DOES NOT OPEN");
            ROW("Controller  %s", pad_name);
            ROW("Processor   one core %3.0f%%    all %d cores %3.0f%%", c1 * 100, cores, cn * 100);
            if (gpu_ok) ROW("GPU         fill %3.0f%% (%.0f Mpixels/s)    sprites %3.0f%% (%d)", g * 100, fill, s * 100, sprites_held); else ROW("GPU         not usable: GPU tests skipped, scores read low");
            ROW("Steady 60   %.1f frames a second, longest wait %.0f ms", pace_fps, pace_gap);
            y += lh / 2;
            for (i = 0; i < n; i++) {
                int good = verdict[i][0] == 's', mid = verdict[i][0] == 'b' || (verdict[i][0] == 'n' && verdict[i][1] == 'o');
                text(W / 12, y, scale, 230, 230, 230, "%-26s", sys[i].name);
                text(W / 12 + 27 * FONT_W * scale, y, scale, good ? 110 : mid ? 240 : 255, good ? 230 : mid ? 200 : 110, good ? 130 : 90, "%s", verdict[i]);
                y += lh;
            }
            y += lh / 2;
            if (!gpu_ok) { text(W / 12, y, scale, 240, 200, 90, "Without the GPU these would draw with the processor: slower."); y += lh; }
            text(W / 12, y, scale, 150, 150, 150, "A guide only: worked out from one TV. Saved in tvbench-report.txt."); y += lh;
            text(W / 12, y, scale, 150, 150, 150, "Back on the remote closes this (or wait %d s).", (int)(20.0 - (now() - t0)) + 1);
            shot_check();
            SDL_RenderPresent(ren);
        }
    }
    say(quit_asked ? "ended early" : "finished");
    if (dev) SDL_CloseAudioDevice(dev);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    if (out) fclose(out);
    return 0;
}
