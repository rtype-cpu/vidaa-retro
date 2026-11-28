/* The game list for systems whose games are large files on the TV (discs, arcade sets), built with
 * -DHOST_LIST. PlayStation: <folder>/games/. Dreamcast and Naomi (with -DHOST_GL): <folder>/dreamcast/
 * and <folder>/naomi/, shown together in one list.
 *
 * These emulators are not asked to change game while running. Instead the program runs twice:
 *   1. started normally, it finds games, shows the list, puts the screen back, and starts itself
 *      again with the chosen file in the environment (HOST_GAME);
 *   2. that run plays the one game exactly as the single-game program always did. When the player
 *      leaves (Mode + Start, or Back on the remote) it starts itself again without HOST_GAME, which
 *      is the list. Leaving the list ends the program.
 * The process number stays the same throughout, so whatever started the program still sees it running.
 * A folder with none of the list folders behaves as before (game.chd, or game/game.gdi and game.txt).
 */
#include <dirent.h>

#ifdef HOST_GL
#define MENU_TITLE "DREAMCAST + NAOMI"
#define MENU_HELP2 "In a game: Select+Start comes back to this list"
#else
#define MENU_TITLE "PLAYSTATION"
#define MENU_HELP2 "In a game: Select+Start comes back to this list   Select+Y filter"
#endif
#define MENU_HELP1 "A/B/Start play   Left/Right page   Select+Start leave"
#include "menu_part.h"

static int listing;                       /* this run only shows the list */
static const char *list_choice;           /* the game picked, relative to the folder */

static const struct { const char *dir, *kinds; int arcade; } list_roots[] = {
#ifdef HOST_GL
   { "dreamcast", ".gdi.chd.cdi.cue.", 0 },
   { "naomi", ".zip.", 1 },
#else
   { "games", ".chd.cue.pbp.m3u.", 0 },
#endif
};

/* Arcade sets that are system files, not games. */
static const char *list_not_games[] = { "naomi", "naomi2", "naomigd", "awbios", "hod2bios", "f355dlx", "f355bios", "airlbios" };

static int list_wanted(const char *name, const char *kinds)
{
   char want[20];
   const char *dot = strrchr(name, '.');
   unsigned i;
   if (!dot || strlen(dot) > 8) return 0;
   for (i = 0; dot[i]; i++) want[i] = (char)tolower((unsigned char)dot[i]);
   want[i++] = '.';
   want[i] = 0;
   return strstr(kinds, want) != NULL;
}

/* For an arcade set, the line "<set>=<name to show>" in <root>/names.txt, if there is one. */
static char *list_arcade_name(const char *root, const char *set)
{
   char path[700], line[300];
   size_t n = strlen(set);
   FILE *f;
   char *found = NULL;
   snprintf(path, sizeof(path), "%s/%s/names.txt", list_folder, root);
   f = fopen(path, "r");
   if (!f) return NULL;
   while (!found && fgets(line, sizeof(line), f))
   {
      line[strcspn(line, "\r\n")] = 0;
      if (!strncasecmp(line, set, n) && line[n] == '=' && line[n + 1]) found = strdup(line + n + 1);
   }
   fclose(f);
   return found;
}

static void list_add(const char *rel, const char *shown, int arcade)
{
   static int room;
   char text[400], *cut;
   if (game_count == room)
   {
      room = room ? room * 2 : 64;
      games = realloc(games, (size_t)room * sizeof(*games));
      if (!games) { game_count = room = 0; return; }
   }
   snprintf(text, sizeof(text), "%s", shown);
   if ((cut = strstr(text, " (USA)")) != NULL) memmove(cut, cut + 6, strlen(cut + 6) + 1);
   if (arcade) snprintf(text + strlen(text), sizeof(text) - strlen(text), "  [arcade]");
   memset(&games[game_count], 0, sizeof(*games));
   games[game_count].name = strdup(rel);
   games[game_count].show = strdup(text);
   game_count++;
}

static int list_by_show(const void *a, const void *b)
{
   return strcasecmp(((const struct entry *)a)->show, ((const struct entry *)b)->show);
}

/* Looks in each list folder: game files directly inside it, and one level of sub-folders (a disc that
 * is several files, such as a GDI, lives in a folder of its own and is shown by the folder's name). */
static int list_open(void)
{
   unsigned r, k;
   for (r = 0; r < sizeof(list_roots) / sizeof(list_roots[0]); r++)
   {
      char dir[700];
      struct dirent *e;
      DIR *d;
      snprintf(dir, sizeof(dir), "%s/%s", list_folder, list_roots[r].dir);
      d = opendir(dir);
      if (!d) continue;
      while ((e = readdir(d)) != NULL)
      {
         char path[1000], rel[700], shown[300], *dot;
         struct stat st;
         if (e->d_name[0] == '.') continue;
         snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
         if (stat(path, &st) != 0) continue;
         if (S_ISDIR(st.st_mode))
         {
            struct dirent *e2;
            DIR *d2 = opendir(path);
            int found = 0;
            if (!d2) continue;
            while ((e2 = readdir(d2)) != NULL)
            {
               if (e2->d_name[0] == '.' || !list_wanted(e2->d_name, list_roots[r].kinds)) continue;
               snprintf(rel, sizeof(rel), "%s/%s/%s", list_roots[r].dir, e->d_name, e2->d_name);
               if (!found) snprintf(shown, sizeof(shown), "%s", e->d_name);
               else
               {
                  snprintf(shown, sizeof(shown), "%.150s (%.120s", e->d_name, e2->d_name);
                  if ((dot = strrchr(shown, '.')) != NULL) *dot = 0;
                  snprintf(shown + strlen(shown), sizeof(shown) - strlen(shown), ")");
               }
               list_add(rel, shown, list_roots[r].arcade);
               found++;
            }
            closedir(d2);
            continue;
         }
         if (!S_ISREG(st.st_mode) || !list_wanted(e->d_name, list_roots[r].kinds)) continue;
         snprintf(shown, sizeof(shown), "%s", e->d_name);
         if ((dot = strrchr(shown, '.')) != NULL) *dot = 0;
         if (list_roots[r].arcade)
         {
            char *nice;
            for (k = 0; k < sizeof(list_not_games) / sizeof(list_not_games[0]); k++)
               if (!strcasecmp(shown, list_not_games[k])) break;
            if (k < sizeof(list_not_games) / sizeof(list_not_games[0])) continue;
            nice = list_arcade_name(list_roots[r].dir, shown);
            if (nice) { snprintf(shown, sizeof(shown), "%s", nice); free(nice); }
         }
         snprintf(rel, sizeof(rel), "%s/%s", list_roots[r].dir, e->d_name);
         list_add(rel, shown, list_roots[r].arcade);
      }
      closedir(d);
   }
   if (game_count) qsort(games, (size_t)game_count, sizeof(*games), list_by_show);
   return game_count;
}

/* Starts this same program again in place (same process number, same arguments). Everything still
 * open is closed first, so nothing of the old screen, GPU or controller hold is carried over. */
static void relaunch(char **argv)
{
   int fd;
   fflush(stdout);
   fflush(stderr);
   for (fd = 3; fd < 1024; fd++) close(fd);
   execv("/proc/self/exe", argv);
   printf("could not start again: %s\n", strerror(errno));
}
