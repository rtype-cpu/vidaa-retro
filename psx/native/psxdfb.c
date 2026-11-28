/* PlayStation on the TV: the PCSX-ReARMed libretro core with picture (DirectFB), sound (ALSA) and
 * controls (Linux input devices).
 *
 * usage: psxdfb <folder> <seconds to play> <dry|play>
 *   dry    check sound and input devices (nothing grabbed, only silence played), present a few
 *          invisible frames, then leave
 *   play   run the start-up unseen, then show the game from its title screen
 * The folder holds game.chd and system/scph1001.bin. Back or Home on the remote leaves at once;
 * so does Mode and Start held together on the M30 pad.
 *
 * Notes for this TV (see dfbtest.c): the maker's DirectFB differs from the public headers (patched
 * copies in TV/dfb/gen), app windows are shown on layer 1 only, and presenting a window needs bit
 * 0x20000 set in its surface record. Only functions whose position was verified are called.
 */
#include <dlfcn.h>
#include <pthread.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <directfb.h>
#include <libretro.h>

/* The window covers the whole screen and its surface has one pixel per screen pixel, so the TV does
 * no stretching of its own. The game is drawn in the middle with every game line repeated a whole
 * number of times (4 for the usual 240 lines: 960 of the 1080), 4:3 wide; the rest is black. */
#define MAX_W 3840
static int screen_w = 1920, screen_h = 1080;   /* 3840x2160 in 4K mode */
#define SURFACE_W screen_w
#define SURFACE_H screen_h
#define PLAY_FROM 1400          /* frames run unseen at full speed first: the console's start-up and the maker's logo */

#define BIT(id) (1u << RETRO_DEVICE_ID_JOYPAD_##id)

#define CHECK(call)                                                          \
   do {                                                                      \
      DFBResult r_ = (call);                                                 \
      if (r_ != DFB_OK) { printf("%s -> %d, stopping\n", #call, (int)r_); goto done; } \
   } while (0)

static char system_dir[512], save_dir[512], game_path[512];
static const uint16_t *picture;
static unsigned width, height, pitch;
static uint32_t pad;
static volatile sig_atomic_t stop_asked;

static void on_stop(int sig) { (void)sig; stop_asked = 1; }

static double now(void)
{
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return t.tv_sec + t.tv_nsec / 1e9;
}

/* ---------- sound: the TV's shared ALSA mixer (see /etc/asound.conf). The library is loaded at run
 * time; these few functions and numbers are ALSA's stable public interface. ---------- */
static struct {
   void *pcm;
   int (*open)(void **, const char *, int, int);
   int (*set_params)(void *, int, int, unsigned, unsigned, int, unsigned);
   long (*writei)(void *, const void *, unsigned long);
   int (*recover)(void *, int, int);
   int (*delay)(void *, long *);
   int (*drop)(void *);
   int (*close)(void *);
   const char *(*error)(int);
   unsigned long frames, gaps, failures;
   int on;
} snd;

static int sound_open(void)
{
   static const char *names[] = { "tvavs", "plug:sharespeakout" };
   void *lib = dlopen("libasound.so.2", RTLD_NOW);
   unsigned i;
   int r = -1;
   if (!lib) { printf("sound: no library: %s\n", dlerror()); return 0; }
   *(void **)&snd.open = dlsym(lib, "snd_pcm_open");
   *(void **)&snd.set_params = dlsym(lib, "snd_pcm_set_params");
   *(void **)&snd.writei = dlsym(lib, "snd_pcm_writei");
   *(void **)&snd.recover = dlsym(lib, "snd_pcm_recover");
   *(void **)&snd.delay = dlsym(lib, "snd_pcm_delay");
   *(void **)&snd.drop = dlsym(lib, "snd_pcm_drop");
   *(void **)&snd.close = dlsym(lib, "snd_pcm_close");
   *(void **)&snd.error = dlsym(lib, "snd_strerror");
   if (!snd.open || !snd.set_params || !snd.writei || !snd.recover || !snd.close || !snd.error)
      return 0;
   for (i = 0; i < 2; i++)
   {
      void *pcm = NULL;
      r = snd.open(&pcm, names[i], 0 /* playback */, 0 /* blocking */);
      if (r < 0) { printf("sound: open %s: %s\n", names[i], snd.error(r)); continue; }
      /* signed 16 bit, interleaved, stereo, 44.1 kHz (resampled by ALSA), about 70 ms of buffer */
      r = snd.set_params(pcm, 2, 3, 2, 44100, 1, 70000);
      if (r < 0) { printf("sound: set up %s: %s\n", names[i], snd.error(r)); snd.close(pcm); continue; }
      snd.pcm = pcm;
      printf("sound: using %s\n", names[i]);
      return 1;
   }
   return 0;
}

static void sound_write(const int16_t *data, size_t frames)
{
   while (snd.on && frames)
   {
      long n = snd.writei(snd.pcm, data, frames);
      if (n < 0)
      {
         snd.gaps++;
         if (snd.recover(snd.pcm, (int)n, 1) < 0 && ++snd.failures > 20) { snd.on = 0; printf("sound: gave up\n"); }
         continue;
      }
      data += n * 2;
      frames -= (size_t)n;
      snd.frames += (unsigned long)n;
   }
}

/* ---------- controls ---------- */
#define MAX_INPUTS 8
static struct { int fd, number, gamepad, grabbed; int mid_x, mid_y, half_x, half_y; } in[MAX_INPUTS];
static int inputs;
static struct { int skip; ino_t ino; time_t made; } seen[32];
static uint32_t remote_held, pad_held, stick;
static int leave_asked, auto_attack, mode_down, start_down, y_swallowed;
static int scanlines, scanlines_changed;
static int gpu_wanted, uhd_wanted, uhd;
static void settings_save(void);
static double ok_down_at, ok_up_at = -10, dir_up_at[2] = { -10, -10 }, latch_until;
static uint32_t latch;
static unsigned keys_logged;

static int has_bit(const unsigned long *bits, int n) { return (bits[n / (8 * sizeof(long))] >> (n % (8 * sizeof(long)))) & 1; }

/* Opens the Bluetooth remote and any gamepad. The infrared receiver and the TV's own buttons are
 * deliberately left alone, so they keep working. "grab" stops the TV menus seeing the same presses.
 * Called again while playing: a sleeping Bluetooth remote or pad only appears once it wakes. */
static void controls_open(int grab, int say_skipped)
{
   int n, i;
   for (n = 0; n < 32 && inputs < MAX_INPUTS; n++)
   {
      char path[32], name[128] = "";
      unsigned long keys[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))];
      int fd, gamepad, remote;
      for (i = 0; i < inputs && in[i].number != n; i++)
         ;
      if (i < inputs)
         continue;                                   /* already open */
      snprintf(path, sizeof(path), "/dev/input/event%d", n);
      {
         struct stat st;
         if (stat(path, &st) != 0)
            continue;
         if (seen[n].skip && seen[n].ino == st.st_ino && seen[n].made == st.st_ctime)
            continue;                                /* same device as before: leave it closed */
         seen[n].skip = 0;
         seen[n].ino = st.st_ino;
         seen[n].made = st.st_ctime;
      }
      fd = open(path, O_RDONLY | O_NONBLOCK);
      if (fd < 0)
         continue;
      memset(keys, 0, sizeof(keys));
      ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
      ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys);
      remote = strstr(name, "Hisense") != NULL;
      /* The TV's infrared and voice devices claim every key, so a gamepad must also have a stick or
       * direction pad, and must not be one of the TV's own devices. */
      {
         unsigned long axes[(ABS_MAX + 8 * sizeof(long)) / (8 * sizeof(long))];
         memset(axes, 0, sizeof(axes));
         ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(axes)), axes);
         gamepad = !remote && (has_bit(keys, BTN_SOUTH) || has_bit(keys, BTN_TRIGGER)) && (has_bit(axes, ABS_X) || has_bit(axes, ABS_HAT0X)) &&
                   !strstr(name, "MTK") && !strstr(name, "VOC") && !strstr(name, "uinput");
      }
      if (!gamepad && !remote) { if (say_skipped) printf("input %d \"%s\": left alone\n", n, name); seen[n].skip = 1; close(fd); continue; }
      memset(&in[inputs], 0, sizeof(in[inputs]));
      in[inputs].number = n;
      in[inputs].fd = fd;
      in[inputs].gamepad = gamepad;
      if (gamepad)
      {
         struct input_absinfo a;
         if (ioctl(fd, EVIOCGABS(ABS_X), &a) == 0) { in[inputs].mid_x = (a.minimum + a.maximum) / 2; in[inputs].half_x = (a.maximum - a.minimum) / 4; }
         if (ioctl(fd, EVIOCGABS(ABS_Y), &a) == 0) { in[inputs].mid_y = (a.minimum + a.maximum) / 2; in[inputs].half_y = (a.maximum - a.minimum) / 4; }
      }
      if (grab)
         in[inputs].grabbed = ioctl(fd, EVIOCGRAB, 1) == 0;
      printf("input %d \"%s\": %s%s\n", n, name, gamepad ? "gamepad" : "remote",
             grab ? (in[inputs].grabbed ? ", taken over" : ", could not take over") : "");
      inputs++;
   }
}

