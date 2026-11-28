/* 4K speed test drawing straight into the SHARED layer's own surface (made from gputest4kexcl.c).
 * Administrative control (not exclusive: exclusive at 4K panics the kernel), layer set to 3840x2160,
 * then the layer's surface from GetSurface is given to the GPU. No window of ours, so the TV's
 * compositor has nothing of ours to copy. The compositor still owns that surface and may draw
 * over us whenever Home changes. On exit the layer size is put back.
 * usage: gputest4kdirect show <seconds> <variant>
 *
 * 4K speed test with EXCLUSIVE use of the layer (made from gputest4kgame.c by a script).
 * Instead of a window that the TV's compositor blends into the layer, this takes the layer for
 * itself (DLSCL_EXCLUSIVE), sets its own 3840x2160 configuration and draws straight into the
 * layer's surface. Nothing else is shown while it runs. On exit it gives the layer back
 * (DLSCL_SHARED), which should bring the shared picture (Home) back.
 * usage: gputest4kexcl show <seconds> <variant>     (there is no hidden mode: it is the screen)
 *
 * 4K speed test with a game-like picture (made from gputest4k.c by a script).
 * usage: gputest4kgame hidden|show <seconds> <variant>
 *   variant 0  256x240 texture uploaded each frame, drawn over 2880x2160 with the scanline program,
 *              the whole 4K surface cleared to black first
 *   variant 1  the same, without clearing (only the game's area is touched)
 *   variant 2  as 1 but with no scanlines (plain nearest-pixel scaling)
 * 2160 / 240 = 9 screen lines per game line. The rest of this comment is the original's.
 *
 * True 4K test: switch the TV's visible graphics layer to 3840x2160, open our own full-screen
 * window on it and draw single-pixel patterns with the GPU, then put everything back.
 *
 * usage: gputest4k hidden <seconds>     everything done with the window invisible
 *        gputest4k show <seconds>       shown on screen
 *
 * Screen layout when shown (each pattern is made of single panel pixels):
 *   top left      vertical lines, one pixel white, one pixel black
 *   top right     horizontal lines, one pixel white, one pixel black
 *   bottom left   checkerboard of single pixels
 *   bottom right  vertical stripes: one pixel red, one green, one blue
 *   a white one-pixel frame round the whole screen, a cross of 2-pixel lines dividing the quarters,
 *   and a white block that moves across the middle.
 *
 * Order matters on the way out: GPU surface and context first, then the "shared" bit, the window,
 * and only then the layer size (see video/README.md).
 */
#include <dlfcn.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <directfb.h>

typedef void *EGLDisplay, *EGLConfig, *EGLSurface, *EGLContext;
#define EGL_SURFACE_TYPE 0x3033
#define EGL_WINDOW_BIT 0x0004
#define EGL_RENDERABLE_TYPE 0x3040
#define EGL_OPENGL_ES2_BIT 0x0004
#define EGL_BLUE_SIZE 0x3022
#define EGL_GREEN_SIZE 0x3023
#define EGL_RED_SIZE 0x3024
#define EGL_NONE 0x3038
#define EGL_HEIGHT 0x3056
#define EGL_WIDTH 0x3057
#define EGL_CONTEXT_CLIENT_VERSION 0x3098
#define EGL_OPENGL_ES_API 0x30A0
#define GL_FLOAT 0x1406
#define GL_TRIANGLE_STRIP 0x0005
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82

