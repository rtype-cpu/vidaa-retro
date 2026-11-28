/* Small web interface around the libretro PCSX-ReARMed core.
 * The BIOS lives in /system and the disc image in /disc; the page provides those files. */
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libretro.h>

#define EXPORT(name) __attribute__((export_name(#name)))
#define AUDIO_MAX_FRAMES 8192

static const void *video_data;
static unsigned video_width = 320, video_height = 240, video_pitch;
static int16_t audio_data[AUDIO_MAX_FRAMES * 2];
static unsigned audio_frames;
static uint32_t pad;
static int draw_this_frame = 1;

static void on_log(enum retro_log_level level, const char *format, ...)
{
   va_list args;
   if (level < RETRO_LOG_WARN)
      return;
   va_start(args, format);
   vfprintf(stderr, format, args);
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
         *(const char **)data = "/system";
         return true;
      case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
         *(const char **)data = "/save";
         return true;
      case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
         ((struct retro_log_callback *)data)->log = on_log;
         return true;
      case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
         *(int *)data = (draw_this_frame ? 1 : 0) | 2;
         return true;
      case RETRO_ENVIRONMENT_GET_VARIABLE:
      {
         struct retro_variable *var = data;
         var->value = NULL;
         if (var->key && !strcmp(var->key, "pcsx_rearmed_drc"))
            var->value = "disabled";           /* no recompiler in WebAssembly */
         return var->value != NULL;
      }
      default:
         return false;
   }
}

static void on_video(const void *data, unsigned width, unsigned height, size_t pitch)
{
   if (!data)
      return;
   video_data = data;
   video_width = width;
   video_height = height;
   video_pitch = (unsigned)pitch;
}

static void on_sample(int16_t left, int16_t right) { (void)left; (void)right; }

static size_t on_audio(const int16_t *data, size_t frames)
{
   size_t room = AUDIO_MAX_FRAMES - audio_frames;
   size_t take = frames < room ? frames : room;
   memcpy(audio_data + audio_frames * 2, data, take * 4);
   audio_frames += (unsigned)take;
   return frames;
}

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

EXPORT(web_init) void web_init(void)
{
   retro_set_environment(on_environment);
   retro_set_video_refresh(on_video);
   retro_set_audio_sample(on_sample);
   retro_set_audio_sample_batch(on_audio);
   retro_set_input_poll(on_poll);
   retro_set_input_state(on_input);
   retro_init();
}

EXPORT(web_load) int web_load(void)
{
   static struct retro_game_info game;
   struct retro_system_av_info av;
   game.path = "/disc/game.chd";
   if (!retro_load_game(&game))
      return 0;
   retro_get_system_av_info(&av);
   return (int)(av.timing.fps * 1000.0 + 0.5);   /* frame rate x 1000 */
}

/* Runs one frame with the given buttons held. draw = 0 asks the core to skip drawing. */
EXPORT(web_run) void web_run(unsigned buttons, int draw)
{
   pad = buttons;
   draw_this_frame = draw;
   audio_frames = 0;
   retro_run();
}

EXPORT(web_video) const void *web_video(void) { return video_data; }
EXPORT(web_width) unsigned web_width(void) { return video_width; }
EXPORT(web_height) unsigned web_height(void) { return video_height; }
EXPORT(web_pitch) unsigned web_pitch(void) { return video_pitch; }
EXPORT(web_audio) const int16_t *web_audio(void) { return audio_data; }
EXPORT(web_audio_frames) unsigned web_audio_frames(void) { return audio_frames; }