static void controls_close(void)
{
   while (inputs)
   {
      inputs--;
      if (in[inputs].grabbed) ioctl(in[inputs].fd, EVIOCGRAB, 0);
      close(in[inputs].fd);
   }
}

static void pad_set(uint32_t bit, int down) { if (down) pad_held |= bit; else pad_held &= ~bit; }

static void key_event(int code, int value, double t)
{
   uint32_t dir = 0;
   if (value == 2)
      return;                                        /* auto-repeat */
   if (keys_logged < 200) { keys_logged++; printf("key %d %s\n", code, value ? "down" : "up"); }
   switch (code)
   {
      /* leave */
      case KEY_BACK: case KEY_ESC: case KEY_EXIT: case KEY_HOMEPAGE: case KEY_HOME: case BTN_MODE:
         if (value) leave_asked = 1;
         return;
      /* remote arrows */
      case KEY_UP: dir = BIT(UP); break;
      case KEY_DOWN: dir = BIT(DOWN); break;
      case KEY_LEFT: dir = BIT(LEFT); break;
      case KEY_RIGHT: dir = BIT(RIGHT); break;
      /* remote OK: jump / confirm; twice quickly: Start; held 1.5 s then released: auto-attack */
      case KEY_OK: case KEY_ENTER: case KEY_SELECT: case KEY_KPENTER:
         if (value)
         {
            if (t - ok_up_at < 0.3) { remote_held |= BIT(START); }
            else
            {
               if (t - dir_up_at[0] < 0.4) { latch = BIT(LEFT); latch_until = t + 0.7; }
               else if (t - dir_up_at[1] < 0.4) { latch = BIT(RIGHT); latch_until = t + 0.7; }
               if (remote_held & (BIT(LEFT) | BIT(RIGHT))) { latch = remote_held & (BIT(LEFT) | BIT(RIGHT)); latch_until = t + 0.7; }
               remote_held |= BIT(B);
            }
            ok_down_at = t;
         }
         else
         {
            remote_held &= ~(BIT(B) | BIT(START));
            ok_up_at = t;
            if (t - ok_down_at > 1.2) { auto_attack = !auto_attack; printf("auto-attack %s\n", auto_attack ? "on" : "off"); }
         }
         return;
      /* gamepad */
      case BTN_SOUTH: pad_set(BIT(B), value); return;      /* cross */
      case BTN_EAST: pad_set(BIT(A), value); return;       /* circle */
      case BTN_NORTH: pad_set(BIT(Y), value); return;      /* the X position on Xbox-style pads: square */
      case BTN_WEST: pad_set(BIT(X), value); return;       /* triangle */
      case BTN_TL: pad_set(BIT(L), value); return;
      case BTN_TR: pad_set(BIT(R), value); return;
      case BTN_TL2: pad_set(BIT(L2), value); return;
      case BTN_TR2: pad_set(BIT(R2), value); return;
      case BTN_SELECT: pad_set(BIT(SELECT), value); return;
      case BTN_START: pad_set(BIT(START), value); return;
      case BTN_DPAD_UP: pad_set(BIT(UP), value); return;
      case BTN_DPAD_DOWN: pad_set(BIT(DOWN), value); return;
      case BTN_DPAD_LEFT: pad_set(BIT(LEFT), value); return;
      case BTN_DPAD_RIGHT: pad_set(BIT(RIGHT), value); return;
      /* pads that send plain numbered buttons: the 8BitDo M30 2.4G through its Genesis Mini receiver
       * ("6B controller", see TV/CONTROLLERS.md). Mode and Start held together leaves. */
      case 0x122: pad_set(BIT(Y), value); return;          /* A: square */
      case 0x121: pad_set(BIT(B), value); return;          /* B: cross */
      case 0x125: pad_set(BIT(A), value); return;          /* C: circle */
      case 0x120:                                          /* Y: triangle; with Mode held: scanlines on/off */
         if (value && mode_down)
         {
            scanlines = (scanlines + 1) % 3; scanlines_changed = 1; y_swallowed = 1;   /* off, scanlines, CRT */
            settings_save();
            printf("filter: %s\n", scanlines == 2 ? "CRT" : scanlines ? "scanlines" : "off");
            return;
         }
         if (!value && y_swallowed) { y_swallowed = 0; return; }
         pad_set(BIT(X), value); return;
      case 0x123: pad_set(BIT(L2), value); return;         /* X: L2 */
      case 0x124: pad_set(BIT(R2), value); return;         /* Z: R2 */
      case 0x126: pad_set(BIT(L), value); return;          /* left shoulder: L1 */
      case 0x127: pad_set(BIT(R), value); return;          /* right shoulder: R1 */
      case 0x129: pad_set(BIT(START), value); start_down = value; if (mode_down && start_down) leave_asked = 1; return;
      case 0x128: pad_set(BIT(SELECT), value); mode_down = value; if (mode_down && start_down) leave_asked = 1; return;
      default: return;
   }
   if (value) { remote_held |= dir; latch = 0; }
   else
   {
      remote_held &= ~dir;
      if (dir == BIT(LEFT)) dir_up_at[0] = t;
      if (dir == BIT(RIGHT)) dir_up_at[1] = t;
   }
}

/* Reads everything waiting and returns the buttons held right now. */
static uint32_t controls_read(unsigned frame)
{
   struct input_event e;
   double t = now();
   uint32_t buttons;
   int i;
   for (i = 0; i < inputs; i++)
   {
      ssize_t got;
      while ((got = read(in[i].fd, &e, sizeof(e))) == (ssize_t)sizeof(e))
      {
         if (e.type == EV_KEY)
            key_event(e.code, e.value, t);
         else if (e.type == EV_ABS && in[i].gamepad)
         {
            if (e.code == ABS_HAT0X) { pad_set(BIT(LEFT), e.value < 0); pad_set(BIT(RIGHT), e.value > 0); }
            if (e.code == ABS_HAT0Y) { pad_set(BIT(UP), e.value < 0); pad_set(BIT(DOWN), e.value > 0); }
            if (e.code == ABS_X && in[i].half_x)
               stick = (stick & ~(BIT(LEFT) | BIT(RIGHT))) | (e.value < in[i].mid_x - in[i].half_x ? BIT(LEFT) : e.value > in[i].mid_x + in[i].half_x ? BIT(RIGHT) : 0);
            if (e.code == ABS_Y && in[i].half_y)
               stick = (stick & ~(BIT(UP) | BIT(DOWN))) | (e.value < in[i].mid_y - in[i].half_y ? BIT(UP) : e.value > in[i].mid_y + in[i].half_y ? BIT(DOWN) : 0);
         }
      }
      if (got < 0 && errno != EAGAIN && errno != EINTR)
      {
         printf("input %d went away\n", in[i].number);
         close(in[i].fd);
         in[i--] = in[--inputs];
         remote_held = pad_held = stick = 0;         /* nothing can stay stuck down */
         mode_down = start_down = 0;
      }
   }
   buttons = remote_held | pad_held | stick;
   if (latch)
   {
      if (t < latch_until || (remote_held & BIT(B))) buttons |= latch;
      else latch = 0;
   }
   if (auto_attack && frame % 16 < 3)
      buttons |= BIT(Y);
   return buttons;
}

