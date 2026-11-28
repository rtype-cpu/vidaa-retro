/* Dreamcast speed test for the TV. Nothing is shown on screen and no sound is played.
 *
 * Loads the Flycast emulator (flycast_libretro.so, beside this program), gives it an off-screen GPU
 * context, runs a game as fast as it will go and reports how fast that is compared with a real
 * console (from the amount of sound the game produced against the time taken), and saves pictures
 * of what the game drew so it can be checked on the PC.
 *
 * usage: dctest <folder> <game file> [seconds] [resolution] [threaded] [sorting]
 *   <folder>      holds system/dc/dc_boot.bin, and gets save/ and shot-*.ppm
 *   resolution    for example 640x480 (default), 1280x960
 *   threaded      1 (default) or 0: whether the emulator draws on a second thread
 *   sorting       0 per-strip, 1 per-triangle (default)
 */
#include <dlfcn.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "libretro.h"

typedef void *EGLDisplay, *EGLConfig, *EGLSurface, *EGLContext;
static void *mali, *core;
#define FN(ret, name, args) static ret (*name) args
FN(EGLDisplay, eglGetDisplay, (void *));
FN(unsigned, eglInitialize, (EGLDisplay, int *, int *));
FN(unsigned, eglBindAPI, (unsigned));
FN(unsigned, eglChooseConfig, (EGLDisplay, const int *, EGLConfig *, int, int *));
FN(EGLSurface, eglCreatePbufferSurface, (EGLDisplay, EGLConfig, const int *));
FN(EGLContext, eglCreateContext, (EGLDisplay, EGLConfig, EGLContext, const int *));
FN(unsigned, eglMakeCurrent, (EGLDisplay, EGLSurface, EGLSurface, EGLContext));
FN(int, eglGetError, (void));
FN(void *, eglGetProcAddress, (const char *));
FN(const unsigned char *, glGetString, (unsigned));
FN(unsigned, glGetError, (void));
FN(void, glFinish, (void));
FN(void, glGenTextures, (int, unsigned *));
FN(void, glBindTexture, (unsigned, unsigned));
FN(void, glTexParameteri, (unsigned, unsigned, int));
FN(void, glTexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *));
FN(void, glGenFramebuffers, (int, unsigned *));
FN(void, glBindFramebuffer, (unsigned, unsigned));
FN(void, glFramebufferTexture2D, (unsigned, unsigned, unsigned, unsigned, int));
FN(void, glGenRenderbuffers, (int, unsigned *));
FN(void, glBindRenderbuffer, (unsigned, unsigned));
FN(void, glRenderbufferStorage, (unsigned, unsigned, int, int));
FN(void, glFramebufferRenderbuffer, (unsigned, unsigned, unsigned, unsigned));
FN(unsigned, glCheckFramebufferStatus, (unsigned));
FN(void, glReadPixels, (int, int, int, int, unsigned, unsigned, void *));
FN(void, glPixelStorei, (unsigned, int));

FN(void, c_set_environment, (retro_environment_t));
FN(void, c_set_video_refresh, (retro_video_refresh_t));
FN(void, c_set_audio_sample, (retro_audio_sample_t));
FN(void, c_set_audio_sample_batch, (retro_audio_sample_batch_t));
FN(void, c_set_input_poll, (retro_input_poll_t));
FN(void, c_set_input_state, (retro_input_state_t));
FN(void, c_init, (void));
FN(void, c_deinit, (void));
FN(bool, c_load_game, (const struct retro_game_info *));
FN(void, c_unload_game, (void));
FN(void, c_run, (void));
FN(void, c_get_system_av_info, (struct retro_system_av_info *));
FN(void, c_set_controller_port_device, (unsigned, unsigned));

static int missing;
static void *sym(void *lib, const char *name)
{
   void *p = dlsym(lib, name);
   if (!p) { printf("missing function: %s\n", name); missing++; }
   return p;
}
#define GL(name) name = sym(mali, #name)
#define CORE(name) c_##name = sym(core, "retro_" #name)

static double now(void)
{
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return t.tv_sec + t.tv_nsec / 1e9;
}

static char folder[400], system_dir[512], save_dir[512];
static const char *resolution = "640x480", *threaded = "enabled", *sorting = "per-triangle (normal)";
static struct retro_hw_render_callback hw;
static int hw_set;
static unsigned fbo, fbo_w = 640, fbo_h = 480;
static unsigned long long samples;
static unsigned frames_new, frames_dupe, last_w, last_h;
static uint32_t pad;
static volatile sig_atomic_t stop_asked;
static void on_stop(int s) { (void)s; stop_asked = 1; }

static void on_log(enum retro_log_level level, const char *format, ...)
{
   va_list args;
   if (level < RETRO_LOG_INFO)
      return;
   va_start(args, format);
   vfprintf(stdout, format, args);
   va_end(args);
}

