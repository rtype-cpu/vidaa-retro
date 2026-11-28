/* Small web interface straight onto the Geolith core, set up as a Neo Geo AES (home console).
 * Follows the start-up order in Geolith's own libretro.c. CD support is left out. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "geo.h"
#include "geo_lspc.h"
#include "geo_mixer.h"
#include "geo_neo.h"

#define EXPORT(name) __attribute__((export_name(#name)))

static uint32_t *video;
static int16_t *audio;
static unsigned audio_frames;
static unsigned pad;
static char message[256];

/* pad bits: 0 up, 1 down, 2 left, 3 right, 4 A, 5 B, 6 C, 7 D, 8 start, 9 select */
static unsigned read_joystick(unsigned port)
{
   unsigned b = 0xff;
   if (port != 0)
      return b;
   b &= ~(pad & 0xff);                       /* the hardware reads pressed as 0 */
   if (!(b & 0x01) && !(b & 0x02)) b |= 0x03;
   if (!(b & 0x04) && !(b & 0x08)) b |= 0x0c;
   return b;
}
static unsigned read_nothing(unsigned port) { (void)port; return 0xff; }
static unsigned read_status_a(void) { return 0x07; }
static unsigned read_status_b(void)
{
   unsigned s = 0x0f;
   if (pad & 0x200) s &= 0x0d;               /* player 1 select */
   if (pad & 0x100) s &= 0x0e;               /* player 1 start */
   return s;
}
static unsigned read_system_type(void) { return 0xc0; }
static unsigned read_dip_switches(void) { return 0xff; }

static void on_audio(size_t samples) { audio_frames = (unsigned)(samples >> 1); }

static void on_log(int level, const char *format, ...)
{
   va_list args;
   if (level != GEO_LOG_ERR)
      return;
   va_start(args, format);
   vsnprintf(message, sizeof(message), format, args);
   va_end(args);
}

EXPORT(web_alloc) void *web_alloc(unsigned size) { return malloc(size); }
EXPORT(web_message) const char *web_message(void) { return message; }

/* The BIOS zip and .neo data must stay allocated: the core keeps pointers into the game data. */
EXPORT(web_load) int web_load(void *bios, unsigned bios_size, void *game, unsigned game_size)
{
   geo_log_set_callback(on_log);

   video = calloc(LSPC_WIDTH * LSPC_SCANLINES, sizeof(uint32_t));
   audio = calloc(4096, sizeof(int16_t));
   geo_lspc_set_buffer(video);
   geo_mixer_set_buffer(audio);
   geo_mixer_set_callback(on_audio);
   geo_mixer_init();
   geo_mixer_set_raw(1);                     /* the page resamples the sound itself */

   geo_set_region(REGION_US);
   geo_set_system(SYSTEM_AES);
   geo_init();
   geo_lspc_set_palette(0);

   if (!geo_bios_load_mem(bios, bios_size))
      return 0;
   if (!geo_neo_load(game, game_size))
      return 0;

   geo_input_set_callback(0, read_joystick);
   geo_input_set_callback(1, read_nothing);
   geo_input_sys_set_callback(0, read_status_a);
   geo_input_sys_set_callback(1, read_status_b);
   geo_input_sys_set_callback(2, read_system_type);
   geo_input_sys_set_callback(3, read_dip_switches);
   geo_reset(1);
   return 1;
}

/* Runs one frame with the given buttons held. draw = 0 skips the picture to save time. */
EXPORT(web_run) void web_run(unsigned buttons, int draw)
{
   pad = buttons;
   audio_frames = 0;
   geo_lspc_set_skip_render(draw ? 0 : 1);
   geo_exec();
}

/* Work RAM, so the page can tell whether a game is being played. */
EXPORT(web_ram) const void *web_ram(void) { size_t size; return geo_mem_ptr(GEO_MEMTYPE_MAINRAM, &size); }

/* Visible picture: 304 x 224 inside a 320 pixel wide buffer, 0xAARRGGBB. */
EXPORT(web_video) const uint32_t *web_video(void) { return video + LSPC_WIDTH * 16 + 8; }
EXPORT(web_audio) const int16_t *web_audio(void) { return audio; }
EXPORT(web_audio_frames) unsigned web_audio_frames(void) { return audio_frames; }
