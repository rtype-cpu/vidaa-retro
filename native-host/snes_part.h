/* The SNES-specific part of the host program: the games zip, the game list, battery saves and save
 * states. Included by host.c when it is built with -DHOST_SNES, after the picture, sound and control
 * code it relies on.
 *
 * The games live in one zip (<folder>/snes.zip, made on the PC by snes-native/make_games_zip.py).
 * Built with -DHOST_NES as well, the same code is the NES program: nes.zip, made by nes-native/make_games_zip.py.
 * Only its contents list is read at start; a game is decompressed into memory when it is chosen.
 * Per game, in <folder>/save/: <name>.srm (the cartridge's battery memory) and <name>.state (one save
 * state). <folder>/recent.txt remembers the last games played.
 */
#include "miniz.h"

#ifdef HOST_NES
#define MENU_TITLE "NINTENDO NES"
#define MENU_HELP2 "In a game, Select with: Start list  X/Y/Z/C/A looks  B reset  L/R state"
#else
#define MENU_TITLE "SUPER NINTENDO"
#define MENU_HELP2 "In a game, Select with: Start list  Y filter  L/R state   Z = SNES Select"
#endif
#define MENU_HELP1 "B/C/Start play   Left/Right page   L/R next letter"
#include "menu_part.h"
#define snes_folder list_folder
static FILE *zip_file;
static void *rom;
static char rom_base[400];
static int game_loaded;
static uint32_t sram_sum;

static unsigned le16(const unsigned char *p) { return p[0] | (p[1] << 8); }
static unsigned le32(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24); }

static int by_show(const void *a, const void *b)
{
   return strcasecmp(((const struct entry *)a)->show, ((const struct entry *)b)->show);
}

/* What the list shows for a file name: no folder, no extension; "(USA)" dropped; for a translation the
 * Japanese release tag is replaced by [EN ...] carrying the translation's version and author. */
static char *show_name(const char *name)
{
   char text[400], *dot, *cut;
   const char *base = strrchr(name, '/');
   base = base ? base + 1 : name;
   snprintf(text, sizeof(text), "%s", base);
   dot = strrchr(text, '.');
   if (dot) *dot = 0;
#ifdef HOST_NES
   /* NES translation names come in several styles ("(J) [T+Eng1.0_Who]", "(Japan) v1.0 Who", "[T+Eng_Who]"):
    * everything from the release tag or the translation tag on is replaced by [EN]. */
   if (!strncmp(name, "Translations/", 13))
   {
      static const char *marks[] = { " (J)", " (Japan)", " [T", " T+Eng", " (Rev" };
      unsigned m;
      char *first = NULL;
      for (m = 0; m < sizeof(marks) / sizeof(marks[0]); m++)
      {
         cut = strstr(text, marks[m]);
         if (cut && (!first || cut < first)) first = cut;
      }
      if (first) *first = 0;
      snprintf(text + strlen(text), sizeof(text) - strlen(text), " [EN]");
   }
   else
#endif
   if (!strncmp(name, "Translations/", 13))
   {
      char tail[200] = "";
      cut = strstr(text, " (J)");
      if (cut)
      {
         char *eng = strstr(cut, "Eng ");
         if (eng) snprintf(tail, sizeof(tail), " %s", eng + 4);
         *cut = 0;
      }
      snprintf(text + strlen(text), sizeof(text) - strlen(text), " [EN%s]", tail);
   }
   else if ((cut = strstr(text, " (USA)")) != NULL)
      memmove(cut, cut + 6, strlen(cut + 6) + 1);
   return strdup(text);
}