static uintptr_t on_framebuffer(void) { return fbo; }
static retro_proc_address_t on_proc(const char *name)
{
   void *p = dlsym(mali, name);
   if (!p && eglGetProcAddress) p = eglGetProcAddress(name);
   return (retro_proc_address_t)p;
}

static unsigned asked[80], asked_n;
static bool on_environment(unsigned cmd, void *data)
{
   switch (cmd)
   {
      case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
      case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
         return true;
      case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
         *(const char **)data = system_dir;
         return true;
      case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
         *(const char **)data = save_dir;
         return true;
      case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
         ((struct retro_log_callback *)data)->log = on_log;
         return true;
      case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER:
         *(unsigned *)data = RETRO_HW_CONTEXT_OPENGLES3;
         return true;
      case RETRO_ENVIRONMENT_SET_HW_RENDER:
      {
         struct retro_hw_render_callback *cb = data;
         printf("emulator asks for GPU context type %d, version %u.%u, depth %d, stencil %d, bottom-left %d\n",
                (int)cb->context_type, cb->version_major, cb->version_minor, cb->depth, cb->stencil, cb->bottom_left_origin);
         cb->get_current_framebuffer = on_framebuffer;
         cb->get_proc_address = on_proc;
         hw = *cb;
         hw_set = 1;
         return true;
      }
      case RETRO_ENVIRONMENT_GET_VARIABLE:
      {
         struct retro_variable *v = data;
         static const struct { const char *key, **value; } set[] = {
            { "reicast_internal_resolution", &resolution }, { "reicast_threaded_rendering", &threaded },
            { "reicast_alpha_sorting", &sorting } };
         static const char *off = "disabled";
         unsigned i;
         if (!v || !v->key) return false;
         for (i = 0; i < sizeof(set) / sizeof(set[0]); i++)
            if (!strcmp(v->key, set[i].key)) { v->value = *set[i].value; return true; }
         if (!strcmp(v->key, "reicast_auto_skip_frame") || !strcmp(v->key, "reicast_emulate_bba") ||
             !strcmp(v->key, "reicast_upnp") || !strcmp(v->key, "reicast_dcnet"))
         { v->value = off; return true; }
         return false;
      }
      case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
         *(bool *)data = false;
         return true;
      case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
      case RETRO_ENVIRONMENT_SET_GEOMETRY:
      {
         const struct retro_game_geometry *g = data;        /* both structures start with the geometry */
         printf("emulator sets picture %ux%u (max %ux%u)\n", g->base_width, g->base_height, g->max_width, g->max_height);
         return true;
      }
      default:
      {
         unsigned i;
         for (i = 0; i < asked_n; i++) if (asked[i] == cmd) return false;
         if (asked_n < 80) asked[asked_n++] = cmd;
         return false;
      }
   }
}

static void shot(int number)
{
   static uint8_t rgba[1920 * 1440 * 4];
   char path[600];
   FILE *f;
   unsigned x, y, w = last_w ? last_w : fbo_w, h = last_h ? last_h : fbo_h;
   if (w > fbo_w) w = fbo_w;
   if (h > fbo_h) h = fbo_h;
   if (w * h > 1920 * 1440) return;
   glBindFramebuffer(0x8D40, fbo);
   glPixelStorei(0x0D05, 1);
   glReadPixels(0, 0, (int)w, (int)h, 0x1908, 0x1401, rgba);
   snprintf(path, sizeof(path), "%s/shot-%d.ppm", folder, number);
   f = fopen(path, "wb");
   if (!f) return;
   fprintf(f, "P6\n%u %u\n255\n", w, h);
   for (y = 0; y < h; y++)
   {
      unsigned row = hw.bottom_left_origin ? h - 1 - y : y;
      for (x = 0; x < w; x++)
         fwrite(rgba + (row * w + x) * 4, 1, 3, f);
   }
   fclose(f);
   printf("picture saved: %s (%ux%u)\n", path, w, h);
}

static void on_video(const void *data, unsigned w, unsigned h, size_t p)
{
   (void)p;
   if (data) { frames_new++; last_w = w; last_h = h; }
   else frames_dupe++;
}
static void on_sample(int16_t l, int16_t r) { (void)l; (void)r; samples++; }
static size_t on_audio(const int16_t *data, size_t n) { (void)data; samples += n; return n; }
static void on_poll(void) {}
static int16_t on_input(unsigned port, unsigned device, unsigned index, unsigned id)
{
   (void)index;
   if (port != 0 || device != RETRO_DEVICE_JOYPAD)
      return 0;
   if (id == RETRO_DEVICE_ID_JOYPAD_MASK)
      return (int16_t)pad;
   return (pad >> id) & 1;
}