/* ---------- the emulator's callbacks ---------- */
static void on_log(enum retro_log_level level, const char *format, ...)
{
   va_list args;
   if (level < RETRO_LOG_WARN)
      return;
   va_start(args, format);
   vfprintf(stdout, format, args);
   va_end(args);
}

static bool on_environment(unsigned cmd, void *data)
{
   switch (cmd)
   {
      case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
         return *(const enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_RGB565;
      case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
         return true;
      case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
         *(const char **)data = system_dir;
         return true;
      case RETRO_ENVIRONMENT_GET_VARIABLE:
      {
         /* Memory card 1 is a file in the save folder named after the game's code (for example
          * SLUS-00067_1.mcd). The emulator writes it at the moment the game saves, so nothing is lost
          * if the program is cut off later. Every other setting keeps the emulator's default. */
         struct retro_variable *v = (struct retro_variable *)data;
         if (v && v->key && !strcmp(v->key, "pcsx_rearmed_memcard1")) { v->value = "serial"; return true; }
         if (v && v->key && !strcmp(v->key, "pcsx_rearmed_memcard2")) { v->value = "none"; return true; }
         return false;
      }
      case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
         *(const char **)data = save_dir;
         return true;
      case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
         ((struct retro_log_callback *)data)->log = on_log;
         return true;
      default:
         return false;
   }
}

static int show_started;
static void show_offer(void);
static void on_video(const void *data, unsigned w, unsigned h, size_t p)
{
   if (!data)
      return;
   picture = data;
   width = w;
   height = h;
   pitch = (unsigned)p;
   /* Pass the finished picture on at once. The emulator hands over the frame's sound after this, and
    * writing sound waits (that wait is what keeps the game at 60 a second), so offering the picture
    * only when the whole frame returned put it on screen most of a frame later than necessary. */
   if (show_started)
      show_offer();
}
static void on_sample(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t on_audio(const int16_t *data, size_t frames) { sound_write(data, frames); return frames; }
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

/* Some of the emulator's hand-written code does not give back every register a function must keep,
 * which corrupted this program's timing. This wrapper saves and restores them around each frame. */
static __attribute__((noinline)) void run_frame(void)
{
   retro_run();
   __asm__ volatile("" ::: "r4", "r5", "r6", "r7", "r8", "r9", "r10",
                    "d8", "d9", "d10", "d11", "d12", "d13", "d14", "d15", "memory");
}

/* Nothing is pressed for the player any more: the game is shown from its title screen, so a saved
 * game can be loaded. (It used to press through to the first scene of a new game.) */
static uint32_t script(int frame)
{
   (void)frame;
   return 0;
}

/* ---------- picture ---------- */
/* scanlines (declared with the controls): darken the last screen line of every game line */
static char settings_path[512];

static void settings_load(void)
{
   FILE *f = fopen(settings_path, "r");
   char line[64];
   if (!f)
      return;
   while (fgets(line, sizeof(line), f))
   {
      if (!strncmp(line, "scanlines=", 10))
      {
         scanlines = atoi(line + 10);                /* 0 off, 1 scanlines, 2 CRT */
         if (scanlines < 0 || scanlines > 2) scanlines = 1;
      }
      if (!strncmp(line, "gpu=", 4))
         gpu_wanted = atoi(line + 4) != 0;
      if (!strncmp(line, "uhd=", 4))
         uhd_wanted = atoi(line + 4) != 0;
   }
   fclose(f);
}

static void settings_save(void)
{
   FILE *f = fopen(settings_path, "w");
   if (!f)
      return;
   fprintf(f, "scanlines=%d\ngpu=%d\nuhd=%d\n", scanlines, gpu_wanted, uhd_wanted);
   fclose(f);
}

/* Copies the emulator's 16-bit picture into the 32-bit window surface. Each game line becomes a whole
 * number of screen lines, and pixels are repeated across without blending. The TV's pixels are stored
 * with blue in the high byte and red in the low byte. The black surround is written only when the
 * layout changes, a few frames running so every buffer of the window gets it.
 *
 * The usual 240-line picture is shown zoomed: 5 screen lines per game line, so 216 game lines fill
 * the 1080 (see below for which 216). Across, the nearest whole multiple to a 4:3 shape is used.
 * Other heights are shown whole, at the largest whole number of screen lines per game line. */
#define ZOOM_LINES 216                   /* game lines visible when zoomed on a 1080-line screen */
static uint32_t colour[65536], colour_dim[65536];
static const uint16_t *pic;
static unsigned pic_w, pic_h, pic_pitch;

/* The layout in use, and the copying of a band of game lines. Filling the surface is the slow part
 * (it is written at about 1 GB a second), so the lines are shared between this thread and a helper. */
static unsigned map[MAX_W], rows, out_w, out_h, left, top, first, count;

static void copy_rows(uint8_t *to, int to_pitch, unsigned from, unsigned until)
{
   uint32_t line[MAX_W], dim[MAX_W];
   unsigned x, y, r;
   int shade = scanlines && rows >= 2;
   for (y = from; y < until; y++)
   {
      const uint16_t *src = (const uint16_t *)((const uint8_t *)pic + (size_t)(first + y) * pic_pitch);
      uint8_t *out = to + (size_t)(top + y * rows) * to_pitch + left * 4;
      for (x = 0; x < out_w; x++)
         line[x] = colour[src[map[x]]];
      if (shade)
         for (x = 0; x < out_w; x++)
            dim[x] = ((line[x] >> 1) & 0x007f7f7fu) | 0xff000000u;      /* scanline: half brightness */
      for (r = 0; r < rows; r++)
         memcpy(out + (size_t)r * to_pitch, shade && r == rows - 1 ? dim : line, out_w * 4);
   }
}

static pthread_mutex_t help_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t help_wake = PTHREAD_COND_INITIALIZER, help_done = PTHREAD_COND_INITIALIZER;
static pthread_t help_thread;
static struct { uint8_t *to; int to_pitch; unsigned from, until; int pending, quit, started; } help;

static void *help_run(void *arg)
{
   (void)arg;
   pthread_mutex_lock(&help_lock);
   for (;;)
   {
      while (!help.pending && !help.quit)
         pthread_cond_wait(&help_wake, &help_lock);
      if (help.quit)
         break;
      pthread_mutex_unlock(&help_lock);
      copy_rows(help.to, help.to_pitch, help.from, help.until);
      pthread_mutex_lock(&help_lock);
      help.pending = 0;
      pthread_cond_signal(&help_done);
   }
   pthread_mutex_unlock(&help_lock);
   return NULL;
}

static void copy_picture(uint8_t *to, int to_pitch)
{
   const unsigned width = pic_w, height = pic_h, pitch = pic_pitch;
   const uint16_t *picture = pic;
   static unsigned map_width, map_height;
   static int clear_frames, zoomed, zoom_now = -1, crt_layout;
   unsigned x, y;

   /* A 240-line picture is always shown zoomed: the middle 216 of its lines fill the screen, and 12
    * lines are left off at the top and 12 at the bottom. The view is fixed. (It used to follow what
    * the game drew, moving up and down between scenes; that was distracting. Castlevania's play area,
    * lines 20 to 226, is inside the fixed view anyway.) */
   zoomed = height == 240;
   if (zoomed)
      first = SURFACE_H >= 2160 ? 0 : (height - ZOOM_LINES) / 2;

   if (width != map_width || height != map_height || zoomed != zoom_now || (scanlines == 2) != crt_layout)
   {
      unsigned want_w;
      crt_layout = scanlines == 2;
      if (zoomed)
      {
         if (SURFACE_H >= 2160) { rows = 9; count = 240; want_w = 2880; }   /* 4K: all 240 lines, 9 screen lines each */
         else { rows = 5; count = ZOOM_LINES; want_w = 1600; }               /* 1080p: 216 lines, 5 each; 4:3 for 1200 lines */
      }
      else
      {
         rows = SURFACE_H / (height ? height : 1);
         if (rows < 1) rows = 1;
         count = height; first = 0;
         if (count * rows > SURFACE_H) count = SURFACE_H / rows;
         want_w = count * rows * 4 / 3;
      }
      out_h = count * rows;
      /* a whole multiple across when one is within a tenth of the right shape */
      {
         unsigned mul = width ? (want_w + width / 2) / width : 0;
         unsigned w2 = mul * width;
         out_w = (mul && w2 <= SURFACE_W && w2 * 10 >= want_w * 9 && w2 * 10 <= want_w * 11) ? w2 : want_w;
      }
      if (scanlines == 2 && out_w > want_w) out_w = want_w;   /* CRT filter: every pixel costs; no need for a whole multiple */
      if (out_w > SURFACE_W) out_w = SURFACE_W;
      left = (SURFACE_W - out_w) / 2;
      top = (SURFACE_H - out_h) / 2;
      for (x = 0; x < out_w; x++)
         map[x] = x * width / out_w;
      map_width = width;
      map_height = height;
      zoom_now = zoomed;
      clear_frames = 4;
      printf("picture %ux%u -> %ux%u at %u,%u: %s, game lines %u to %u, %u screen lines each%s\n", width, height,
             out_w, out_h, left, top, zoomed ? "zoomed" : "whole", first, first + count - 1, rows,
             width && out_w % width == 0 ? ", exact across" : "");
   }
   if (!to)
      return;                                     /* the GPU draws: only the layout was wanted */
   if (clear_frames)
   {
      clear_frames--;
      for (y = 0; y < SURFACE_H; y++)
      {
         uint32_t *row = (uint32_t *)(to + (size_t)y * to_pitch);
         for (x = 0; x < SURFACE_W; x++)
            row[x] = 0xff000000u;
      }
   }
   (void)picture; (void)pitch;
   if (help.started && count >= 32)
   {
      pthread_mutex_lock(&help_lock);
      help.to = to; help.to_pitch = to_pitch; help.from = count / 2; help.until = count; help.pending = 1;
      pthread_cond_signal(&help_wake);
      pthread_mutex_unlock(&help_lock);
      copy_rows(to, to_pitch, 0, count / 2);
      pthread_mutex_lock(&help_lock);
      while (help.pending)
         pthread_cond_wait(&help_done, &help_lock);
      pthread_mutex_unlock(&help_lock);
   }
   else
      copy_rows(to, to_pitch, 0, count);
}

/* ---------- drawing with the GPU ----------
 * The TV's Mali GPU library (libmali, which is also libEGL and libGLESv2) accepts our window's surface
 * as its native window. The game picture is uploaded as a texture and one rectangle is drawn with a
 * small GPU program that does the scanlines. Scaling uses nearest-pixel sampling, so with the whole
 * multiples chosen by the layout the result is the same as the processor version. Presenting this way
 * costs a fraction of a millisecond; the processor version's fill and Flip cost about 16 ms.
 * Everything here runs on the picture thread. If any step fails, the processor version is used. */
typedef void *EGLDisplay, *EGLConfig, *EGLSurface, *EGLContext;
#define G_EGL_SURFACE_TYPE 0x3033
#define G_EGL_WINDOW_BIT 0x0004
#define G_EGL_RENDERABLE_TYPE 0x3040
#define G_EGL_OPENGL_ES2_BIT 0x0004
#define G_EGL_BLUE_SIZE 0x3022
#define G_EGL_GREEN_SIZE 0x3023
#define G_EGL_RED_SIZE 0x3024
#define G_EGL_NONE 0x3038
#define G_EGL_CONTEXT_CLIENT_VERSION 0x3098
#define G_EGL_OPENGL_ES_API 0x30A0
#define G_COLOR_BUFFER_BIT 0x4000
#define G_RGB 0x1907
#define G_UNSIGNED_SHORT_5_6_5 0x8363
#define G_FLOAT 0x1406
#define G_TRIANGLE_STRIP 0x0005
#define G_FRAGMENT_SHADER 0x8B30
#define G_VERTEX_SHADER 0x8B31
#define G_COMPILE_STATUS 0x8B81
#define G_LINK_STATUS 0x8B82
#define G_TEXTURE_2D 0x0DE1
#define G_TEXTURE_MAG_FILTER 0x2800
#define G_TEXTURE_MIN_FILTER 0x2801
#define G_TEXTURE_WRAP_S 0x2802
#define G_TEXTURE_WRAP_T 0x2803
#define G_NEAREST 0x2600
#define G_LINEAR 0x2601
#define G_CLAMP_TO_EDGE 0x812F
#define G_UNPACK_ALIGNMENT 0x0CF5

#define GFN(ret, name, args) static ret (*name) args
GFN(EGLDisplay, eglGetDisplay, (void *));
GFN(unsigned, eglInitialize, (EGLDisplay, int *, int *));
GFN(unsigned, eglBindAPI, (unsigned));
GFN(unsigned, eglChooseConfig, (EGLDisplay, const int *, EGLConfig *, int, int *));
GFN(EGLSurface, eglCreateWindowSurface, (EGLDisplay, EGLConfig, void *, const int *));
GFN(EGLContext, eglCreateContext, (EGLDisplay, EGLConfig, EGLContext, const int *));
GFN(unsigned, eglMakeCurrent, (EGLDisplay, EGLSurface, EGLSurface, EGLContext));
GFN(unsigned, eglSwapBuffers, (EGLDisplay, EGLSurface));
GFN(int, eglGetError, (void));
GFN(unsigned, eglDestroyContext, (EGLDisplay, EGLContext));
GFN(unsigned, eglDestroySurface, (EGLDisplay, EGLSurface));
GFN(unsigned, eglTerminate, (EGLDisplay));
GFN(const unsigned char *, glGetString, (unsigned));
GFN(unsigned, glGetError, (void));
GFN(void, glViewport, (int, int, int, int));
GFN(void, glClearColor, (float, float, float, float));
GFN(void, glClear, (unsigned));
GFN(void, glFinish, (void));
GFN(void, glPixelStorei, (unsigned, int));
GFN(unsigned, glCreateShader, (unsigned));
GFN(void, glShaderSource, (unsigned, int, const char *const *, const int *));
GFN(void, glCompileShader, (unsigned));
GFN(void, glGetShaderiv, (unsigned, unsigned, int *));
GFN(unsigned, glCreateProgram, (void));
GFN(void, glAttachShader, (unsigned, unsigned));
GFN(void, glBindAttribLocation, (unsigned, unsigned, const char *));
GFN(void, glLinkProgram, (unsigned));
GFN(void, glGetProgramiv, (unsigned, unsigned, int *));
GFN(void, glUseProgram, (unsigned));
GFN(int, glGetUniformLocation, (unsigned, const char *));
GFN(void, glUniform1i, (int, int));
GFN(void, glUniform1f, (int, float));
GFN(void, glUniform2f, (int, float, float));
GFN(void, glVertexAttribPointer, (unsigned, int, unsigned, unsigned char, int, const void *));
GFN(void, glEnableVertexAttribArray, (unsigned));
GFN(void, glDrawArrays, (unsigned, int, int));
GFN(void, glGenTextures, (int, unsigned *));
GFN(void, glBindTexture, (unsigned, unsigned));
GFN(void, glTexParameteri, (unsigned, unsigned, int));
GFN(void, glTexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *));
GFN(void, glTexSubImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *));

