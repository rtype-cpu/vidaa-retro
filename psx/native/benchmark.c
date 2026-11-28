/* Headless PlayStation speed test: runs the PCSX-ReARMed libretro core as fast as it will go,
 * with no picture or sound output. It touches nothing on the TV except the folder it is given.
 *
 * usage: bench <folder> <frames> <enabled|disabled>      (last one: the recompiler)
 * The folder holds game.chd and system/scph1001.bin; snapshots of the picture are written there.
 */
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/resource.h>
#include <libretro.h>

static char system_dir[512], save_dir[512], game_path[512], folder[400];
static const char *recompiler = "enabled";
static const uint16_t *picture;
static unsigned width, height, pitch, pictures;
static uint32_t pad;
static unsigned long long audio_frames;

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
      case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
         *(const char **)data = save_dir;
         return true;
      case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
         ((struct retro_log_callback *)data)->log = on_log;
         return true;
      case RETRO_ENVIRONMENT_GET_VARIABLE:
      {
         struct retro_variable *var = data;
         var->value = NULL;
         if (var->key && !strcmp(var->key, "pcsx_rearmed_drc"))
            var->value = recompiler;
         return var->value != NULL;
      }
      default:
         return false;
   }
}

static void on_video(const void *data, unsigned w, unsigned h, size_t p)
{
   if (!data)
      return;
   picture = data;
   width = w;
   height = h;
   pitch = (unsigned)p;
   pictures++;
}
static void on_sample(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t on_audio(const int16_t *data, size_t frames) { (void)data; audio_frames += frames; return frames; }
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

static double seconds(clockid_t clock)
{
   struct timespec t;
   clock_gettime(clock, &t);
   return t.tv_sec + t.tv_nsec / 1e9;
}

/* Gets from the title screen into the first playable scene: Start, then Cross to pick a file and
 * type a name, Start to accept it, then Cross to move through the story screens. */
static uint32_t script(int frame)
{
   const uint32_t cross = 1u << RETRO_DEVICE_ID_JOYPAD_B, start = 1u << RETRO_DEVICE_ID_JOYPAD_START;
   if (frame >= 1700 && frame < 1708) return start;
   if (frame >= 2000 && frame < 3500 && frame % 240 < 8) return cross;
   if (frame >= 3600 && frame < 3608) return start;
   if (frame >= 4000 && frame < 7200 && frame % 300 < 8) return cross;
   return 0;
}

static void snapshot(int frame)
{
   char path[600];
   unsigned y;
   FILE *f;
   if (!picture)
      return;
   snprintf(path, sizeof(path), "%s/shot%05d.raw", folder, frame);
   f = fopen(path, "wb");
   if (!f)
      return;
   fprintf(f, "%u %u\n", width, height);
   for (y = 0; y < height; y++)
      fwrite((const uint8_t *)picture + y * pitch, 2, width, f);
   fclose(f);
}

int main(int argc, char **argv)
{
   struct retro_game_info game;
   int frames, frame, last = 0;
   double start, mark, cpu_mark;
   unsigned picture_mark = 0;

   if (argc != 4)
   {
      fprintf(stderr, "usage: %s folder frames enabled|disabled\n", argv[0]);
      return 2;
   }
   setvbuf(stdout, NULL, _IOLBF, 0);
   snprintf(folder, sizeof(folder), "%s", argv[1]);
   frames = atoi(argv[2]);
   recompiler = argv[3];
   snprintf(system_dir, sizeof(system_dir), "%s/system", folder);
   snprintf(save_dir, sizeof(save_dir), "%s/save", folder);
   snprintf(game_path, sizeof(game_path), "%s/game.chd", folder);

   retro_set_environment(on_environment);
   retro_set_video_refresh(on_video);
   retro_set_audio_sample(on_sample);
   retro_set_audio_sample_batch(on_audio);
   retro_set_input_poll(on_poll);
   retro_set_input_state(on_input);
   printf("starting, recompiler %s\n", recompiler);
   retro_init();
   memset(&game, 0, sizeof(game));
   game.path = game_path;
   if (!retro_load_game(&game))
   {
      printf("the game was not accepted\n");
      return 1;
   }
   printf("loaded; running %d frames\n", frames);
   start = mark = seconds(CLOCK_MONOTONIC);
   cpu_mark = seconds(CLOCK_PROCESS_CPUTIME_ID);
   for (frame = 0; frame < frames; frame++)
   {
      pad = script(frame);
      retro_run();
      if ((frame + 1) % 600 == 0)
      {
         double now = seconds(CLOCK_MONOTONIC), cpu = seconds(CLOCK_PROCESS_CPUTIME_ID);
         double fps = 600 / (now - mark);
         printf("frames %5d-%5d: %6.1f fps = %4.0f%% of full speed | %5.1f ms a frame | cpu %5.1f ms a frame | %ux%u, %u pictures\n",
                last, frame + 1, fps, fps / 60 * 100, (now - mark) / 600 * 1000,
                (cpu - cpu_mark) / 600 * 1000, width, height, pictures - picture_mark);
         snapshot(frame + 1);
         mark = seconds(CLOCK_MONOTONIC);
         cpu_mark = cpu;
         picture_mark = pictures;
         last = frame + 1;
         if (now - start > 150)
         {
            printf("stopping: time limit\n");
            break;
         }
      }
   }
   printf("total %.1f s, %llu audio frames\n", seconds(CLOCK_MONOTONIC) - start, audio_frames);
   retro_unload_game();
   retro_deinit();
   return 0;
}