/* The emulator's generated code does not give back every register a function must keep (seen as a
 * corrupted clock in this test when the emulator runs on this thread). Save and restore them. */
static __attribute__((noinline)) void run_frame(void)
{
   c_run();
   __asm__ volatile("" ::: "r4", "r5", "r6", "r7", "r8", "r9", "r10",
                    "d8", "d9", "d10", "d11", "d12", "d13", "d14", "d15", "memory");
}

int main(int argc, char **argv)
{
   static const int want[] = { 0x3033, 0x0001, 0x3040, 0x0040, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3038 };
   static const int size[] = { 0x3057, 16, 0x3056, 16, 0x3038 };
   static const int v3[] = { 0x3098, 3, 0x3038 };
   struct retro_game_info game = { 0 };
   struct retro_system_av_info av = { 0 };
   EGLDisplay display;
   EGLConfig config;
   EGLSurface surface;
   EGLContext context;
   unsigned tex, depth;
   int count = 0, seconds = 60, next_shot = 0, shots = 0, i;
   double start, last_report, rate, due;
   int paced = 0, quiet_until = 0;
   unsigned long long samples_at = 0;
   unsigned frames_at = 0, run_calls = 0, calls_at = 0;
   char path[600];

   setvbuf(stdout, NULL, _IOLBF, 0);
   if (argc < 3) { printf("usage: dctest <folder> <game file> [seconds] [resolution] [threaded 1/0] [sorting 0/1]\n"); return 2; }
   snprintf(folder, sizeof(folder), "%s", argv[1]);
   snprintf(system_dir, sizeof(system_dir), "%s/system", folder);
   snprintf(save_dir, sizeof(save_dir), "%s/save", folder);
   mkdir(save_dir, 0755);
   if (argc > 3) seconds = atoi(argv[3]);
   if (argc > 4) resolution = argv[4];
   if (argc > 5 && atoi(argv[5]) == 0) threaded = "disabled";
   if (argc > 6 && atoi(argv[6]) == 0) sorting = "per-strip (fast, least accurate)";
   if (argc > 7) paced = atoi(argv[7]);
   if (argc > 8) quiet_until = atoi(argv[8]);       /* no buttons before this many seconds */
   sscanf(resolution, "%ux%u", &fbo_w, &fbo_h);
   signal(SIGINT, on_stop);
   signal(SIGTERM, on_stop);

   mali = dlopen("libmali.so", RTLD_NOW | RTLD_GLOBAL);
   if (!mali) { printf("cannot load the GPU library: %s\n", dlerror()); return 1; }
   GL(eglGetDisplay); GL(eglInitialize); GL(eglBindAPI); GL(eglChooseConfig); GL(eglCreatePbufferSurface);
   GL(eglCreateContext); GL(eglMakeCurrent); GL(eglGetError); GL(eglGetProcAddress); GL(glGetString); GL(glGetError);
   GL(glFinish); GL(glGenTextures); GL(glBindTexture); GL(glTexParameteri); GL(glTexImage2D); GL(glGenFramebuffers);
   GL(glBindFramebuffer); GL(glFramebufferTexture2D); GL(glGenRenderbuffers); GL(glBindRenderbuffer);
   GL(glRenderbufferStorage); GL(glFramebufferRenderbuffer); GL(glCheckFramebufferStatus); GL(glReadPixels);
   GL(glPixelStorei);
   snprintf(path, sizeof(path), "%s/flycast_libretro.so", folder);
   core = dlopen(path, RTLD_NOW);
   if (!core) { printf("cannot load the emulator: %s\n", dlerror()); return 1; }
   CORE(set_environment); CORE(set_video_refresh); CORE(set_audio_sample); CORE(set_audio_sample_batch);
   CORE(set_input_poll); CORE(set_input_state); CORE(init); CORE(deinit); CORE(load_game); CORE(unload_game);
   CORE(run); CORE(get_system_av_info); CORE(set_controller_port_device);
   if (missing) return 1;

   display = eglGetDisplay(NULL);
   if (!display || !eglInitialize(display, NULL, NULL)) { printf("no display\n"); return 1; }
   eglBindAPI(0x30A0);
   if (!eglChooseConfig(display, want, &config, 1, &count) || count < 1) { printf("no GPU config\n"); return 1; }
   surface = eglCreatePbufferSurface(display, config, size);
   context = eglCreateContext(display, config, NULL, v3);
   if (!surface || !context || !eglMakeCurrent(display, surface, surface, context)) { printf("no GPU context (0x%x)\n", eglGetError()); return 1; }
   printf("GPU: %s, %s\n", glGetString(0x1F01), glGetString(0x1F02));

   c_set_environment(on_environment);
   c_set_video_refresh(on_video);
   c_set_audio_sample(on_sample);
   c_set_audio_sample_batch(on_audio);
   c_set_input_poll(on_poll);
   c_set_input_state(on_input);
   c_init();
   game.path = argv[2];
   printf("loading %s (resolution %s, threaded drawing %s, sorting %s)\n", argv[2], resolution, threaded, sorting);
   if (!c_load_game(&game)) { printf("the emulator refused the game\n"); return 1; }
   c_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
   if (!hw_set) { printf("the emulator did not ask for a GPU context\n"); return 1; }
   c_get_system_av_info(&av);
   rate = av.timing.sample_rate > 0 ? av.timing.sample_rate : 44100;
   printf("emulator reports %ux%u (max %ux%u), %.2f frames a second, sound %.0f Hz\n", av.geometry.base_width,
          av.geometry.base_height, av.geometry.max_width, av.geometry.max_height, av.timing.fps, rate);
   if (av.geometry.max_width > fbo_w) fbo_w = av.geometry.max_width;
   if (av.geometry.max_height > fbo_h) fbo_h = av.geometry.max_height;

   glGenFramebuffers(1, &fbo);
   glBindFramebuffer(0x8D40, fbo);
   glGenTextures(1, &tex);
   glBindTexture(0x0DE1, tex);
   glTexImage2D(0x0DE1, 0, 0x1908, (int)fbo_w, (int)fbo_h, 0, 0x1908, 0x1401, NULL);
   glTexParameteri(0x0DE1, 0x2801, 0x2601);
   glTexParameteri(0x0DE1, 0x2800, 0x2601);
   glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, tex, 0);
   if (hw.depth)
   {
      glGenRenderbuffers(1, &depth);
      glBindRenderbuffer(0x8D41, depth);
      glRenderbufferStorage(0x8D41, hw.stencil ? 0x88F0 /* DEPTH24_STENCIL8 */ : 0x81A6, (int)fbo_w, (int)fbo_h);
      glFramebufferRenderbuffer(0x8D40, 0x8D00, 0x8D41, depth);
      if (hw.stencil) glFramebufferRenderbuffer(0x8D40, 0x8D20, 0x8D41, depth);
   }
   printf("frame buffer %ux%u: %s\n", fbo_w, fbo_h, glCheckFramebufferStatus(0x8D40) == 0x8CD5 ? "complete" : "NOT complete");
   glBindTexture(0x0DE1, 0);
   if (hw.context_reset) hw.context_reset();

   start = last_report = due = now();
   while (!stop_asked && now() - start < seconds)
   {
      double t = now();
      int second = (int)(t - start);
      /* press Start and A in turn, a quarter second each, once a second: enough to get from the
       * title screen through the menus into a fight */
      double phase = (t - start) - second;
      pad = 0;
      if (phase < 0.25 && second >= quiet_until)
         pad = 1u << (second % 3 == 0 ? RETRO_DEVICE_ID_JOYPAD_SELECT          /* arcade games: a coin */
                      : second % 3 == 1 ? RETRO_DEVICE_ID_JOYPAD_START : RETRO_DEVICE_ID_JOYPAD_B);
      run_frame();
      run_calls++;
      if (paced)
      {
         /* call the emulator 60 times a second, as the real program will */
         struct timespec nap;
         double left;
         due += 1.0 / 60;
         left = due - now();
         if (left > 0) { nap.tv_sec = 0; nap.tv_nsec = (long)(left * 1e9); nanosleep(&nap, NULL); }
         else if (left < -0.25) due = now();
      }
      if (t - last_report >= 5)
      {
         double span = t - last_report;
         glFinish();
         printf("t=%3.0fs  speed %5.1f%%  new pictures %5.1f/s  run calls %5.1f/s  (%ux%u)\n", t - start,
                (double)(samples - samples_at) / rate / span * 100, (frames_new - frames_at) / span,
                (run_calls - calls_at) / span, last_w, last_h);
         samples_at = samples; frames_at = frames_new; calls_at = run_calls;
         last_report = now();
      }
      if (second >= next_shot && shots < 12)
      {
         glFinish();
         shot(shots++);
         next_shot = second + (seconds > 12 ? seconds / 11 : 1);
      }
   }
   printf("total: %.1f s, sound for %.1f s of game time, %u new pictures, %u repeats\n", now() - start,
          (double)samples / rate, frames_new, frames_dupe);
   printf("requests the emulator made that this test does not answer:");
   for (i = 0; i < (int)asked_n; i++) printf(" %u", asked[i]);
   printf("\nGL error at end: 0x%x\n", glGetError());
   if (hw.context_destroy) hw.context_destroy();
   c_unload_game();
   c_deinit();
   printf("done\n");
   return 0;
}
