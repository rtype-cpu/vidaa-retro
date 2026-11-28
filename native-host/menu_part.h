/* The game list shared by every program that has one: the picture of the list, moving through it, and the
 * recently-played lines at its top. Included by snes_part.h (games inside one zip) and list_part.h (games
 * as files in folders). The includer defines MENU_TITLE, MENU_HELP1 and MENU_HELP2 first and fills
 * games[] and game_count. */
#include "font.h"

#define MENU_W 720
#define MENU_H 540
#define LINE_H 24
#define MENU_COLS (MENU_W / FONT_W)
#define LIST_ROWS 18
#define RECENT_MAX 8
#define RGB(r, g, b) (uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))

struct entry { char *name, *show; unsigned method, csize, usize, offset; };
static struct entry *games;
static int game_count, recent[RECENT_MAX], recent_count;
static char list_folder[512];             /* the program's folder (argv[1]) */
static uint16_t menu_px[MENU_W * MENU_H];

/* ---------- recently played ---------- */
static void recent_path(char *path, size_t room) { snprintf(path, room, "%s/recent.txt", list_folder); }

static void recent_read(void)
{
   char path[600], line[512];
   FILE *f;
   recent_path(path, sizeof(path));
   f = fopen(path, "r");
   recent_count = 0;
   if (!f) return;
   while (recent_count < RECENT_MAX && fgets(line, sizeof(line), f))
   {
      int i;
      line[strcspn(line, "\r\n")] = 0;
      for (i = 0; i < game_count; i++)
         if (!strcmp(games[i].name, line)) { recent[recent_count++] = i; break; }
   }
   fclose(f);
}

static void recent_add(int index)
{
   char path[600];
   int i, n = 0, next[RECENT_MAX];
   FILE *f;
   next[n++] = index;
   for (i = 0; i < recent_count && n < RECENT_MAX; i++)
      if (recent[i] != index) next[n++] = recent[i];
   memcpy(recent, next, sizeof(next));
   recent_count = n;
   recent_path(path, sizeof(path));
   f = fopen(path, "w");
   if (!f) return;
   for (i = 0; i < recent_count; i++) fprintf(f, "%s\n", games[recent[i]].name);
   fclose(f);
}

/* ---------- the game list ---------- */
static void menu_fill(int x, int y, int w, int h, uint16_t c)
{
   int i, j;
   for (j = y; j < y + h && j < MENU_H; j++)
      for (i = x; i < x + w && i < MENU_W; i++)
         menu_px[j * MENU_W + i] = c;
}

static void menu_text(int x, int y, const char *s, int max, uint16_t fg, uint16_t bg)
{
   int n, i, j;
   unsigned fr = fg >> 11, fgn = (fg >> 5) & 63, fb = fg & 31, br = bg >> 11, bgn = (bg >> 5) & 63, bb = bg & 31;
   for (n = 0; s[n] && n < max; n++)
   {
      int ch = (unsigned char)s[n];
      const unsigned char *g;
      if (n == max - 1 && s[n + 1]) ch = '~';        /* cut short */
      if (ch < 32 || ch > 126) ch = '?';
      g = font_bits[ch - 32];
      for (j = 0; j < FONT_H && y + j < MENU_H; j++)
         for (i = 0; i < FONT_W && x + i < MENU_W; i++)
         {
            unsigned a = g[j * FONT_W + i];
            if (a)
               menu_px[(y + j) * MENU_W + x + i] = (uint16_t)((((fr * a + br * (255 - a)) / 255) << 11) |
                                                              (((fgn * a + bgn * (255 - a)) / 255) << 5) |
                                                              ((fb * a + bb * (255 - a)) / 255));
         }
      x += FONT_W;
   }
}

static int row_game(int row) { return row < recent_count ? recent[row] : row - recent_count; }

static void menu_draw(int cursor, int top)
{
   const uint16_t back = RGB(10, 14, 34), bar = RGB(40, 90, 200), text = RGB(225, 228, 235), dim = RGB(130, 140, 165),
                  head = RGB(255, 205, 80);
   char line[128];
   int total = recent_count + game_count, r;
   menu_fill(0, 0, MENU_W, MENU_H, back);
   menu_text(12, 6, MENU_TITLE, 30, head, back);
   snprintf(line, sizeof(line), "%d of %d", cursor + 1, total);
   menu_text(MENU_W - 12 - (int)strlen(line) * FONT_W, 6, line, 20, dim, back);
   menu_fill(12, 6 + LINE_H + 2, MENU_W - 24, 2, dim);
   for (r = 0; r < LIST_ROWS && top + r < total; r++)
   {
      int row = top + r, y = 2 * LINE_H + r * LINE_H;
      uint16_t bg = row == cursor ? bar : back;
      if (row == cursor) menu_fill(6, y - 1, MENU_W - 12, LINE_H, bar);
      if (row < recent_count) menu_text(12, y, "*", 1, head, bg);
      menu_text(12 + 2 * FONT_W, y, games[row_game(row)].show, MENU_COLS - 4, row == cursor ? RGB(255, 255, 255) : text, bg);
   }
   menu_fill(12, MENU_H - 2 * LINE_H - 6, MENU_W - 24, 2, dim);
   menu_text(12, MENU_H - 2 * LINE_H, MENU_HELP1, MENU_COLS - 2, dim, back);
   menu_text(12, MENU_H - LINE_H, MENU_HELP2, MENU_COLS - 2, dim, back);
}

