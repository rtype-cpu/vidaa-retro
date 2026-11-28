/* GPU test for the TV, stage A: can a program of ours use the Mali GPU at all?
 *
 * Nothing here touches the screen. It asks the TV's GPU library (libmali, which is also libEGL and
 * libGLESv2) for a display, makes an off-screen drawing surface, draws with a small GPU program and
 * reads the pixels back to check them. It also times a full-screen stretch of a small picture, the
 * job the PS1 program currently does on the processor.
 *
 * usage: gputest            (needs LD_LIBRARY_PATH as the TV's own apps have it)
 *
 * The library is loaded at run time and only standard EGL and OpenGL ES 2 functions are called.
 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef void *EGLDisplay, *EGLConfig, *EGLSurface, *EGLContext;
typedef int EGLint;
typedef unsigned EGLBoolean, GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef float GLfloat;
typedef unsigned char GLubyte, GLboolean;

#define EGL_VENDOR 0x3053
#define EGL_VERSION 0x3054
#define EGL_EXTENSIONS 0x3055
#define EGL_CLIENT_APIS 0x308D
#define EGL_SURFACE_TYPE 0x3033
#define EGL_PBUFFER_BIT 0x0001
#define EGL_WINDOW_BIT 0x0004
#define EGL_RENDERABLE_TYPE 0x3040
#define EGL_OPENGL_ES2_BIT 0x0004
#define EGL_ALPHA_SIZE 0x3021
#define EGL_BLUE_SIZE 0x3022
#define EGL_GREEN_SIZE 0x3023
#define EGL_RED_SIZE 0x3024
#define EGL_NONE 0x3038
#define EGL_HEIGHT 0x3056
#define EGL_WIDTH 0x3057
#define EGL_CONTEXT_CLIENT_VERSION 0x3098
#define EGL_OPENGL_ES_API 0x30A0

#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_SHADING_LANGUAGE_VERSION 0x8B8C
#define GL_MAX_TEXTURE_SIZE 0x0D33
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_RGBA 0x1908
#define GL_RGB 0x1907
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNSIGNED_SHORT_5_6_5 0x8363
#define GL_FLOAT 0x1406
#define GL_TRIANGLE_STRIP 0x0005
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_NEAREST 0x2600
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_TEXTURE0 0x84C0

static void *lib;
#define FN(ret, name, args) static ret (*name) args
FN(EGLDisplay, eglGetDisplay, (void *));
FN(EGLBoolean, eglInitialize, (EGLDisplay, EGLint *, EGLint *));
FN(const char *, eglQueryString, (EGLDisplay, EGLint));
FN(EGLBoolean, eglBindAPI, (GLenum));
FN(EGLBoolean, eglChooseConfig, (EGLDisplay, const EGLint *, EGLConfig *, EGLint, EGLint *));
FN(EGLSurface, eglCreatePbufferSurface, (EGLDisplay, EGLConfig, const EGLint *));
FN(EGLContext, eglCreateContext, (EGLDisplay, EGLConfig, EGLContext, const EGLint *));
FN(EGLBoolean, eglMakeCurrent, (EGLDisplay, EGLSurface, EGLSurface, EGLContext));
FN(EGLint, eglGetError, (void));
FN(EGLBoolean, eglDestroyContext, (EGLDisplay, EGLContext));
FN(EGLBoolean, eglDestroySurface, (EGLDisplay, EGLSurface));
FN(EGLBoolean, eglTerminate, (EGLDisplay));
FN(const GLubyte *, glGetString, (GLenum));
FN(void, glGetIntegerv, (GLenum, GLint *));
FN(GLenum, glGetError, (void));
FN(void, glViewport, (GLint, GLint, GLsizei, GLsizei));
FN(void, glClearColor, (GLfloat, GLfloat, GLfloat, GLfloat));
FN(void, glClear, (GLbitfield));
FN(void, glReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *));
FN(void, glFinish, (void));
FN(GLuint, glCreateShader, (GLenum));
FN(void, glShaderSource, (GLuint, GLsizei, const char *const *, const GLint *));
FN(void, glCompileShader, (GLuint));
FN(void, glGetShaderiv, (GLuint, GLenum, GLint *));
FN(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei *, char *));
FN(GLuint, glCreateProgram, (void));
FN(void, glAttachShader, (GLuint, GLuint));
FN(void, glBindAttribLocation, (GLuint, GLuint, const char *));
FN(void, glLinkProgram, (GLuint));
FN(void, glGetProgramiv, (GLuint, GLenum, GLint *));
FN(void, glUseProgram, (GLuint));
FN(GLint, glGetUniformLocation, (GLuint, const char *));
FN(void, glUniform1i, (GLint, GLint));
FN(void, glUniform1f, (GLint, GLfloat));
FN(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *));
FN(void, glEnableVertexAttribArray, (GLuint));
FN(void, glDrawArrays, (GLenum, GLint, GLsizei));
FN(void, glGenTextures, (GLsizei, GLuint *));
FN(void, glBindTexture, (GLenum, GLuint));
FN(void, glActiveTexture, (GLenum));
FN(void, glTexParameteri, (GLenum, GLenum, GLint));
FN(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *));
FN(void, glTexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *));

static int missing;
static void *sym(const char *name)
{
   void *p = dlsym(lib, name);
   if (!p) { printf("missing function: %s\n", name); missing++; }
   return p;
}
#define LOAD(name) name = sym(#name)

static double now(void)
{
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return t.tv_sec + t.tv_nsec / 1e9;
}

static GLuint shader(GLenum kind, const char *text)
{
   GLuint s = glCreateShader(kind);
   GLint ok = 0;
   glShaderSource(s, 1, &text, NULL);
   glCompileShader(s);
   glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
   if (!ok)
   {
      char log[512] = "";
      glGetShaderInfoLog(s, sizeof(log) - 1, NULL, log);
      printf("shader did not compile: %s\n", log);
   }
   return s;
}

int main(void)
{
   static const EGLint want[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                                  EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE };
   static const EGLint size[] = { EGL_WIDTH, 1920, EGL_HEIGHT, 1080, EGL_NONE };
   static const EGLint version[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
   static const GLfloat quad[] = { -1, -1, 0, 1,   1, -1, 1, 1,   -1, 1, 0, 0,   1, 1, 1, 0 };
   static uint16_t game[256 * 240];
   EGLDisplay display;
   EGLConfig config;
   EGLSurface surface;
   EGLContext context;
   EGLint major = 0, minor = 0, count = 0;
   GLint max_texture = 0, linked = 0;
   GLuint program, texture;
   uint8_t pixel[4];
   double t0, t1;
   int i;

   setvbuf(stdout, NULL, _IOLBF, 0);
   lib = dlopen("libmali.so", RTLD_NOW | RTLD_GLOBAL);
   if (!lib) { printf("cannot load the GPU library: %s\n", dlerror()); return 1; }
   LOAD(eglGetDisplay); LOAD(eglInitialize); LOAD(eglQueryString); LOAD(eglBindAPI); LOAD(eglChooseConfig);
   LOAD(eglCreatePbufferSurface); LOAD(eglCreateContext); LOAD(eglMakeCurrent); LOAD(eglGetError);
   LOAD(eglDestroyContext); LOAD(eglDestroySurface); LOAD(eglTerminate);
   LOAD(glGetString); LOAD(glGetIntegerv); LOAD(glGetError); LOAD(glViewport); LOAD(glClearColor); LOAD(glClear);
   LOAD(glReadPixels); LOAD(glFinish); LOAD(glCreateShader); LOAD(glShaderSource); LOAD(glCompileShader);
   LOAD(glGetShaderiv); LOAD(glGetShaderInfoLog); LOAD(glCreateProgram); LOAD(glAttachShader);
   LOAD(glBindAttribLocation); LOAD(glLinkProgram); LOAD(glGetProgramiv); LOAD(glUseProgram);
   LOAD(glGetUniformLocation); LOAD(glUniform1i); LOAD(glUniform1f); LOAD(glVertexAttribPointer);
   LOAD(glEnableVertexAttribArray); LOAD(glDrawArrays); LOAD(glGenTextures); LOAD(glBindTexture);
   LOAD(glActiveTexture); LOAD(glTexParameteri); LOAD(glTexImage2D); LOAD(glTexSubImage2D);
   if (missing) return 1;
   printf("library loaded\n");

   printf("client extensions: %s\n", eglQueryString(NULL, EGL_EXTENSIONS));
   display = eglGetDisplay(NULL);
   printf("display %p (error 0x%x)\n", display, eglGetError());
   if (!display) return 1;
   if (!eglInitialize(display, &major, &minor)) { printf("initialize failed: 0x%x\n", eglGetError()); return 1; }
   printf("EGL %d.%d | vendor %s | version %s | APIs %s\n", major, minor, eglQueryString(display, EGL_VENDOR),
          eglQueryString(display, EGL_VERSION), eglQueryString(display, EGL_CLIENT_APIS));
   printf("display extensions: %s\n", eglQueryString(display, EGL_EXTENSIONS));
   eglBindAPI(EGL_OPENGL_ES_API);
   if (!eglChooseConfig(display, want, &config, 1, &count) || count < 1) { printf("no suitable config: 0x%x\n", eglGetError()); return 1; }
   surface = eglCreatePbufferSurface(display, config, size);
   if (!surface) { printf("no off-screen surface: 0x%x\n", eglGetError()); return 1; }
   context = eglCreateContext(display, config, NULL, version);
   if (!context) { printf("no context: 0x%x\n", eglGetError()); return 1; }
   if (!eglMakeCurrent(display, surface, surface, context)) { printf("make current failed: 0x%x\n", eglGetError()); return 1; }

   glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture);
   printf("GPU: %s | %s | %s | shaders %s | largest texture %d\n", glGetString(GL_VENDOR), glGetString(GL_RENDERER),
          glGetString(GL_VERSION), glGetString(GL_SHADING_LANGUAGE_VERSION), max_texture);

   /* 1. clear to a known colour and read it back */
   glViewport(0, 0, 1920, 1080);
   glClearColor(0.2f, 0.4f, 0.6f, 1.0f);
   glClear(GL_COLOR_BUFFER_BIT);
   glReadPixels(100, 100, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
   printf("clear test: read back %u %u %u %u (expected 51 102 153 255) -> %s\n", pixel[0], pixel[1], pixel[2], pixel[3],
          pixel[0] == 51 && pixel[1] == 102 && pixel[2] == 153 ? "PASS" : "FAIL");

   /* 2. a 256x240 "game picture" stretched to 1536x1080 with scanlines, by a GPU program */
   program = glCreateProgram();
   glAttachShader(program, shader(GL_VERTEX_SHADER,
      "attribute vec2 pos; attribute vec2 uv; varying vec2 v; void main(){ v = uv; gl_Position = vec4(pos, 0.0, 1.0); }"));
   glAttachShader(program, shader(GL_FRAGMENT_SHADER,
      "precision highp float; precision highp int; varying vec2 v; uniform sampler2D game; uniform float lines;"
      "void main(){ vec3 c = texture2D(game, v).rgb; float row = fract(v.y * lines);"
      " if (row > 0.8) c *= 0.5; gl_FragColor = vec4(c, 1.0); }"));
   glBindAttribLocation(program, 0, "pos");
   glBindAttribLocation(program, 1, "uv");
   glLinkProgram(program);
   glGetProgramiv(program, GL_LINK_STATUS, &linked);
   printf("GPU program: %s\n", linked ? "built" : "FAILED to link");
   if (!linked) return 1;
   glUseProgram(program);
   glUniform1i(glGetUniformLocation(program, "game"), 0);
   glUniform1f(glGetUniformLocation(program, "lines"), 216.0f);
   for (i = 0; i < 256 * 240; i++)
      game[i] = (uint16_t)(((i % 256) >> 3) << 11 | ((i / 256) >> 2) << 5 | 0x0010);
   glGenTextures(1, &texture);
   glActiveTexture(GL_TEXTURE0);
   glBindTexture(GL_TEXTURE_2D, texture);
   glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
   glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
   glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
   glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
   glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 256, 240, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, game);
   glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, quad);
   glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, quad + 2);
   glEnableVertexAttribArray(0);
   glEnableVertexAttribArray(1);
   glViewport(192, 0, 1536, 1080);
   glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
   glReadPixels(192 + 1536 / 2, 540, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
   printf("stretch test: middle pixel %u %u %u, GL error 0x%x -> %s\n", pixel[0], pixel[1], pixel[2], glGetError(),
          pixel[0] > 100 && pixel[0] < 160 && pixel[1] > 100 ? "PASS" : "check");

   /* 3. timing: upload a new 256x240 picture and stretch it, 300 times, waiting for the GPU each time */
   t0 = now();
   for (i = 0; i < 300; i++)
   {
      game[i] ^= 0xffff;
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 240, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, game);
      glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
      glFinish();
   }
   t1 = now();
   printf("timing: upload + stretch to 1536x1080 with scanlines: %.2f ms a frame (off-screen)\n", (t1 - t0) / 300 * 1000);

   eglMakeCurrent(display, NULL, NULL, NULL);
   eglDestroyContext(display, context);
   eglDestroySurface(display, surface);
   eglTerminate(display);
   printf("done\n");
   return 0;
}