static void *gl;
#define FN(ret, name, args) static ret (*name) args
FN(EGLDisplay, eglGetDisplay, (void *));
FN(unsigned, eglInitialize, (EGLDisplay, int *, int *));
FN(unsigned, eglBindAPI, (unsigned));
FN(unsigned, eglChooseConfig, (EGLDisplay, const int *, EGLConfig *, int, int *));
FN(EGLSurface, eglCreateWindowSurface, (EGLDisplay, EGLConfig, void *, const int *));
FN(unsigned, eglQuerySurface, (EGLDisplay, EGLSurface, int, int *));
FN(EGLContext, eglCreateContext, (EGLDisplay, EGLConfig, EGLContext, const int *));
FN(unsigned, eglMakeCurrent, (EGLDisplay, EGLSurface, EGLSurface, EGLContext));
FN(unsigned, eglSwapBuffers, (EGLDisplay, EGLSurface));
FN(int, eglGetError, (void));
FN(unsigned, eglDestroyContext, (EGLDisplay, EGLContext));
FN(unsigned, eglDestroySurface, (EGLDisplay, EGLSurface));
FN(unsigned, eglTerminate, (EGLDisplay));
FN(unsigned, glGetError, (void));
FN(void, glViewport, (int, int, int, int));
FN(void, glFinish, (void));
FN(unsigned, glCreateShader, (unsigned));
FN(void, glShaderSource, (unsigned, int, const char *const *, const int *));
FN(void, glCompileShader, (unsigned));
FN(void, glGetShaderiv, (unsigned, unsigned, int *));
FN(void, glGetShaderInfoLog, (unsigned, int, int *, char *));
FN(unsigned, glCreateProgram, (void));
FN(void, glAttachShader, (unsigned, unsigned));
FN(void, glBindAttribLocation, (unsigned, unsigned, const char *));
FN(void, glLinkProgram, (unsigned));
FN(void, glGetProgramiv, (unsigned, unsigned, int *));
FN(void, glUseProgram, (unsigned));
FN(int, glGetUniformLocation, (unsigned, const char *));
FN(void, glUniform1f, (int, float));
FN(void, glUniform2f, (int, float, float));
FN(void, glVertexAttribPointer, (unsigned, int, unsigned, unsigned char, int, const void *));
FN(void, glEnableVertexAttribArray, (unsigned));
FN(void, glDrawArrays, (unsigned, int, int));
FN(void, glClear, (unsigned));
FN(void, glClearColor, (float, float, float, float));
FN(void, glGenTextures, (int, unsigned *));
FN(void, glBindTexture, (unsigned, unsigned));
FN(void, glTexParameteri, (unsigned, unsigned, int));
FN(void, glPixelStorei, (unsigned, int));
FN(void, glTexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *));
FN(void, glTexSubImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *));
FN(void, glUniform1i, (int, int));

