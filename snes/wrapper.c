/* Small web interface around the libretro snes9x2005 core.
 * The core's callbacks stay inside WebAssembly, so JavaScript only calls the web_* functions. */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <libretro.h>

#define EXPORT(name) __attribute__((export_name(#name)))
#define AUDIO_MAX_FRAMES 4096

static const uint8_t *video_data;
static unsigned video_width = 256, video_height = 224, video_pitch;
static int16_t audio_data[AUDIO_MAX_FRAMES * 2];
static unsigned audio_frames;
static uint32_t pad;
static uint8_t *rom;
static int draw_this_frame = 1;

static bool on_environment(unsigned cmd, void *data)
{
   switch (cmd)
   {
      case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
         /* bit 0: draw the picture, bit 1: make sound */
         *(int *)data = (draw_this_frame ? 1 : 0) | 2;
         return true;
      case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
         return *(const enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_RGB565;
      case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
         return true;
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

EXPORT(web_rom_alloc) uint8_t *web_rom_alloc(unsigned size)
{
   free(rom);
   rom = malloc(size);
   return rom;
}

EXPORT(web_load) int web_load(unsigned size)
{
   struct retro_game_info game;
   memset(&game, 0, sizeof(game));
   game.data = rom;
   game.size = size;
   return retro_load_game(&game);
}

/* Runs one frame with the given buttons held. draw = 0 skips the picture to save time. */
EXPORT(web_run) void web_run(unsigned buttons, int draw)
{
   pad = buttons;
   draw_this_frame = draw;
   audio_frames = 0;
   retro_run();
}

EXPORT(web_video) const uint8_t *web_video(void) { return video_data; }
EXPORT(web_width) unsigned web_width(void) { return video_width; }
EXPORT(web_height) unsigned web_height(void) { return video_height; }
EXPORT(web_pitch) unsigned web_pitch(void) { return video_pitch; }
EXPORT(web_audio) const int16_t *web_audio(void) { return audio_data; }
EXPORT(web_audio_frames) unsigned web_audio_frames(void) { return audio_frames; }
EXPORT(web_ram) void *web_ram(void) { return retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM); }
EXPORT(web_save) void *web_save(void) { return retro_get_memory_data(RETRO_MEMORY_SAVE_RAM); }
EXPORT(web_save_size) unsigned web_save_size(void) { return (unsigned)retro_get_memory_size(RETRO_MEMORY_SAVE_RAM); }
