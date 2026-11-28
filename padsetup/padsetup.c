/* padsetup: teaches the programs of vidaa-retro a game controller they do not know.
 *
 * The programs' button layouts are written for a six-button pad (the 8BitDo M30): A B C along the
 * bottom, X Y Z above them, two shoulder buttons, Start and Select. This program asks you to press, on
 * your own controller, the control you want for each of those, and saves the answers in
 * /APPS/vidaa-retro/pad.txt. The emulators, Doom and GZDoom read that file when they start and use it
 * for the controller of that name; every other controller keeps the built-in layout.
 *
 *   padsetup            the on-screen set-up
 *   padsetup remove     forget the saved layout (the built-in ones are used again) and leave
 *   padsetup show       print the saved layout and the controllers found, and leave (nothing on screen)
 *
 * On screen: press any button on the controller to begin. For each control, press what you want for
 * it; wait 8 seconds to leave one out. Back on the TV's remote leaves without saving, and so does
 * pressing Back five times quickly at any time.
 *
 * Built on SDL2 with the sdl2-vidaa drivers for the picture only. The controller is read directly
 * from the Linux input device, because what has to be saved is exactly what the device sends.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <linux/input.h>
#include "SDL.h"
#include "../native-host/font.h"

#define FILE_PATH "/APPS/vidaa-retro/pad.txt"
#define SKIP_AFTER 8.0

/* `name` is what the saved file calls the control; `label`, where given, is what the screen calls it.
 * The shortcut button is MODE in the file (the M30 marks it Mode) and Select on screen, because that
 * is what most controllers mark it. */
static struct { const char *name, *what; int x, y, w, h; const char *label; } role[] = {
    /* the picture is drawn on a 100 x 44 grid */
    { "UP", "direction pad, up", 16, 12, 6, 7 },
    { "DOWN", "direction pad, down", 16, 26, 6, 7 },
    { "LEFT", "direction pad, left", 9, 19, 7, 7 },
    { "RIGHT", "direction pad, right", 22, 19, 7, 7 },
    { "A", "bottom row, left: fire, jump, confirm in most games", 62, 24, 7, 7 },
    { "B", "bottom row, middle", 72, 21, 7, 7 },
    { "C", "bottom row, right", 82, 18, 7, 7 },
    { "X", "top row, left", 60, 13, 7, 7 },
    { "Y", "top row, middle", 70, 10, 7, 7 },
    { "Z", "top row, right (the console's Select on the Nintendo systems)", 80, 7, 7, 7 },
    { "L", "left shoulder", 8, 1, 18, 5 },
    { "R", "right shoulder", 74, 1, 18, 5 },
    { "START", "Start", 44, 16, 12, 5 },
    { "MODE", "the shortcut button: Select + Start leaves a game (marked Mode on some pads)", 44, 26, 12, 5, "SELECT" },
};
#define ROLES ((int)(sizeof(role) / sizeof(role[0])))
static struct { int set, is_axis, code, sign; } chosen[32];

#define MAX_PADS 8
static struct { int fd, number; char name[128]; int mid[ABS_CNT], half[ABS_CNT], restlow[ABS_CNT], has[ABS_CNT]; } pads[MAX_PADS];
#define LABEL(i) (role[i].label ? role[i].label : role[i].name)
static int npads;

static int has_bit(const unsigned long *bits, int n) { return (bits[n / (8 * sizeof(long))] >> (n % (8 * sizeof(long)))) & 1; }

/* Every input device that could be a game controller: it has joystick or gamepad buttons, and is not
 * one of the TV's own devices (remote, keypad, voice, motion sensors). */