static struct
{
   void *lib;
   EGLDisplay display;
   EGLSurface surface;
   EGLContext context;
   unsigned program, texture, tex_w, tex_h;
   unsigned crt;                                  /* the CRT filter program, 0 if it could not be built */
   int c_v, c_tex, c_inv, linear, sample_in;
   double gpu_ms;
   int u_v, u_top, u_rows, u_scan, u_dark, missing, on;
} gpu;
/* gpu_wanted (declared with the controls, set to 1 in main before the settings are read):
 * settings.txt "gpu=0" forces the processor version */

static void *gpu_sym(const char *name)
{
   void *f = dlsym(gpu.lib, name);
   if (!f) { printf("GPU: function %s is missing\n", name); gpu.missing++; }
   return f;
}
#define GLOAD(name) name = gpu_sym(#name)

static unsigned gpu_shader(unsigned kind, const char *text)
{
   unsigned sh = glCreateShader(kind);
   int ok = 0;
   glShaderSource(sh, 1, &text, NULL);
   glCompileShader(sh);
   glGetShaderiv(sh, G_COMPILE_STATUS, &ok);
   return ok ? sh : 0;
}

static void gpu_stop(void)
{
   if (gpu.display)
   {
      eglMakeCurrent(gpu.display, NULL, NULL, NULL);
      if (gpu.context) eglDestroyContext(gpu.display, gpu.context);
      if (gpu.surface) eglDestroySurface(gpu.display, gpu.surface);
      eglTerminate(gpu.display);
   }
   gpu.display = gpu.surface = gpu.context = NULL;
   gpu.on = 0;
}