static int zip_open(void)
{
   char path[600];
   unsigned char tail[65557 > 70000 ? 1 : 66000], *dir;
   long size, got, at;
   unsigned count, dir_size, dir_at, i, pos = 0;
#ifdef HOST_NES
   snprintf(path, sizeof(path), "%s/nes.zip", snes_folder);
#else
   snprintf(path, sizeof(path), "%s/snes.zip", snes_folder);
#endif
   zip_file = fopen(path, "rb");
   if (!zip_file) { printf("games: cannot open %s\n", path); return 0; }
   fseek(zip_file, 0, SEEK_END);
   size = ftell(zip_file);
   got = size < (long)sizeof(tail) ? size : (long)sizeof(tail);
   fseek(zip_file, size - got, SEEK_SET);
   if ((long)fread(tail, 1, (size_t)got, zip_file) != got) return 0;
   for (at = got - 22; at >= 0 && le32(tail + at) != 0x06054b50; at--)
      ;
   if (at < 0) { printf("games: %s is not a zip\n", path); return 0; }
   count = le16(tail + at + 10);
   dir_size = le32(tail + at + 12);
   dir_at = le32(tail + at + 16);
   dir = malloc(dir_size);
   games = calloc(count ? count : 1, sizeof(*games));
   if (!dir || !games) return 0;
   fseek(zip_file, (long)dir_at, SEEK_SET);
   if (fread(dir, 1, dir_size, zip_file) != dir_size) return 0;
   for (i = 0; i < count && pos + 46 <= dir_size && le32(dir + pos) == 0x02014b50; i++)
   {
      unsigned name_len = le16(dir + pos + 28), extra = le16(dir + pos + 30), comment = le16(dir + pos + 32);
      struct entry *e = &games[game_count];
      if (name_len && dir[pos + 46 + name_len - 1] != '/')
      {
         e->name = malloc(name_len + 1);
         memcpy(e->name, dir + pos + 46, name_len);
         e->name[name_len] = 0;
         e->method = le16(dir + pos + 10);
         e->csize = le32(dir + pos + 20);
         e->usize = le32(dir + pos + 24);
         e->offset = le32(dir + pos + 42);
         e->show = show_name(e->name);
         game_count++;
      }
      pos += 46 + name_len + extra + comment;
   }
   free(dir);
   qsort(games, (size_t)game_count, sizeof(*games), by_show);
   printf("games: %d in %s\n", game_count, path);
   return game_count > 0;
}

/* Decompresses one game into memory. Returns its size, or 0. */
static size_t zip_load(int index, void **data)
{
   struct entry *e = &games[index];
   unsigned char head[30];
   void *packed, *out;
   size_t n = 0;
   if (fseek(zip_file, (long)e->offset, SEEK_SET) != 0 || fread(head, 1, 30, zip_file) != 30 || le32(head) != 0x04034b50)
      return 0;
   fseek(zip_file, (long)(le16(head + 26) + le16(head + 28)), SEEK_CUR);
   packed = malloc(e->csize ? e->csize : 1);
   out = malloc(e->usize ? e->usize : 1);
   if (packed && out && fread(packed, 1, e->csize, zip_file) == e->csize)
   {
      if (e->method == 0 && e->csize == e->usize) { memcpy(out, packed, e->usize); n = e->usize; }
      else if (e->method == 8)
      {
         n = tinfl_decompress_mem_to_mem(out, e->usize, packed, e->csize, 0);
         if (n == (size_t)-1 || n != e->usize) n = 0;
      }
   }
   free(packed);
   if (!n) { free(out); out = NULL; }
   *data = out;
   return n;
}

/* ---------- saves ---------- */
static void save_path(char *path, size_t room, const char *ext)
{
   snprintf(path, room, "%s/%s.%s", save_dir, rom_base, ext);
}

static uint32_t sum_of(const unsigned char *p, size_t n)
{
   uint32_t s = 2166136261u;
   size_t i;
   for (i = 0; i < n; i++) s = (s ^ p[i]) * 16777619u;
   return s;
}

static void sram_load(void)
{
   size_t size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
   void *mem = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
   char path[900];
   FILE *f;
   if (!size || !mem) { sram_sum = 0; return; }
   save_path(path, sizeof(path), "srm");
   f = fopen(path, "rb");
   if (f)
   {
      size_t got = fread(mem, 1, size, f);
      fclose(f);
      printf("battery save loaded: %u of %u bytes\n", (unsigned)got, (unsigned)size);
   }
   sram_sum = sum_of(mem, size);
}

/* Writes the battery memory if it has changed since it was last written or loaded. */
static void sram_save(void)
{
   size_t size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
   const unsigned char *mem = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
   char path[900], temp[910];
   uint32_t s;
   FILE *f;
   if (!size || !mem) return;
   s = sum_of(mem, size);
   if (s == sram_sum) return;
   save_path(path, sizeof(path), "srm");
   snprintf(temp, sizeof(temp), "%s.new", path);
   f = fopen(temp, "wb");
   if (!f) { printf("battery save: cannot write %s\n", temp); return; }
   if (fwrite(mem, 1, size, f) == size && fclose(f) == 0 && rename(temp, path) == 0)
   {
      sram_sum = s;
      printf("battery save written (%u bytes)\n", (unsigned)size);
   }
}