static int missing;
static void *sym(const char *name)
{
   void *p = dlsym(gl, name);
   if (!p) { printf("missing function: %s\n", name); missing++; }
   return p;
}
#define LOAD(name) name = sym(#name)
#define CHECK(call)                                                          \
   do {                                                                      \
      DFBResult r_ = (call);                                                 \
      if (r_ != DFB_OK) { printf("%s -> %d, stopping\n", #call, (int)r_); goto done; } \
   } while (0)

static volatile sig_atomic_t stop_asked;
static void on_stop(int sig) { (void)sig; stop_asked = 1; }
static double now(void)
{
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return t.tv_sec + t.tv_nsec / 1e9;
}

static unsigned shader(unsigned kind, const char *text)
{
   unsigned s = glCreateShader(kind);
   int ok = 0;
   glShaderSource(s, 1, &text, NULL);
   glCompileShader(s);
   glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
   if (!ok)
   {
      char log[400] = "";
      glGetShaderInfoLog(s, sizeof(log) - 1, NULL, log);
      printf("a shader did not compile: %s\n", log);
   }
   return s;
}

typedef union { DFBDisplayLayerConfig c; char room[1024]; } config_box;

int main(int argc, char **argv)
{
   static IDirectFB *dfb;
   static IDirectFBDisplayLayer *layer;
   static IDirectFBWindow *window;
   static IDirectFBSurface *surface;
   static config_box old, ask, got;
   static union { DFBWindowDescription w; char room[1024]; } window_box;
   static unsigned *forced, original;
   static const float corners[] = { -1, -1,   1, -1,   -1, 1,   1, 1 };
   static const int want[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                               EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
   static const int version[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
   DFBResult (*init)(int *, char **[]);
   DFBResult (*create)(IDirectFB **);
   EGLDisplay display = NULL;
   EGLConfig configs[16];
   EGLSurface egl_surface = NULL;
   EGLContext context = NULL;
   unsigned program, texture;
   static uint16_t game[256 * 240];
   int variant, gx, gw, u_v, u_top, u_rows, u_scan;
   int count = 0, w = 0, h = 0, linked = 0, u_size, u_bar;
   void *lib;
   double begin, draw_time = 0, swap_time = 0, worst = 0;
   int show, seconds, frames = 0, failed = 0, result = 1, layer_changed = 0, admin = 0, i;
   DFBResult r;

   if (argc != 4 || (strcmp(argv[1], "hidden") && strcmp(argv[1], "show")))
   {
      fprintf(stderr, "usage: %s hidden|show seconds\n", argv[0]);
      return 2;
   }
   setvbuf(stdout, NULL, _IOLBF, 0);
   show = !strcmp(argv[1], "show");
   seconds = atoi(argv[2]);
   variant = atoi(argv[3]);
   if (seconds < 1 || seconds > 60) seconds = 5;
   signal(SIGTERM, on_stop);
   signal(SIGINT, on_stop);
   signal(SIGHUP, on_stop);
   alarm(seconds + 40);

   lib = dlopen("libdirectfb-1.4.so.0", RTLD_NOW | RTLD_GLOBAL);
   if (!lib) { printf("cannot load the graphics library: %s\n", dlerror()); return 1; }
   init = (DFBResult (*)(int *, char **[]))dlsym(lib, "DirectFBInit");
   create = (DFBResult (*)(IDirectFB **))dlsym(lib, "DirectFBCreate");
   if (!init || !create) { printf("functions missing\n"); return 1; }
   CHECK(init(NULL, NULL));
   CHECK(create(&dfb));
   CHECK(dfb->GetDisplayLayer(dfb, 1, &layer));
   CHECK(layer->GetConfiguration(layer, &old.c));
   printf("layer before: %dx%d\n", old.c.width, old.c.height);

   /* 1. the shared layer to 3840x2160, under administrative control */
   r = layer->SetCooperativeLevel(layer, DLSCL_ADMINISTRATIVE);
   printf("administrative control: result %d\n", (int)r);
   if (r != DFB_OK) goto done;
   admin = 1;
   memset(&ask, 0, sizeof(ask));
   ask.c.flags = DLCONF_WIDTH | DLCONF_HEIGHT;
   ask.c.width = 3840;
   ask.c.height = 2160;
   r = layer->SetConfiguration(layer, &ask.c);
   layer_changed = 1;
   memset(&got, 0, sizeof(got));
   layer->GetConfiguration(layer, &got.c);
   printf("layer set to 3840x2160: result %d, layer reports %dx%d\n", (int)r, got.c.width, got.c.height);
   if (r != DFB_OK || got.c.width != 3840) goto done;

   /* 2. the layer's own surface */
   CHECK(layer->GetSurface(layer, &surface));
   printf("layer surface obtained\n");
   (void)window_box; (void)forced; (void)original;

   /* 3. the GPU on that window */
   gl = dlopen("libmali.so", RTLD_NOW | RTLD_GLOBAL);
   if (!gl) { printf("cannot load the GPU library: %s\n", dlerror()); goto done; }
   LOAD(eglGetDisplay); LOAD(eglInitialize); LOAD(eglBindAPI); LOAD(eglChooseConfig); LOAD(eglCreateWindowSurface);
   LOAD(eglQuerySurface); LOAD(eglCreateContext); LOAD(eglMakeCurrent); LOAD(eglSwapBuffers); LOAD(eglGetError);
   LOAD(eglDestroyContext); LOAD(eglDestroySurface); LOAD(eglTerminate); LOAD(glGetError); LOAD(glViewport);
   LOAD(glFinish); LOAD(glCreateShader); LOAD(glShaderSource); LOAD(glCompileShader); LOAD(glGetShaderiv);
   LOAD(glGetShaderInfoLog); LOAD(glCreateProgram); LOAD(glAttachShader); LOAD(glBindAttribLocation);
   LOAD(glLinkProgram); LOAD(glGetProgramiv); LOAD(glUseProgram); LOAD(glGetUniformLocation); LOAD(glUniform1f);
   LOAD(glUniform2f); LOAD(glVertexAttribPointer); LOAD(glEnableVertexAttribArray); LOAD(glDrawArrays);
   LOAD(glClear); LOAD(glClearColor); LOAD(glGenTextures); LOAD(glBindTexture); LOAD(glTexParameteri);
   LOAD(glPixelStorei); LOAD(glTexImage2D); LOAD(glTexSubImage2D); LOAD(glUniform1i);
   if (missing) goto done;
   display = eglGetDisplay(NULL);
   if (!display || !eglInitialize(display, NULL, NULL)) { printf("no GPU display: 0x%x\n", eglGetError()); goto done; }
   eglBindAPI(EGL_OPENGL_ES_API);
   if (!eglChooseConfig(display, want, configs, 16, &count) || count < 1) { printf("no window configs\n"); goto done; }
   for (i = 0; i < count && !egl_surface; i++)
   {
      egl_surface = eglCreateWindowSurface(display, configs[i], surface, NULL);
      if (egl_surface)
         context = eglCreateContext(display, configs[i], NULL, version);
   }
   if (!egl_surface || !context || !eglMakeCurrent(display, egl_surface, egl_surface, context))
   {
      printf("the GPU would not take the 4K window: 0x%x\n", eglGetError());
      goto done;
   }
   eglQuerySurface(display, egl_surface, EGL_WIDTH, &w);
   eglQuerySurface(display, egl_surface, EGL_HEIGHT, &h);
   printf("GPU surface is %dx%d\n", w, h);

   program = glCreateProgram();
   glAttachShader(program, shader(GL_VERTEX_SHADER,
      "attribute vec2 pos; uniform vec2 v_range; varying vec2 uv;"
      "void main(){ uv = vec2(pos.x * 0.5 + 0.5, mix(v_range.y, v_range.x, pos.y * 0.5 + 0.5)); gl_Position = vec4(pos, 0.0, 1.0); }"));
   glAttachShader(program, shader(GL_FRAGMENT_SHADER,
      "precision highp float; precision highp int; varying vec2 uv; uniform sampler2D game;"
      "uniform float top; uniform float rows; uniform float scan;"
      "void main(){ vec3 c = texture2D(game, uv).rgb;"
      " float line = floor(top - gl_FragCoord.y);"
      " if (scan > 0.5 && mod(line, rows) > rows - 1.5) c *= 0.5;"
      " gl_FragColor = vec4(c, 1.0); }"));
   glBindAttribLocation(program, 0, "pos");
   glLinkProgram(program);
   glGetProgramiv(program, GL_LINK_STATUS, &linked);
   if (!linked) { printf("GPU program failed to link\n"); goto done; }
   glUseProgram(program);
   u_size = u_bar = 0;
   glUniform1i(glGetUniformLocation(program, "game"), 0);
   u_v = glGetUniformLocation(program, "v_range");
   u_top = glGetUniformLocation(program, "top");
   u_rows = glGetUniformLocation(program, "rows");
   u_scan = glGetUniformLocation(program, "scan");
   glGenTextures(1, &texture);
   glBindTexture(0x0DE1, texture);
   glTexParameteri(0x0DE1, 0x2801, 0x2600);
   glTexParameteri(0x0DE1, 0x2800, 0x2600);
   glTexParameteri(0x0DE1, 0x2802, 0x812F);
   glTexParameteri(0x0DE1, 0x2803, 0x812F);
   glPixelStorei(0x0CF5, 2);
   glTexImage2D(0x0DE1, 0, 0x1907, 256, 240, 0, 0x1907, 0x8363, NULL);
   glVertexAttribPointer(0, 2, GL_FLOAT, 0, 8, corners);
   glEnableVertexAttribArray(0);
   glClearColor(0, 0, 0, 1);
   gw = h * 4 / 3;                                   /* 2880 for 2160 lines */
   gx = (w - gw) / 2;
   glUniform2f(u_v, 0.0f, 1.0f);
   glUniform1f(u_top, (float)h);
   glUniform1f(u_rows, (float)(h / 240));
   glUniform1f(u_scan, variant == 2 ? 0.0f : 1.0f);
   printf("variant %d: game area %dx%d at x %d, %d screen lines per game line, %s, %s\n", variant, gw, h, gx, h / 240,
          variant == 0 ? "clear every frame" : "no clear", variant == 2 ? "no scanlines" : "scanlines");
   glViewport(0, 0, w, h);
   glClear(0x4000);
   eglSwapBuffers(display, egl_surface);
   glClear(0x4000);                                  /* both buffers start black */

   begin = now();
   while (!stop_asked && now() - begin < seconds)
   {
      double t0 = now(), t1, t2, rest;
      {
         int x, y, bar = (frames * 2) % 252;
         for (y = 0; y < 240; y++)
            for (x = 0; x < 256; x++)
            {
               int band = x / 32;
               uint16_t c = (uint16_t)((band & 4 ? 0xf800 : 0) | (band & 2 ? 0x07e0 : 0) | (band & 1 ? 0x001f : 0));
               if (y % 16 == 0 || x % 16 == 0) c = 0x4208;
               if (x >= bar && x < bar + 4 && y > 100 && y < 140) c = 0xffff;
               game[y * 256 + x] = c;
            }
      }
      t0 = now();                                    /* time the GPU work, not the test pattern */
      if (variant == 0)
      {
         glViewport(0, 0, w, h);
         glClear(0x4000);
      }
      glTexSubImage2D(0x0DE1, 0, 0, 0, 256, 240, 0x1907, 0x8363, game);
      glViewport(gx, 0, gw, h);
      glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
      glFinish();                                    /* wait for the GPU, so the time is real */
      t1 = now();
      if (!eglSwapBuffers(display, egl_surface))
      {
         if (++failed == 1) printf("present failed: 0x%x\n", eglGetError());
         if (failed > 10) break;
      }
      t2 = now();
      draw_time += t1 - t0;
      swap_time += t2 - t1;
      if (t2 - t0 > worst && frames > 5) worst = t2 - t0;
      frames++;
      rest = 1.0 / 60 - (now() - t0);                /* hold to about 60 a second */
      if (rest > 0) usleep((useconds_t)(rest * 1e6));
   }
   printf("%d frames in %.1f s = %.1f a second | per frame: GPU fill %.2f ms, present %.2f ms, worst frame %.1f ms | failed presents %d | GL error 0x%x\n",
          frames, now() - begin, frames / (now() - begin), frames ? draw_time / frames * 1000 : 0,
          frames ? swap_time / frames * 1000 : 0, worst * 1000, failed, glGetError());
   result = failed ? 1 : 0;

done:
   if (display)
   {
      eglMakeCurrent(display, NULL, NULL, NULL);
      if (context) eglDestroyContext(display, context);
      if (egl_surface) eglDestroySurface(display, egl_surface);
      eglTerminate(display);
   }
   if (surface) surface->Release(surface);
   if (layer && layer_changed)
   {
      memset(&ask, 0, sizeof(ask));
      ask.c.flags = DLCONF_WIDTH | DLCONF_HEIGHT;
      ask.c.width = old.c.width;
      ask.c.height = old.c.height;
      r = layer->SetConfiguration(layer, &ask.c);
      memset(&got, 0, sizeof(got));
      layer->GetConfiguration(layer, &got.c);
      printf("layer put back: result %d, layer reports %dx%d\n", (int)r, got.c.width, got.c.height);
   }
   if (layer && admin) layer->SetCooperativeLevel(layer, DLSCL_SHARED);
   (void)layer_changed;
   if (layer) layer->Release(layer);
   if (dfb) dfb->Release(dfb);
   printf("left, exit %d\n", result);
   return result;
}