static int gpu_start(IDirectFBSurface *target)
{
   static const int want[] = { G_EGL_SURFACE_TYPE, G_EGL_WINDOW_BIT, G_EGL_RENDERABLE_TYPE, G_EGL_OPENGL_ES2_BIT,
                               G_EGL_RED_SIZE, 8, G_EGL_GREEN_SIZE, 8, G_EGL_BLUE_SIZE, 8, G_EGL_NONE };
   static const int version[] = { G_EGL_CONTEXT_CLIENT_VERSION, 2, G_EGL_NONE };
   static const float corners[] = { -1, -1,   1, -1,   -1, 1,   1, 1 };
   EGLConfig configs[16];
   unsigned vs, fs;
   int count = 0, linked = 0, i;

   gpu.lib = dlopen("libmali.so", RTLD_NOW | RTLD_GLOBAL);
   if (!gpu.lib) { printf("GPU: library not loaded: %s\n", dlerror()); return 0; }
   GLOAD(eglGetDisplay); GLOAD(eglInitialize); GLOAD(eglBindAPI); GLOAD(eglChooseConfig); GLOAD(eglCreateWindowSurface);
   GLOAD(eglCreateContext); GLOAD(eglMakeCurrent); GLOAD(eglSwapBuffers); GLOAD(eglGetError); GLOAD(eglDestroyContext);
   GLOAD(eglDestroySurface); GLOAD(eglTerminate); GLOAD(glGetString); GLOAD(glGetError); GLOAD(glViewport);
   GLOAD(glClearColor); GLOAD(glClear); GLOAD(glFinish); GLOAD(glPixelStorei); GLOAD(glCreateShader); GLOAD(glShaderSource);
   GLOAD(glCompileShader); GLOAD(glGetShaderiv); GLOAD(glCreateProgram); GLOAD(glAttachShader);
   GLOAD(glBindAttribLocation); GLOAD(glLinkProgram); GLOAD(glGetProgramiv); GLOAD(glUseProgram);
   GLOAD(glGetUniformLocation); GLOAD(glUniform1i); GLOAD(glUniform1f); GLOAD(glUniform2f);
   GLOAD(glVertexAttribPointer); GLOAD(glEnableVertexAttribArray); GLOAD(glDrawArrays); GLOAD(glGenTextures);
   GLOAD(glBindTexture); GLOAD(glTexParameteri); GLOAD(glTexImage2D); GLOAD(glTexSubImage2D);
   if (gpu.missing)
      return 0;
   gpu.display = eglGetDisplay(NULL);
   if (!gpu.display || !eglInitialize(gpu.display, NULL, NULL)) { printf("GPU: no display (0x%x)\n", eglGetError()); gpu.display = NULL; return 0; }
   eglBindAPI(G_EGL_OPENGL_ES_API);
   if (!eglChooseConfig(gpu.display, want, configs, 16, &count) || count < 1) { printf("GPU: no window configs\n"); gpu_stop(); return 0; }
   for (i = 0; i < count && !gpu.surface; i++)
   {
      gpu.surface = eglCreateWindowSurface(gpu.display, configs[i], target, NULL);
      if (gpu.surface)
         gpu.context = eglCreateContext(gpu.display, configs[i], NULL, version);
   }
   if (!gpu.surface || !gpu.context || !eglMakeCurrent(gpu.display, gpu.surface, gpu.surface, gpu.context))
   {
      printf("GPU: window not accepted (0x%x)\n", eglGetError());
      gpu_stop();
      return 0;
   }
   vs = gpu_shader(G_VERTEX_SHADER,
      "attribute vec2 pos; uniform vec2 v_range; varying vec2 uv;"
      "void main(){ uv = vec2(pos.x * 0.5 + 0.5, mix(v_range.y, v_range.x, pos.y * 0.5 + 0.5)); gl_Position = vec4(pos, 0.0, 1.0); }");
   fs = gpu_shader(G_FRAGMENT_SHADER,
      "precision highp float; precision highp int; varying vec2 uv; uniform sampler2D game;"
      "uniform float top; uniform float rows; uniform float scan; uniform float dark;"
      "void main(){ vec3 c = texture2D(game, uv).rgb;"
      " float line = floor(top - gl_FragCoord.y);"                       /* screen line counted from the picture's top */
      " if (scan > 0.5 && mod(line, rows) > rows - dark - 0.5) c *= 0.5;"  /* the last screen line(s) of each game line */
      " gl_FragColor = vec4(c, 1.0); }");
   gpu.program = glCreateProgram();
   if (!vs || !fs) { printf("GPU: a shader did not compile\n"); gpu_stop(); return 0; }
   glAttachShader(gpu.program, vs);
   glAttachShader(gpu.program, fs);
   glBindAttribLocation(gpu.program, 0, "pos");
   glLinkProgram(gpu.program);
   glGetProgramiv(gpu.program, G_LINK_STATUS, &linked);
   if (!linked) { printf("GPU: program did not link\n"); gpu_stop(); return 0; }
   glUseProgram(gpu.program);
   glUniform1i(glGetUniformLocation(gpu.program, "game"), 0);
   gpu.u_v = glGetUniformLocation(gpu.program, "v_range");
   gpu.u_top = glGetUniformLocation(gpu.program, "top");
   gpu.u_rows = glGetUniformLocation(gpu.program, "rows");
   gpu.u_scan = glGetUniformLocation(gpu.program, "scan");
   gpu.u_dark = glGetUniformLocation(gpu.program, "dark");
   glGenTextures(1, &gpu.texture);
   glBindTexture(G_TEXTURE_2D, gpu.texture);
   glTexParameteri(G_TEXTURE_2D, G_TEXTURE_MIN_FILTER, G_NEAREST);
   glTexParameteri(G_TEXTURE_2D, G_TEXTURE_MAG_FILTER, G_NEAREST);
   glTexParameteri(G_TEXTURE_2D, G_TEXTURE_WRAP_S, G_CLAMP_TO_EDGE);
   glTexParameteri(G_TEXTURE_2D, G_TEXTURE_WRAP_T, G_CLAMP_TO_EDGE);
   glPixelStorei(G_UNPACK_ALIGNMENT, 2);
   glVertexAttribPointer(0, 2, G_FLOAT, 0, 8, corners);
   glEnableVertexAttribArray(0);

   /* The CRT filter. For every screen pixel:
    *  - the game pixel is taken with a soft edge between neighbours across (a CRT's beam is not
    *    square), but never blended between game lines;
    *  - each game line is a beam: brightest along its centre, fading towards the lines above and
    *    below, and wider where the picture is bright;
    *  - an aperture-grille mask: each run of three screen pixels favours red, green, blue in turn;
    *  - the work is done on approximately linear light (square in, square root out) and brightened
    *    to make up for what the beam shape and mask take away.
    * Needs many screen lines per game line to look right: made for the 9 of 4K mode. */
   {
      unsigned cvs = gpu_shader(G_VERTEX_SHADER,
         "attribute vec2 pos; uniform vec2 v_range; varying vec2 uv;"
         "void main(){ uv = vec2(pos.x * 0.5 + 0.5, mix(v_range.y, v_range.x, pos.y * 0.5 + 0.5)); gl_Position = vec4(pos, 0.0, 1.0); }");
      /* Second version, written for speed: the first (exact exponential beam, linear light with a
       * square root per pixel, all at high precision) took 19 ms a frame at 4K. This one keeps high
       * precision only for positions, uses a polynomial beam and step functions for the mask. */
      unsigned cfs = gpu_shader(G_FRAGMENT_SHADER,
         "precision mediump float; varying highp vec2 uv; uniform sampler2D game; uniform highp vec2 tex; uniform highp vec2 inv;"
         "void main(){"
         " highp vec2 p = uv * tex; highp vec2 ip = floor(p); highp vec2 f = p - ip;"
         " float d = f.x - 0.5;"                                                  /* across: sharp middle, soft edges */
         " float o = max(d * 1.6667 - 0.3333, 0.0) + min(d * 1.6667 + 0.3333, 0.0);"
         " vec3 c = texture2D(game, (ip + vec2(0.5 + o, 0.5)) * inv).rgb;"
         " float g = dot(c, vec3(0.299, 0.587, 0.114));"                          /* a little more colour, to offset what the */
         " c += (c - g) * 0.2;"                                                   /* lines and mask flatten. (A contrast curve */
                                                                                 /* as well cost too much: R-Types fell behind.) */
         " float lum = max(c.r, max(c.g, c.b));"
         " float y = (f.y - 0.5) * (2.4 - 1.0 * lum);"                           /* beam: narrower when dark */
         " float beam = max(1.0 - y * y, 0.0);"
         " beam *= beam;"
         " highp float m = fract(gl_FragCoord.x * 0.333333);"                     /* aperture grille, one triad per 3 pixels */
         " vec3 mask = vec3(0.68) + 0.32 * vec3(step(m, 0.3333), step(0.3333, m) * step(m, 0.6667), step(0.6667, m));"
         " gl_FragColor = vec4(c * mask * (beam * 1.8), 1.0); }");
      int ok = 0;
      gpu.crt = glCreateProgram();
      if (cvs && cfs)
      {
         glAttachShader(gpu.crt, cvs);
         glAttachShader(gpu.crt, cfs);
         glBindAttribLocation(gpu.crt, 0, "pos");
         glLinkProgram(gpu.crt);
         glGetProgramiv(gpu.crt, G_LINK_STATUS, &ok);
      }
      if (ok)
      {
         glUseProgram(gpu.crt);
         glUniform1i(glGetUniformLocation(gpu.crt, "game"), 0);
         gpu.c_v = glGetUniformLocation(gpu.crt, "v_range");
         gpu.c_tex = glGetUniformLocation(gpu.crt, "tex");
         gpu.c_inv = glGetUniformLocation(gpu.crt, "inv");
         glUseProgram(gpu.program);
      }
      else
      {
         printf("GPU: the CRT filter could not be built; scanlines will be used instead\n");
         gpu.crt = 0;
      }
   }
   glClearColor(0, 0, 0, 1);
   printf("GPU: drawing with %s, %s\n", glGetString(0x1F01), glGetString(0x1F02));
   gpu.on = 1;
   return 1;
}