static void pads_open(int grab)
{
    int n;
    for (n = 0; n < 32 && npads < MAX_PADS; n++) {
        char path[32], name[128] = "";
        unsigned long keys[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))], axes[(ABS_MAX + 8 * sizeof(long)) / (8 * sizeof(long))];
        int fd, c, buttons = 0;
        snprintf(path, sizeof(path), "/dev/input/event%d", n);
        fd = open(path, O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;
        memset(keys, 0, sizeof(keys));
        memset(axes, 0, sizeof(axes));
        ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
        ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys);
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(axes)), axes);
        for (c = BTN_JOYSTICK; c < BTN_DIGI; c++) buttons += has_bit(keys, c);
        for (c = BTN_DPAD_UP; c <= BTN_DPAD_RIGHT; c++) buttons += has_bit(keys, c);
        if (!buttons || strstr(name, "MTK") || strstr(name, "VOC") || strstr(name, "uinput") || strstr(name, "Hisense") ||
            strstr(name, "IR Receiver") || strstr(name, "Sensor")) { close(fd); continue; }
        memset(&pads[npads], 0, sizeof(pads[npads]));
        pads[npads].fd = fd;
        pads[npads].number = n;
        snprintf(pads[npads].name, sizeof(pads[npads].name), "%s", name);
        for (c = 0; c < ABS_CNT; c++) {
            struct input_absinfo a;
            if (has_bit(axes, c) && ioctl(fd, EVIOCGABS(c), &a) == 0 && a.maximum > a.minimum) {
                /* Judged as the games judge it: pushed past a quarter of its range from the middle. An axis
                 * that rests at its low end (a trigger) must not count as pushed while resting. The value
                 * the TV reports before the pad has first moved is 0 whatever the axis is, so it cannot be
                 * trusted: sticks, direction pads and hats are taken to rest in the middle, and for any
                 * other axis sitting at its low end the first movement decides (restlow -1 = not known). */
                int centred = c == ABS_X || c == ABS_Y || c == ABS_RX || c == ABS_RY || (c >= ABS_HAT0X && c <= ABS_HAT3Y);
                pads[npads].has[c] = 1;
                pads[npads].mid[c] = (a.minimum + a.maximum) / 2;
                pads[npads].half[c] = (a.maximum - a.minimum) / 4;
                pads[npads].restlow[c] = centred || a.value != a.minimum ? 0 : -1;
            }
        }
        if (grab) ioctl(fd, EVIOCGRAB, 1);          /* so that the TV's own menus do not act on the presses */
        npads++;
    }
}

static void pads_close(void)
{
    while (npads) { npads--; ioctl(pads[npads].fd, EVIOCGRAB, 0); close(pads[npads].fd); }
}

/* What the controller is doing now: fills in one press (a button, or an axis pushed well away from
 * where it rests) and returns 1; returns 0 if nothing new. `held` says whether anything is still down. */
static int keys_down[KEY_CNT], axis_out[ABS_CNT];
static int read_press(int only, int *pad, int *is_axis, int *code, int *sign, int *held)
{
    int i, c, found = 0;
    for (i = 0; i < npads; i++) {
        struct input_event e;
        if (only >= 0 && i != only) { while (read(pads[i].fd, &e, sizeof(e)) == (ssize_t)sizeof(e)) ; continue; }
        while (read(pads[i].fd, &e, sizeof(e)) == (ssize_t)sizeof(e)) {
            if (e.type == EV_KEY && e.code < KEY_CNT && e.value != 2) {
                keys_down[e.code] = e.value;
                if (e.value && !found) { found = 1; *pad = i; *is_axis = 0; *code = e.code; *sign = 0; }
            } else if (e.type == EV_ABS && e.code < ABS_CNT && pads[i].has[e.code]) {
                int off = e.value - pads[i].mid[e.code], out;
                if (pads[i].restlow[e.code] < 0) pads[i].restlow[e.code] = off >= -pads[i].half[e.code] && off <= pads[i].half[e.code] ? 0 : 1;
                out = off > pads[i].half[e.code] ? 1 : off < -pads[i].half[e.code] && !pads[i].restlow[e.code] ? -1 : 0;
                if (out && !axis_out[e.code] && !found) { found = 1; *pad = i; *is_axis = 1; *code = e.code; *sign = out; }
                axis_out[e.code] = out;
            }
        }
    }
    *held = 0;
    for (c = 0; c < KEY_CNT; c++) *held |= keys_down[c];
    for (c = 0; c < ABS_CNT; c++) *held |= axis_out[c] != 0;
    return found;
}