static IDirectFBWindow *window;          /* the 1080p window, when 4K mode is not in use */
static int visible, menu_showing;

/* Shows the list and returns the chosen game, or -1 to leave the program. */
static int menu_run(void)
{
   static int cursor, top;
   uint32_t held = ~0u, was = ~0u;
   double repeat_at = 0;
   int total = recent_count + game_count, tick = 0, dirty = 1, armed = 0;
   menu_showing = 1;
   menu_asked = 0;
   if (cursor >= total) cursor = 0;
   for (;;)
   {
      uint32_t bits, pressed;
      double t = now();
      int move = 0;
      if (stop_asked || leave_asked) { menu_showing = 0; return -1; }
      if (tick == 150 && getenv("HOST_LIST_PICK"))   /* for tests: choose a row by itself after 2.5 s */
      {
         int row = atoi(getenv("HOST_LIST_PICK"));
         menu_showing = 0;
         return row_game(row < 0 || row >= total ? 0 : row);
      }
      if (tick % 30 == 0) controls_open(1, 0);
      bits = controls_read((unsigned)tick);
      /* a leave request made by this very read (Mode + Start on pads where Start is also "play") must
       * win over the Start press that came with it */
      if (stop_asked || leave_asked) { menu_showing = 0; return -1; }
      if (menu_asked) { menu_asked = 0; if (armed) { menu_showing = 0; return -1; } }
      if (!armed) { if (!bits) armed = 1; was = held = bits; bits = 0; }   /* wait for all buttons to be let go */
      pressed = bits & ~was;
      was = bits;
      /* up, down, left, right repeat while held */
      if (bits & (BIT(UP) | BIT(DOWN) | BIT(LEFT) | BIT(RIGHT)))
      {
         if (pressed & (BIT(UP) | BIT(DOWN) | BIT(LEFT) | BIT(RIGHT))) { held = bits; repeat_at = t + 0.35; move = 1; }
         else if (t >= repeat_at) { repeat_at = t + 0.07; move = 1; }
         if (move)
         {
            if (bits & BIT(UP)) cursor--;
            if (bits & BIT(DOWN)) cursor++;
            if (bits & BIT(LEFT)) cursor -= LIST_ROWS;
            if (bits & BIT(RIGHT)) cursor += LIST_ROWS;
         }
      }
      if (pressed & (BIT(L) | BIT(R)))
      {
         /* next or previous first letter, within the full list */
         int row = cursor < recent_count ? recent_count : cursor, dir = (pressed & BIT(R)) ? 1 : -1;
         int c0 = toupper((unsigned char)games[row_game(row)].show[0]);
         while (row + dir >= recent_count && row + dir < total &&
                toupper((unsigned char)games[row_game(row + dir)].show[0]) == c0)
            row += dir;
         if (row + dir >= recent_count && row + dir < total) row += dir;
         if (dir < 0)
         {
            c0 = toupper((unsigned char)games[row_game(row)].show[0]);
            while (row - 1 >= recent_count && toupper((unsigned char)games[row_game(row - 1)].show[0]) == c0) row--;
         }
         cursor = row;
         move = 1;
      }
      if (move)
      {
         if (cursor < 0) cursor = 0;
         if (cursor > total - 1) cursor = total - 1;
         if (cursor < top) top = cursor;
         if (cursor >= top + LIST_ROWS) top = cursor - LIST_ROWS + 1;
         dirty = 1;
      }
      if (pressed & (BIT(B) | BIT(A) | BIT(START)))
      {
         menu_showing = 0;
         return row_game(cursor);
      }
      if (dirty || tick % 30 == 0)
      {
         int shown_now;
         if (dirty) menu_draw(cursor, top);
         dirty = 0;
         picture = menu_px;
         width = MENU_W;
         height = MENU_H;
         pitch = MENU_W * 2;
         show_offer();
         pthread_mutex_lock(&show_lock);
         shown_now = shown;
         if (show_failed) { pthread_mutex_unlock(&show_lock); menu_showing = 0; return -1; }
         pthread_mutex_unlock(&show_lock);
         if (!visible && shown_now >= 1)
         {
            if (window) { window->SetOpacity(window, 0xff); window->RaiseToTop(window); }
            visible = 1;
            pthread_mutex_lock(&show_lock);
            show_visible = 1;
            pthread_mutex_unlock(&show_lock);
         }
      }
      tick++;
      usleep(16000);
   }
}