/* Draws the frame in pic and presents it. Returns 0 if presenting failed. */
static int gpu_draw(void)
{
   copy_picture(NULL, 0);                            /* works out rows, out_w, out_h, left, top, first, count */
   if (pic_w != gpu.tex_w || pic_h != gpu.tex_h)
   {
      glTexImage2D(G_TEXTURE_2D, 0, G_RGB, (int)pic_w, (int)pic_h, 0, G_RGB, G_UNSIGNED_SHORT_5_6_5, pic);
      gpu.tex_w = pic_w;
      gpu.tex_h = pic_h;
   }
   else
      glTexSubImage2D(G_TEXTURE_2D, 0, 0, 0, (int)pic_w, (int)pic_h, G_RGB, G_UNSIGNED_SHORT_5_6_5, pic);
   {
      /* once in a while wait for the GPU before and after the drawing, to learn how long it really
       * takes (normally the drawing is only handed over and this thread does not wait for it) */
      int sample = ++gpu.sample_in >= 300;
      int want_crt = scanlines == 2 && gpu.crt && rows >= 4;
      double t0 = 0;
      if (sample) { glFinish(); t0 = now(); }
      if (want_crt != gpu.linear)
      {
         /* the CRT filter blends neighbours across, so it needs the texture's smooth sampling */
         glTexParameteri(G_TEXTURE_2D, G_TEXTURE_MIN_FILTER, want_crt ? G_LINEAR : G_NEAREST);
         glTexParameteri(G_TEXTURE_2D, G_TEXTURE_MAG_FILTER, want_crt ? G_LINEAR : G_NEAREST);
         glUseProgram(want_crt ? gpu.crt : gpu.program);
         gpu.linear = want_crt;
      }
      glViewport(0, 0, SURFACE_W, SURFACE_H);
      glClear(G_COLOR_BUFFER_BIT);
      glViewport((int)left, (int)(SURFACE_H - top - out_h), (int)out_w, (int)out_h);
      if (want_crt)
      {
         glUniform2f(gpu.c_v, (float)first / (float)pic_h, (float)(first + count) / (float)pic_h);
         glUniform2f(gpu.c_tex, (float)pic_w, (float)pic_h);
         glUniform2f(gpu.c_inv, 1.0f / (float)pic_w, 1.0f / (float)pic_h);
      }
      else
      {
         glUniform2f(gpu.u_v, (float)first / (float)pic_h, (float)(first + count) / (float)pic_h);
         glUniform1f(gpu.u_top, (float)(SURFACE_H - top));
         glUniform1f(gpu.u_rows, (float)rows);
         glUniform1f(gpu.u_dark, rows >= 8 ? 2.0f : 1.0f);
         glUniform1f(gpu.u_scan, scanlines && rows >= 2 ? 1.0f : 0.0f);
      }
      glDrawArrays(G_TRIANGLE_STRIP, 0, 4);
      if (sample)
      {
         glFinish();
         gpu.gpu_ms = (now() - t0) * 1000;
         gpu.sample_in = 0;
      }
   }
   return eglSwapBuffers(gpu.display, gpu.surface) != 0;
}

/* ---------- showing the picture, on its own thread ----------
 * Handing a frame to the TV takes about 10 ms however small it is, and filling a 1080p surface about
 * 5 ms more. Done in line with the game that was just over one frame's time, so the sound ran dry.
 * Now the game thread only takes a copy of each finished frame; this thread draws and presents it
 * while the next frame is being worked out. If it is still busy when a frame arrives, that frame's
 * picture is skipped: the sound always stays in step. */
static pthread_mutex_t show_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t show_wake = PTHREAD_COND_INITIALIZER;
static pthread_t show_thread;
static IDirectFBSurface *show_surface;
static uint16_t *show_next, *show_now;          /* frame waiting, frame being drawn */
static unsigned next_w, next_h, next_pitch;
static int show_waiting, show_busy, show_quit, show_failed, show_visible;
static int shown, refused, skipped;
static double copy_time, flip_time;