/* Waits for everything on the controller to be let go, but never for long: a control that reads as
 * held for 3 seconds is taken to be one that rests that way, and is forgotten. */
static int leave;                                   /* Back on the remote, or a quit request */
static void events(void);
static double now(void);
static void let_go(int pad)
{
    int press_pad, is_axis, code, sign, held;
    double t0 = now();
    do { events(); read_press(pad, &press_pad, &is_axis, &code, &sign, &held); SDL_Delay(5); } while (held && !leave && now() - t0 < 3.0);
    if (held) { printf("a control still read as held after 3 s; ignored\n"); memset(keys_down, 0, sizeof(keys_down)); memset(axis_out, 0, sizeof(axis_out)); }
}

/* ---- the saved layout ---- */
static int save_layout(const char *name)
{
    FILE *f;
    int i;
    rename(FILE_PATH, FILE_PATH ".before");                /* the previous one is kept beside it */
    f = fopen(FILE_PATH, "w");
    if (!f) return 0;
    fprintf(f, "# Controller layout for the vidaa-retro programs, made by padsetup. Delete this file to go\n"
               "# back to the built-in layouts. k<number> is a button, a<number>- or a<number>+ an axis pushed one way.\n");
    fprintf(f, "name=%s\n", name);
    for (i = 0; i < ROLES; i++) {
        if (!chosen[i].set) continue;
        if (chosen[i].is_axis) fprintf(f, "%s=a%d%c\n", role[i].name, chosen[i].code, chosen[i].sign < 0 ? '-' : '+');
        else fprintf(f, "%s=k%d\n", role[i].name, chosen[i].code);
    }
    fclose(f);
    return 1;
}

static void show_saved(void)
{
    FILE *f = fopen(FILE_PATH, "r");
    char line[256];
    int i;
    if (!f) printf("no saved layout (%s): the built-in layouts are used\n", FILE_PATH);
    else {
        printf("saved layout, %s:\n", FILE_PATH);
        while (fgets(line, sizeof(line), f)) printf("  %s", line);
        fclose(f);
    }
    pads_open(0);
    printf("controllers found: %d\n", npads);
    for (i = 0; i < npads; i++) printf("  event%d \"%s\"\n", pads[i].number, pads[i].name);
    pads_close();
}

/* ---- drawing ---- */
static SDL_Renderer *ren;
static SDL_Texture *font_tex;
static int W, H;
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
static void make_font(void)
{
    static Uint32 px[95 * FONT_W * FONT_H];
    int c, x, y;
    for (c = 0; c < 95; c++)
        for (y = 0; y < FONT_H; y++)
            for (x = 0; x < FONT_W; x++)
                px[y * 95 * FONT_W + c * FONT_W + x] = 0x00ffffffu | ((Uint32)font_bits[c][y * FONT_W + x] << 24);
    font_tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 95 * FONT_W, FONT_H);
    SDL_UpdateTexture(font_tex, NULL, px, 95 * FONT_W * 4);
    SDL_SetTextureBlendMode(font_tex, SDL_BLENDMODE_BLEND);
}
/* The six-button pad, with the control being asked for lit and the ones already chosen ticked. */
static void picture(int current, double pulse)
{
    int i, ox = W / 8, oy = H * 30 / 100, u = (W * 3 / 4) / 100;
    SDL_Rect body = { ox - 2 * u, oy - 2 * u, 104 * u, 40 * u };
    SDL_SetRenderDrawColor(ren, 34, 40, 66, 255);
    SDL_RenderFillRect(ren, &body);
    for (i = 0; i < ROLES; i++) {
        SDL_Rect r = { ox + role[i].x * u, oy + role[i].y * u, role[i].w * u, role[i].h * u };
        if (i == current) { Uint8 v = (Uint8)(170 + 80 * pulse); SDL_SetRenderDrawColor(ren, v, v, 90, 255); }
        else if (chosen[i].set) SDL_SetRenderDrawColor(ren, 70, 170, 100, 255);
        else SDL_SetRenderDrawColor(ren, 80, 88, 120, 255);
        SDL_RenderFillRect(ren, &r);
        text(r.x + (r.w - (int)(strlen(LABEL(i)) * FONT_W * 1.0f)) / 2, r.y + (r.h - FONT_H) / 2, 1.0f,
             i == current ? 20 : 235, i == current ? 20 : 235, i == current ? 20 : 235, "%s", LABEL(i));
    }
}
static double now(void) { return (double)SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency(); }
static int remote_ok;
static void events(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) leave = 1;
        if (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) leave = 1;
        if (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_RETURN && !e.key.repeat) remote_ok = 1;
    }
}
static void frame_start(const char *title)
{
    SDL_Rect bar = { 0, 0, W, H * 8 / 100 };
    SDL_SetRenderDrawColor(ren, 10, 14, 34, 255);
    SDL_RenderClear(ren);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderFillRect(ren, &bar);
    text(W / 40, H * 2 / 100, 2.0f, 255, 220, 120, "%s", title);
}