static void state_save(void)
{
   size_t size = retro_serialize_size();
   void *buf = size ? malloc(size) : NULL;
   char path[900], temp[910];
   FILE *f;
   if (!buf || !retro_serialize(buf, size)) { printf("save state: not available\n"); free(buf); return; }
   save_path(path, sizeof(path), "state");
   snprintf(temp, sizeof(temp), "%s.new", path);
   f = fopen(temp, "wb");
   if (f && fwrite(buf, 1, size, f) == size && fclose(f) == 0 && rename(temp, path) == 0)
      printf("state saved (%u bytes)\n", (unsigned)size);
   else
      printf("save state: cannot write %s\n", temp);
   free(buf);
}

static void state_load(void)
{
   char path[900];
   size_t size = retro_serialize_size(), got;
   void *buf = size ? malloc(size) : NULL;
   FILE *f;
   save_path(path, sizeof(path), "state");
   f = fopen(path, "rb");
   if (!f || !buf) { printf("load state: none saved for this game\n"); if (f) fclose(f); free(buf); return; }
   got = fread(buf, 1, size, f);
   fclose(f);
   printf("state %s (%u bytes)\n", retro_unserialize(buf, got) ? "loaded" : "was not accepted", (unsigned)got);
   free(buf);
}

/* ---------- starting and stopping a game ---------- */
static int game_start(int index, int with_sound)
{
   static struct retro_game_info info;
   struct retro_system_av_info av;
   const char *base = strrchr(games[index].name, '/');
   char *dot;
   size_t size = zip_load(index, &rom);
   if (!size) { printf("could not read %s from the zip\n", games[index].name); return 0; }
   base = base ? base + 1 : games[index].name;
   snprintf(rom_base, sizeof(rom_base), "%s", base);
   dot = strrchr(rom_base, '.');
   if (dot) *dot = 0;
#ifdef HOST_NES
   {
      /* FCEUmm only takes a game from memory through the "extended game info" request (answered in
       * on_environment); given only a path it tries to open that file. */
      static struct retro_game_info_ext ext;
      static char ext_kind[16];
      const char *kind = strrchr(base, '.');
      unsigned k;
      snprintf(ext_kind, sizeof(ext_kind), "%s", kind ? kind + 1 : "nes");
      for (k = 0; ext_kind[k]; k++) ext_kind[k] = (char)tolower((unsigned char)ext_kind[k]);
      memset(&ext, 0, sizeof(ext));
      ext.archive_file = games[index].name;
      ext.dir = snes_folder;
      ext.name = rom_base;
      ext.ext = ext_kind;
      ext.data = rom;
      ext.size = size;
      ext.file_in_archive = true;
      ext.persistent_data = true;
      nes_info_ext = &ext;
   }
#endif
   memset(&info, 0, sizeof(info));
   info.path = base;
   info.data = rom;
   info.size = size;
   if (!retro_load_game(&info))
   {
      printf("the game was not accepted: %s\n", games[index].name);
      free(rom);
      rom = NULL;
      return 0;
   }
   game_loaded = 1;
   memset(&av, 0, sizeof(av));
   retro_get_system_av_info(&av);
   printf("playing %s (%u bytes), %.2f frames a second, sound %.0f Hz\n", games[index].name, (unsigned)size, av.timing.fps,
          av.timing.sample_rate);
   if (with_sound && !snd.pcm)
   {
      sound_rate = (int)(av.timing.sample_rate + 0.5);
      if (!sound_open()) printf("sound: not available, continuing without\n");
   }
   snd.on = with_sound && snd.pcm != NULL;
   retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
   sram_load();
   recent_add(index);
   return 1;
}

static void game_stop(void)
{
   if (!game_loaded) return;
   snd.on = 0;
   sram_save();
   retro_unload_game();
   free(rom);
   rom = NULL;
   game_loaded = 0;
   picture = NULL;
}

/* Called once a frame while a game runs. */
static void game_tasks(int frame)
{
   if (state_save_asked) { state_save_asked = 0; state_save(); }
   if (state_load_asked) { state_load_asked = 0; state_load(); }
   if (frame % 300 == 299) sram_save();
}

static int first_game(void)
{
   int i;
   for (i = 0; i < game_count; i++)
#ifdef HOST_NES
      if (!strcmp(games[i].show, "Super Mario Bros. 3 (Rev 1)")) return i;
#else
      if (!strncmp(games[i].show, "Super Mario World", 17)) return i;
#endif
   return 0;
}