static void *show_run(void *arg)
{
   (void)arg;
   if (gpu_wanted && !gpu_start(show_surface))
   {
      printf("GPU: not available, the processor draws instead\n");
      if (uhd)
      {
         /* nothing else can fill a 4K layer in time: stop, and use 1080p from the next start */
         printf("4K mode needs the GPU; switching it off for next time and leaving\n");
         uhd_wanted = 0;
         settings_save();
         pthread_mutex_lock(&show_lock);
         show_failed = 1;
         pthread_mutex_unlock(&show_lock);
         return NULL;
      }
   }
   pthread_mutex_lock(&show_lock);
   for (;;)
   {
      uint16_t *swap;
      void *pixels;
      int row;
      double t0, t1, t2;
      DFBResult r;
      while (!show_waiting && !show_quit)
         pthread_cond_wait(&show_wake, &show_lock);
      if (show_quit)
         break;
      swap = show_now; show_now = show_next; show_next = swap;
      pic = show_now; pic_w = next_w; pic_h = next_h; pic_pitch = next_pitch;
      show_waiting = 0;
      show_busy = 1;
      pthread_mutex_unlock(&show_lock);

      if (gpu.on)
      {
         t0 = now();
         r = gpu_draw() ? DFB_OK : DFB_FAILURE;
         t1 = t2 = now();
         if (r != DFB_OK && refused == 0) printf("GPU: present failed (0x%x)\n", eglGetError());
      }
      else
      {
         t0 = now();
         r = show_surface->Lock(show_surface, DSLF_WRITE, &pixels, &row);
         if (r != DFB_OK || row < SURFACE_W * 4)
         {
            if (r == DFB_OK) show_surface->Unlock(show_surface);
            printf("cannot draw: lock result %d, row length %d; leaving\n", (int)r, r == DFB_OK ? row : 0);
            pthread_mutex_lock(&show_lock);
            show_failed = 1; show_busy = 0;
            break;
         }
         copy_picture(pixels, row);
         show_surface->Unlock(show_surface);
         t1 = now();
         r = show_surface->Flip(show_surface, NULL, DSFLIP_NONE);
         t2 = now();
      }

      pthread_mutex_lock(&show_lock);
      copy_time += t1 - t0;
      flip_time += t2 - t1;
      if (r != DFB_OK)
      {
         if (++refused == 1) printf("present refused: %d\n", (int)r);
         if (!show_visible || refused > 30) { show_failed = 1; show_busy = 0; break; }
      }
      else
         shown++;
      show_busy = 0;
   }
   pthread_mutex_unlock(&show_lock);
   if (gpu.on || gpu.display)
      gpu_stop();                                 /* before the window it draws on is taken away */
   return NULL;
}

/* Called by the game thread with a finished frame. */
static void show_offer(void)
{
   unsigned y, bytes = width * 2;
   pthread_mutex_lock(&show_lock);
   if (width > 1024 || height > 512)
      skipped++;
   else
   {
      if (show_waiting) skipped++;               /* the one that was waiting is replaced by this newer one */
      for (y = 0; y < height; y++)
         memcpy((uint8_t *)show_next + (size_t)y * bytes, (const uint8_t *)picture + (size_t)y * pitch, bytes);
      next_w = width; next_h = height; next_pitch = bytes;
      show_waiting = 1;
      pthread_cond_signal(&show_wake);
   }
   pthread_mutex_unlock(&show_lock);
}

static void show_stop(void)
{
   if (!show_started)
      return;
   pthread_mutex_lock(&show_lock);
   show_quit = 1;
   pthread_cond_signal(&show_wake);
   pthread_mutex_unlock(&show_lock);
   pthread_join(show_thread, NULL);
   show_started = 0;
   if (help.started)
   {
      pthread_mutex_lock(&help_lock);
      help.quit = 1;
      pthread_cond_signal(&help_wake);
      pthread_mutex_unlock(&help_lock);
      pthread_join(help_thread, NULL);
      help.started = 0;
   }
}