int main(int argc, char **argv)
{
    SDL_Window *win;
    int i, pad = -1, is_axis, code, sign, held, press_pad, saved = 0, had_file;
    double t0;
    struct stat st;

    if (argc > 1 && !strcmp(argv[1], "show")) { show_saved(); return 0; }
    if (argc > 1 && !strcmp(argv[1], "remove")) {
        if (unlink(FILE_PATH) == 0) printf("saved layout removed: the built-in layouts are used again\n");
        else printf("there was no saved layout\n");
        return 0;
    }
    if (!isatty(1)) { if (!freopen("/APPS/vidaa-retro/padsetup.log", "w", stdout)) {} setvbuf(stdout, NULL, _IOLBF, 0); }
    had_file = stat(FILE_PATH, &st) == 0;
    setenv("SDL_VIDAA_MODE", "1080", 1);
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { printf("SDL could not start: %s\n", SDL_GetError()); return 1; }
    win = SDL_CreateWindow("padsetup", 0, 0, 1280, 720, SDL_WINDOW_FULLSCREEN_DESKTOP);
    ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (!ren && win) { SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0"); ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE); }
    if (!ren) { printf("no picture: %s\n", SDL_GetError()); SDL_Quit(); return 1; }
    SDL_GetRendererOutputSize(ren, &W, &H);
    make_font();
    pads_open(1);
    printf("controllers found: %d\n", npads);
    for (i = 0; i < npads; i++) printf("  event%d \"%s\"\n", pads[i].number, pads[i].name);

    /* 1. which controller */
    while (!leave && pad < 0) {
        events();
        if (remote_ok && had_file) {
            unlink(FILE_PATH);
            printf("saved layout removed\n");
            frame_start("Controller setup");
            text(W / 12, H * 40 / 100, 2.0f, 235, 235, 235, "Saved layout removed. The built-in layouts are used again.");
            SDL_RenderPresent(ren);
            SDL_Delay(2500);
            leave = 1;
            break;
        }
        if (read_press(-1, &press_pad, &is_axis, &code, &sign, &held)) pad = press_pad;
        frame_start("Controller setup");
        text(W / 12, H * 16 / 100, 2.0f, 235, 235, 235, "This teaches the games a controller they do not know.");
        text(W / 12, H * 24 / 100, 1.5f, 200, 200, 200, "The games are laid out for a six-button pad. You will be asked to press, on your");
        text(W / 12, H * 29 / 100, 1.5f, 200, 200, 200, "controller, the control you want for each of its buttons.");
        if (npads == 0) text(W / 12, H * 45 / 100, 2.0f, 255, 120, 120, "No game controller was found. Plug one in and start this again.");
        else {
            Uint8 v = (Uint8)(170 + 80 * SDL_sin(now() * 4.0));
            text(W / 12, H * 45 / 100, 2.0f, v, v, 120, "Press any button on the controller you want to set up.");
            for (i = 0; i < npads; i++) text(W / 12, H * (56 + i * 5) / 100, 1.5f, 150, 190, 255, "found: %s", pads[i].name);
        }
        if (had_file) text(W / 12, H * 82 / 100, 1.5f, 200, 200, 200, "A layout is saved already. OK on the remote removes it (built-in layouts again).");
        text(W / 12, H * 88 / 100, 1.5f, 200, 200, 200, "Back on the remote leaves without changing anything.");
        text(W / 12, H * 93 / 100, 1.5f, 120, 210, 255, "The remote controls this program now, not the TV. Back 5 times quickly always closes it.");
        SDL_RenderPresent(ren);
    }

    /* 2. each control in turn */
    for (i = 0; i < ROLES && !leave && pad >= 0; i++) {
        int got = 0;
        let_go(pad);
        t0 = now();
        while (!leave && !got) {
            double left = SKIP_AFTER - (now() - t0);
            int k, used = -1;
            events();
            if (read_press(pad, &press_pad, &is_axis, &code, &sign, &held)) {
                for (k = 0; k < i; k++)
                    if (chosen[k].set && chosen[k].is_axis == is_axis && chosen[k].code == code && chosen[k].sign == sign) used = k;
                if (used < 0) { chosen[i].set = 1; chosen[i].is_axis = is_axis; chosen[i].code = code; chosen[i].sign = sign; got = 1; }
                else t0 = now();                            /* already given to another control: ask again */
            }
            if (left <= 0) got = 1;                         /* left out */
            frame_start("Controller setup");
            text(W * 45 / 100, H * 2 / 100, 1.5f, 200, 200, 200, "%s", pads[pad].name);
            text(W / 12, H * 11 / 100, 2.0f, 235, 235, 235, "Press what you want for:  %s", LABEL(i));
            text(W / 12, H * 18 / 100, 1.5f, 150, 190, 255, "%s", role[i].what);
            picture(i, SDL_sin(now() * 5.0));
            text(W / 12, H * 88 / 100, 1.5f, 200, 200, 200, "Not pressing anything leaves it out, in %d s.   Control %d of %d.", (int)left + 1, i + 1, ROLES);
            text(W / 12, H * 93 / 100, 1.5f, 200, 200, 200, "Back on the remote leaves without saving.");
            SDL_RenderPresent(ren);
        }
        if (chosen[i].set) printf("%s = %s %d%s\n", role[i].name, chosen[i].is_axis ? "axis" : "button", chosen[i].code,
                                  chosen[i].is_axis ? (chosen[i].sign < 0 ? " -" : " +") : "");
        else printf("%s left out\n", role[i].name);
    }

    /* 3. save and say so */
    if (!leave && pad >= 0) {
        int n = 0;
        for (i = 0; i < ROLES; i++) n += chosen[i].set;
        if (n) saved = save_layout(pads[pad].name);
        printf(saved ? "saved %d controls for \"%s\"\n" : "nothing saved (%d controls, \"%s\")\n", n, pads[pad].name);
        let_go(pad);
        t0 = now();
        while (!leave && now() - t0 < 12.0) {
            events();
            if (read_press(pad, &press_pad, &is_axis, &code, &sign, &held)) break;
            frame_start("Controller setup");
            if (saved) text(W / 12, H * 11 / 100, 2.0f, 110, 230, 130, "Saved: %d controls for this controller.", n);
            else text(W / 12, H * 11 / 100, 2.0f, 255, 120, 120, n ? "Could not save the layout." : "Nothing was chosen, so nothing was saved.");
            text(W / 12, H * 18 / 100, 1.5f, 200, 200, 200, "The games use it from their next start. Green controls are set; grey ones were left out.");
            picture(-1, 0);
            text(W / 12, H * 88 / 100, 1.5f, 200, 200, 200, "To change it, run this again. To go back to the built-in layouts, run it and press OK");
            text(W / 12, H * 93 / 100, 1.5f, 200, 200, 200, "on the remote at the first screen. Press any button to finish.");
            SDL_RenderPresent(ren);
        }
    }
    if (leave && !saved) printf("left without saving\n");
    pads_close();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