int main(int argc, char **argv)
{
   static IDirectFB *dfb;
   static IDirectFBDisplayLayer *layer;
   static IDirectFBWindow *window;
   static IDirectFBSurface *surface;
   static union { DFBDisplayLayerConfig c; char room[1024]; } config_box;
   static union { DFBWindowDescription w; char room[1024]; } window_box;
   static struct retro_game_info game;
   static unsigned *forced, original;
   static double begin, due, emu, mark;
   static int quiet, seconds, play, frame, visible, mark_frames, result = 1, layer_admin, layer_changed;
   DFBResult (*init)(int *, char **[]);
   DFBResult (*create)(IDirectFB **);
   unsigned c;
   void *lib;

   if (argc != 4)
   {
      fprintf(stderr, "usage: %s folder seconds dry|play\n", argv[0]);
      return 2;
   }
   {
      /* Started from the launcher there is nowhere for messages to go: keep the last run's in a file,
       * so "why did it end" can be answered afterwards. From SSH (terminal or a file) leave them alone. */
      struct stat out;
      if (fstat(1, &out) != 0 || !(S_ISREG(out.st_mode) || isatty(1)))
      {
         char log_path[512];
         snprintf(log_path, sizeof(log_path), "%s/last-run.log", argv[1]);
         if (freopen(log_path, "w", stdout)) dup2(1, 2);
      }
   }
   setvbuf(stdout, NULL, _IOLBF, 0);
   seconds = atoi(argv[2]);
   if (seconds < 5)
      seconds = 180;
   if (seconds > 864000)
      seconds = 864000;                      /* ten days: in practice no limit */
   play = !strcmp(argv[3], "play");
   quiet = !strcmp(argv[3], "quiet");
   signal(SIGTERM, on_stop);
   signal(SIGINT, on_stop);
   signal(SIGHUP, on_stop);
   alarm(seconds + 60);                      /* if anything hangs, end; that also frees the controls */

   for (c = 0; c < 65536; c++)
   {
      unsigned r = c >> 11, g = (c >> 5) & 63, b = c & 31;
      unsigned R = r << 3 | r >> 2, G = g << 2 | g >> 4, B = b << 3 | b >> 2;
      colour[c] = 0xff000000u | (B << 16) | (G << 8) | R;
      colour_dim[c] = 0xff000000u | ((B * 45 / 100) << 16) | ((G * 45 / 100) << 8) | (R * 45 / 100);   /* scanline */
   }

   snprintf(system_dir, sizeof(system_dir), "%s/system", argv[1]);
   snprintf(save_dir, sizeof(save_dir), "%s/save", argv[1]);
   snprintf(game_path, sizeof(game_path), "%s/game.chd", argv[1]);
   snprintf(settings_path, sizeof(settings_path), "%s/settings.txt", argv[1]);
   gpu_wanted = 1;
   uhd_wanted = 1;
   settings_load();
   printf("filter: %s\n", scanlines == 2 ? "CRT" : scanlines ? "scanlines" : "off");
   retro_set_environment(on_environment);
   retro_set_video_refresh(on_video);
   retro_set_audio_sample(on_sample);
   retro_set_audio_sample_batch(on_audio);
   retro_set_input_poll(on_poll);
   retro_set_input_state(on_input);
   retro_init();
   game.path = game_path;
   if (!retro_load_game(&game))
   {
      printf("the game was not accepted\n");
      return 1;
   }

   begin = now();
   for (; frame < PLAY_FROM && !stop_asked; frame++)
   {
      pad = script(frame);
      run_frame();
   }
   printf("skipped to frame %d in %.1f s\n", frame, now() - begin);

   if (!sound_open())
      printf("sound: not available, continuing without\n");
   else if (!play)
   {
      static int16_t silence[2 * 4410];
      snd.on = 1;
      begin = now();
      sound_write(silence, 4410);
      sound_write(silence, 4410);
      printf("sound: 0.2 s of silence taken in %.2f s, gaps %lu\n", now() - begin, snd.gaps);
      snd.on = 0;
   }

   lib = dlopen("libdirectfb-1.4.so.0", RTLD_NOW | RTLD_GLOBAL);
   if (!lib) { printf("cannot load the graphics library: %s\n", dlerror()); return 1; }
   init = (DFBResult (*)(int *, char **[]))dlsym(lib, "DirectFBInit");
   create = (DFBResult (*)(IDirectFB **))dlsym(lib, "DirectFBCreate");
   if (!init || !create) { printf("functions missing\n"); return 1; }
   CHECK(init(NULL, NULL));
   CHECK(create(&dfb));
   CHECK(dfb->GetDisplayLayer(dfb, 1, &layer));
   CHECK(layer->GetConfiguration(layer, &config_box.c));

   /* 4K mode (only when really playing, and only with the GPU): the visible graphics layer is switched
    * to 3840x2160 and the GPU draws straight into the layer's own shared surface. There is no window
    * of ours, so the TV's compositor has nothing to copy; with a 4K window it copied every frame and
    * the picture ran at about 37 a second. Taking the layer exclusively instead panics the kernel, so
    * control is only "administrative". See TV/video/README.md. If any step fails the layer is put back
    * and the 1080p window is used. */
   if (play && uhd_wanted && gpu_wanted && config_box.c.width == 1920 && config_box.c.height == 1080)
   {
      static union { DFBDisplayLayerConfig c; char room[1024]; } ask, got;
      DFBResult r = layer->SetCooperativeLevel(layer, DLSCL_ADMINISTRATIVE);
      if (r == DFB_OK)
      {
         layer_admin = 1;
         memset(&ask, 0, sizeof(ask));
         ask.c.flags = DLCONF_WIDTH | DLCONF_HEIGHT;
         ask.c.width = 3840;
         ask.c.height = 2160;
         r = layer->SetConfiguration(layer, &ask.c);
         layer_changed = 1;
         memset(&got, 0, sizeof(got));
         layer->GetConfiguration(layer, &got.c);
         if (r == DFB_OK && got.c.width == 3840 && got.c.height == 2160 && layer->GetSurface(layer, &surface) == DFB_OK && surface)
         {
            uhd = 1;
            screen_w = 3840;
            screen_h = 2160;
         }
      }
      printf("4K mode: %s (result %d)\n", uhd ? "on, layer is 3840x2160" : "not available, using 1080p", (int)r);
      if (!uhd)
      {
         if (layer_changed)
         {
            memset(&ask, 0, sizeof(ask));
            ask.c.flags = DLCONF_WIDTH | DLCONF_HEIGHT;
            ask.c.width = 1920;
            ask.c.height = 1080;
            layer->SetConfiguration(layer, &ask.c);
            layer_changed = 0;
         }
         if (layer_admin) { layer->SetCooperativeLevel(layer, DLSCL_SHARED); layer_admin = 0; }
         surface = NULL;
      }
   }
   if (!uhd)
   {
      window_box.w.flags = DWDESC_POSX | DWDESC_POSY | DWDESC_WIDTH | DWDESC_HEIGHT | DWDESC_PIXELFORMAT | DWDESC_CAPS;
      window_box.w.caps = DWCAPS_DOUBLEBUFFER;
      window_box.w.pixelformat = config_box.c.pixelformat;
      window_box.w.width = SURFACE_W;
      window_box.w.height = SURFACE_H;
      window_box.w.posx = (config_box.c.width - SURFACE_W) / 2;
      window_box.w.posy = (config_box.c.height - SURFACE_H) / 2;
      CHECK(layer->CreateWindow(layer, &window_box.w, &window));
      CHECK(window->GetSurface(window, &surface));
      CHECK(window->SetStackingClass(window, DWSC_UPPER));
      printf("screen layer %dx%d, surface %dx%d\n", config_box.c.width, config_box.c.height, SURFACE_W, SURFACE_H);
      if (config_box.c.width != SURFACE_W || config_box.c.height != SURFACE_H)
      {
         CHECK(window->SetOptions(window, DWOP_SCALE));  /* an unexpected screen size: let the TV stretch it */
         CHECK(window->Resize(window, config_box.c.width, config_box.c.height));
      }
      CHECK(window->MoveTo(window, 0, 0));
      {
         char *data = *(char **)surface;
         char *core = data ? *(char **)(data + 104) : NULL;
         unsigned *word = core ? (unsigned *)(core + 216) : NULL;
         if (!word || (*word != 0x18 && *word != 0x08))
         {
            printf("surface word is not as expected (0x%08x); leaving\n", word ? *word : 0);
            goto done;
         }
         original = *word;
         forced = word;
         *forced = original | 0x20000;
      }

   }

   controls_open(play, 1);
   snd.on = play && snd.pcm != NULL;
   printf("%s\n", play ? "your turn" : "dry run");

   show_next = malloc(1024 * 512 * 2);
   show_now = malloc(1024 * 512 * 2);
   show_surface = surface;
   if (!show_next || !show_now || pthread_create(&show_thread, NULL, show_run, NULL) != 0)
   {
      printf("cannot start the picture thread; leaving\n");
      goto done;
   }
   show_started = 1;
   help.started = pthread_create(&help_thread, NULL, help_run, NULL) == 0;

   begin = due = mark = now();
   while (!stop_asked && !leave_asked && now() - begin < seconds)
   {
      double t0, t1, t3;
      int shown_now, failed;

      t0 = now();
      if ((play || quiet) && frame % 30 == 0) controls_open(play, 0);   /* look for newly woken controllers */
      pad = play ? controls_read((unsigned)frame) : 0;
      run_frame();                       /* with sound on, writing the audio paces the game */
      frame++;
      t1 = now();
      if (!picture)
         continue;
      emu += t1 - t0;
      pthread_mutex_lock(&show_lock);
      shown_now = shown;
      failed = show_failed;
      pthread_mutex_unlock(&show_lock);
      if (failed)
         goto done;
      if (play && !visible && shown_now >= 1)
      {
         if (window)
         {
            CHECK(window->SetOpacity(window, 0xff));
            CHECK(window->RaiseToTop(window));
         }
         visible = 1;
         pthread_mutex_lock(&show_lock);
         show_visible = 1;
         pthread_mutex_unlock(&show_lock);
      }
      if (!play && !quiet && shown_now >= 5)
         break;
      if (++mark_frames == 600)
      {
         static int shown_mark, skipped_mark;
         pthread_mutex_lock(&show_lock);
         printf("game %.1f frames a second, shown %.1f, skipped %d | per frame: game+sound %.1f ms, draw %.1f ms, present %.1f ms | GPU %.1f ms (%s) | sound gaps %lu\n",
                mark_frames / (now() - mark), (shown - shown_mark) / (now() - mark), skipped - skipped_mark,
                emu / mark_frames * 1000, shown > shown_mark ? copy_time / (shown - shown_mark) * 1000 : 0.0,
                shown > shown_mark ? flip_time / (shown - shown_mark) * 1000 : 0.0, gpu.gpu_ms,
                scanlines == 2 ? "CRT" : scanlines ? "scanlines" : "no filter", snd.gaps);
         shown_mark = shown; skipped_mark = skipped;
         copy_time = flip_time = 0;
         pthread_mutex_unlock(&show_lock);
         mark = now();
         mark_frames = 0;
         emu = 0;
      }
      if (!snd.on)
      {
         /* no sound to pace by: one game frame every 1/60 s */
         due += 1.0 / 60;
         t3 = now();
         if (due > t3)
            usleep((useconds_t)((due - t3) * 1e6));
         else if (t3 - due > 0.25)
            due = t3;
      }
   }
   show_stop();
   printf("showed %d frames in %.1f s; skipped %d; refused %d; sound frames %lu, gaps %lu; ended by %s\n", shown,
          now() - begin, skipped, refused, snd.frames, snd.gaps,
          leave_asked ? "the Back or Home button" : stop_asked ? "a stop signal" : "the time limit");
   result = 0;

done:
   show_stop();                              /* before anything it draws on is taken away */
   controls_close();
   snd.on = 0;
   if (snd.pcm) { if (snd.drop) snd.drop(snd.pcm); snd.close(snd.pcm); }
   if (window) window->SetOpacity(window, 0);
   if (forced) *forced = original;
   if (surface) surface->Release(surface);
   if (window) { window->Destroy(window); window->Release(window); }
   if (layer && layer_changed)
   {
      static union { DFBDisplayLayerConfig c; char room[1024]; } back;
      memset(&back, 0, sizeof(back));
      back.c.flags = DLCONF_WIDTH | DLCONF_HEIGHT;
      back.c.width = 1920;
      back.c.height = 1080;
      printf("layer put back to 1920x1080: result %d\n", (int)layer->SetConfiguration(layer, &back.c));
   }
   if (layer && layer_admin) layer->SetCooperativeLevel(layer, DLSCL_SHARED);
   if (layer) layer->Release(layer);
   if (dfb) dfb->Release(dfb);
   retro_unload_game();
   retro_deinit();
   printf("left, exit %d\n", result);
   return result;
}
