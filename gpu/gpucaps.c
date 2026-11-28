/* GPU capability and 3D speed test for the TV. Off-screen only: nothing is shown.
 *
 * Reports what the Mali driver offers (OpenGL ES 3 context, extensions, limits, compute shaders,
 * OpenCL, Vulkan entry points) and times some 3D-style drawing: many small depth-tested, textured,
 * partly blended triangles sent as many separate draw calls, the way a console emulator such as
 * Flycast (Dreamcast / Naomi) drives a GPU.
 *
 * usage: gpucaps        (needs LD_LIBRARY_PATH as the TV's own apps have it)
 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef void *EGLDisplay, *EGLConfig, *EGLSurface, *EGLContext;
static void *lib;
#define FN(ret, name, args) static ret (*name) args
FN(EGLDisplay, eglGetDisplay, (void *));
FN(unsigned, eglInitialize, (EGLDisplay, int *, int *));
FN(unsigned, eglBindAPI, (unsigned));
FN(unsigned, eglChooseConfig, (EGLDisplay, const int *, EGLConfig *, int, int *));
FN(EGLSurface, eglCreatePbufferSurface, (EGLDisplay, EGLConfig, const int *));
FN(EGLContext, eglCreateContext, (EGLDisplay, EGLConfig, EGLContext, const int *));
FN(unsigned, eglMakeCurrent, (EGLDisplay, EGLSurface, EGLSurface, EGLContext));
FN(int, eglGetError, (void));
FN(const unsigned char *, glGetString, (unsigned));
FN(void, glGetIntegerv, (unsigned, int *));
FN(unsigned, glGetError, (void));
FN(void, glViewport, (int, int, int, int));
FN(void, glClearColor, (float, float, float, float));
FN(void, glClear, (unsigned));
FN(void, glFinish, (void));
FN(void, glEnable, (unsigned));
FN(void, glDisable, (unsigned));
FN(void, glBlendFunc, (unsigned, unsigned));
FN(void, glDepthFunc, (unsigned));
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
FN(void, glUniform1i, (int, int));
FN(void, glVertexAttribPointer, (unsigned, int, unsigned, unsigned char, int, const void *));
FN(void, glEnableVertexAttribArray, (unsigned));
FN(void, glDrawArrays, (unsigned, int, int));
FN(void, glGenBuffers, (int, unsigned *));
FN(void, glBindBuffer, (unsigned, unsigned));
FN(void, glBufferData, (unsigned, long, const void *, unsigned));
FN(void, glGenTextures, (int, unsigned *));
FN(void, glBindTexture, (unsigned, unsigned));
FN(void, glTexParameteri, (unsigned, unsigned, int));
FN(void, glTexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *));
FN(void, glGenerateMipmap, (unsigned));
FN(void, glGenFramebuffers, (int, unsigned *));
FN(void, glBindFramebuffer, (unsigned, unsigned));
FN(void, glFramebufferTexture2D, (unsigned, unsigned, unsigned, unsigned, int));
FN(void, glGenRenderbuffers, (int, unsigned *));
FN(void, glBindRenderbuffer, (unsigned, unsigned));
FN(void, glRenderbufferStorage, (unsigned, unsigned, int, int));
FN(void, glFramebufferRenderbuffer, (unsigned, unsigned, unsigned, unsigned));
FN(unsigned, glCheckFramebufferStatus, (unsigned));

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

static unsigned shader(unsigned kind, const char *text, int quiet)
{
   unsigned s = glCreateShader(kind);
   int ok = 0;
   if (!s) return 0;
   glShaderSource(s, 1, &text, NULL);
   glCompileShader(s);
   glGetShaderiv(s, 0x8B81, &ok);
   if (!ok && !quiet)
   {
      char log[400] = "";
      glGetShaderInfoLog(s, sizeof(log) - 1, NULL, log);
      printf("shader did not compile: %s\n", log);
   }
   return ok ? s : 0;
}

static unsigned rnd_state = 12345;
static float rnd(void) { rnd_state = rnd_state * 1103515245u + 12345u; return (float)((rnd_state >> 8) & 0xffff) / 65535.0f; }

/* a frame buffer of the given size with colour and 24-bit depth */
static unsigned target(int w, int h)
{
   unsigned fbo, tex, depth;
   glGenFramebuffers(1, &fbo);
   glBindFramebuffer(0x8D40, fbo);
   glGenTextures(1, &tex);
   glBindTexture(0x0DE1, tex);
   glTexImage2D(0x0DE1, 0, 0x1908, w, h, 0, 0x1908, 0x1401, NULL);
   glTexParameteri(0x0DE1, 0x2801, 0x2601);
   glTexParameteri(0x0DE1, 0x2800, 0x2601);
   glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, tex, 0);
   glGenRenderbuffers(1, &depth);
   glBindRenderbuffer(0x8D41, depth);
   glRenderbufferStorage(0x8D41, 0x81A6 /* DEPTH_COMPONENT24 */, w, h);
   glFramebufferRenderbuffer(0x8D40, 0x8D00, 0x8D41, depth);
   if (glCheckFramebufferStatus(0x8D40) != 0x8CD5)
      printf("frame buffer %dx%d is not complete (0x%x)\n", w, h, glCheckFramebufferStatus(0x8D40));
   return fbo;
}

/* draws `calls` draw calls of `per` triangles each and returns milliseconds a frame */
static double scene(int w, int h, int calls, int per, int tri_px, unsigned tex)
{
   static float verts[60000 * 3 * 5];
   unsigned vbo, fbo = target(w, h);
   int total = calls * per, i, f, frames = 30;
   double t0;
   float size = (float)tri_px * 2.0f / (float)w;
   if (total > 60000) total = 60000;
   rnd_state = 777;
   for (i = 0; i < total; i++)
   {
      float x = rnd() * 2 - 1, y = rnd() * 2 - 1, z = rnd() * 2 - 1, *v = verts + i * 15;
      v[0] = x; v[1] = y; v[2] = z; v[3] = 0; v[4] = 0;
      v[5] = x + size; v[6] = y; v[7] = z; v[8] = 1; v[9] = 0;
      v[10] = x; v[11] = y + size * (float)w / (float)h; v[12] = z; v[13] = 0; v[14] = 1;
   }
   glGenBuffers(1, &vbo);
   glBindBuffer(0x8892, vbo);
   glBufferData(0x8892, (long)total * 15 * sizeof(float), verts, 0x88E4);
   glVertexAttribPointer(0, 3, 0x1406, 0, 20, (void *)0);
   glVertexAttribPointer(1, 2, 0x1406, 0, 20, (void *)12);
   glEnableVertexAttribArray(0);
   glEnableVertexAttribArray(1);
   glViewport(0, 0, w, h);
   glEnable(0x0B71);                                  /* depth test */
   glDepthFunc(0x0203);
   glBindTexture(0x0DE1, tex);
   glFinish();
   t0 = now();
   for (f = 0; f < frames; f++)
   {
      glClearColor(0, 0, 0, 1);
      glClear(0x4000 | 0x0100);
      for (i = 0; i < calls; i++)
      {
         if (i == calls * 2 / 3) { glEnable(0x0BE2); glBlendFunc(0x0302, 0x0303); }   /* the last third blended */
         glDrawArrays(0x0004, i * per * 3, per * 3);
      }
      glDisable(0x0BE2);
      glFinish();
   }
   return (now() - t0) / frames * 1000;
}

int main(void)
{
   static const int want3[] = { 0x3033, 0x0001, 0x3040, 0x0040 /* ES3 bit */, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, 0x3038 };
   static const int size[] = { 0x3057, 16, 0x3056, 16, 0x3038 };
   static const int v3[] = { 0x3098, 3, 0x3038 };
   static const struct { unsigned id; const char *name; } limits[] = {
      { 0x0D33, "largest texture" }, { 0x84E8, "largest render buffer" }, { 0x8073, "largest 3D texture" },
      { 0x88FF, "array texture layers" }, { 0x8824, "draw buffers at once" }, { 0x8CDF, "colour attachments" },
      { 0x8D57, "multisample samples" }, { 0x8872, "texture units in a fragment shader" },
      { 0x8B4D, "texture units in total" }, { 0x8869, "vertex attributes" }, { 0x8DFB, "vertex uniform vectors" },
      { 0x8DFD, "fragment uniform vectors" }, { 0x8A30, "uniform block bytes" } };
   EGLDisplay display;
   EGLConfig config;
   EGLSurface surface;
   EGLContext context;
   const char *ext;
   unsigned program, tex, cs;
   int count = 0, i, linked = 0, n_ext = 0;
   static uint8_t pixels[256 * 256 * 4];

   setvbuf(stdout, NULL, _IOLBF, 0);
   lib = dlopen("libmali.so", RTLD_NOW | RTLD_GLOBAL);
   if (!lib) { printf("cannot load the GPU library: %s\n", dlerror()); return 1; }
   LOAD(eglGetDisplay); LOAD(eglInitialize); LOAD(eglBindAPI); LOAD(eglChooseConfig); LOAD(eglCreatePbufferSurface);
   LOAD(eglCreateContext); LOAD(eglMakeCurrent); LOAD(eglGetError); LOAD(glGetString); LOAD(glGetIntegerv);
   LOAD(glGetError); LOAD(glViewport); LOAD(glClearColor); LOAD(glClear); LOAD(glFinish); LOAD(glEnable);
   LOAD(glDisable); LOAD(glBlendFunc); LOAD(glDepthFunc); LOAD(glCreateShader); LOAD(glShaderSource);
   LOAD(glCompileShader); LOAD(glGetShaderiv); LOAD(glGetShaderInfoLog); LOAD(glCreateProgram); LOAD(glAttachShader);
   LOAD(glBindAttribLocation); LOAD(glLinkProgram); LOAD(glGetProgramiv); LOAD(glUseProgram);
   LOAD(glGetUniformLocation); LOAD(glUniform1i); LOAD(glVertexAttribPointer); LOAD(glEnableVertexAttribArray);
   LOAD(glDrawArrays); LOAD(glGenBuffers); LOAD(glBindBuffer); LOAD(glBufferData); LOAD(glGenTextures);
   LOAD(glBindTexture); LOAD(glTexParameteri); LOAD(glTexImage2D); LOAD(glGenerateMipmap); LOAD(glGenFramebuffers);
   LOAD(glBindFramebuffer); LOAD(glFramebufferTexture2D); LOAD(glGenRenderbuffers); LOAD(glBindRenderbuffer);
   LOAD(glRenderbufferStorage); LOAD(glFramebufferRenderbuffer); LOAD(glCheckFramebufferStatus);
   if (missing) return 1;

   display = eglGetDisplay(NULL);
   if (!display || !eglInitialize(display, NULL, NULL)) { printf("no display\n"); return 1; }
   eglBindAPI(0x30A0);
   if (!eglChooseConfig(display, want3, &config, 1, &count) || count < 1) { printf("no OpenGL ES 3 config (0x%x)\n", eglGetError()); return 1; }
   surface = eglCreatePbufferSurface(display, config, size);
   context = eglCreateContext(display, config, NULL, v3);
   if (!surface || !context || !eglMakeCurrent(display, surface, surface, context)) { printf("no OpenGL ES 3 context (0x%x)\n", eglGetError()); return 1; }
   printf("OpenGL ES 3 context: yes\nrenderer: %s\nversion: %s\nshading language: %s\n", glGetString(0x1F01), glGetString(0x1F02), glGetString(0x8B8C));
   for (i = 0; i < (int)(sizeof(limits) / sizeof(limits[0])); i++)
   {
      int v = -1;
      glGetIntegerv(limits[i].id, &v);
      printf("limit: %-36s %d\n", limits[i].name, v);
   }
   (void)glGetError();
   ext = (const char *)glGetString(0x1F03);
   if (ext)
   {
      static const char *interest[] = { "GL_EXT_texture_compression_s3tc", "GL_KHR_texture_compression_astc_ldr",
         "GL_OES_compressed_ETC1_RGB8_texture", "GL_EXT_shader_framebuffer_fetch", "GL_ARM_shader_framebuffer_fetch",
         "GL_ARM_shader_framebuffer_fetch_depth_stencil", "GL_EXT_shader_pixel_local_storage", "GL_OES_depth24",
         "GL_OES_packed_depth_stencil", "GL_EXT_buffer_storage", "GL_EXT_texture_filter_anisotropic",
         "GL_EXT_geometry_shader", "GL_EXT_tessellation_shader", "GL_OES_texture_float", "GL_EXT_color_buffer_float",
         "GL_EXT_disjoint_timer_query", "GL_KHR_debug", "GL_EXT_multisampled_render_to_texture", "GL_OES_EGL_image_external",
         "GL_EXT_depth_clamp", "GL_OES_texture_stencil8", "GL_EXT_clip_cull_distance", "GL_EXT_shadow_samplers" };
      const char *p;
      for (p = ext; *p; p++) if (*p == ' ') n_ext++;
      printf("extensions: %d in all\n", n_ext + 1);
      for (i = 0; i < (int)(sizeof(interest) / sizeof(interest[0])); i++)
         printf("extension: %-48s %s\n", interest[i], strstr(ext, interest[i]) ? "yes" : "no");
      printf("all extensions: %s\n", ext);
   }
   cs = shader(0x91B9, "#version 310 es\nlayout(local_size_x = 1) in;\nvoid main() {}\n", 1);
   printf("compute shaders (ES 3.1): %s\n", cs ? "compile" : "not available");
   cs = shader(0x8DD9, "#version 320 es\nlayout(triangles) in; layout(triangle_strip, max_vertices = 3) out;\nvoid main() { EmitVertex(); }\n", 1);
   printf("geometry shaders (ES 3.2): %s\n", cs ? "compile" : "not available");
   (void)glGetError();

   /* OpenCL and Vulkan */
   {
      int (*clGetPlatformIDs)(unsigned, void **, unsigned *) = dlsym(lib, "clGetPlatformIDs");
      int (*clGetPlatformInfo)(void *, unsigned, size_t, void *, size_t *) = dlsym(lib, "clGetPlatformInfo");
      int (*clGetDeviceIDs)(void *, unsigned long long, unsigned, void **, unsigned *) = dlsym(lib, "clGetDeviceIDs");
      int (*clGetDeviceInfo)(void *, unsigned, size_t, void *, size_t *) = dlsym(lib, "clGetDeviceInfo");
      printf("Vulkan entry point in the driver: %s\n", dlsym(lib, "vkCreateInstance") ? "present" : "absent");
      if (clGetPlatformIDs && clGetPlatformInfo && clGetDeviceIDs && clGetDeviceInfo)
      {
         void *platform = NULL, *device = NULL;
         unsigned n = 0;
         char text[256] = "";
         int r = clGetPlatformIDs(1, &platform, &n);
         printf("OpenCL: platforms %u (result %d)\n", n, r);
         if (r == 0 && n)
         {
            clGetPlatformInfo(platform, 0x0901, sizeof(text) - 1, text, NULL);
            printf("OpenCL platform version: %s\n", text);
            n = 0;
            r = clGetDeviceIDs(platform, 4 /* GPU */, 1, &device, &n);
            if (r == 0 && n)
            {
               text[0] = 0; clGetDeviceInfo(device, 0x102B, sizeof(text) - 1, text, NULL); printf("OpenCL device: %s\n", text);
               text[0] = 0; clGetDeviceInfo(device, 0x102F, sizeof(text) - 1, text, NULL); printf("OpenCL device version: %s\n", text);
            }
            else
               printf("OpenCL: no GPU device (result %d)\n", r);
         }
      }
      else
         printf("OpenCL entry points: absent\n");
   }

   /* 3D-style drawing */
   program = glCreateProgram();
   glAttachShader(program, shader(0x8B31, "attribute vec3 pos; attribute vec2 uv; varying vec2 v; void main(){ v = uv; gl_Position = vec4(pos, 1.0); }", 0));
   glAttachShader(program, shader(0x8B30, "precision mediump float; varying vec2 v; uniform sampler2D t; void main(){ vec4 c = texture2D(t, v); if (c.a < 0.1) discard; gl_FragColor = c * vec4(0.9, 0.9, 0.9, 0.7); }", 0));
   glBindAttribLocation(program, 0, "pos");
   glBindAttribLocation(program, 1, "uv");
   glLinkProgram(program);
   glGetProgramiv(program, 0x8B82, &linked);
   if (!linked) { printf("3D test program did not link\n"); return 1; }
   glUseProgram(program);
   glUniform1i(glGetUniformLocation(program, "t"), 0);
   for (i = 0; i < 256 * 256; i++) { pixels[i * 4] = (uint8_t)i; pixels[i * 4 + 1] = (uint8_t)(i >> 8); pixels[i * 4 + 2] = (uint8_t)(i ^ (i >> 8)); pixels[i * 4 + 3] = 255; }
   glGenTextures(1, &tex);
   glBindTexture(0x0DE1, tex);
   glTexImage2D(0x0DE1, 0, 0x1908, 256, 256, 0, 0x1908, 0x1401, pixels);
   glGenerateMipmap(0x0DE1);
   glTexParameteri(0x0DE1, 0x2801, 0x2703);
   glTexParameteri(0x0DE1, 0x2800, 0x2601);

   printf("\n3D-style drawing (depth test, textured, last third blended), milliseconds a frame:\n");
   printf("  640x480,   1,000 draw calls x  8 triangles of ~24 px:  %6.2f ms\n", scene(640, 480, 1000, 8, 24, tex));
   printf("  640x480,   3,000 draw calls x  8 triangles of ~24 px:  %6.2f ms\n", scene(640, 480, 3000, 8, 24, tex));
   printf("  640x480,   3,000 draw calls x 16 triangles of ~48 px:  %6.2f ms\n", scene(640, 480, 3000, 16, 48, tex));
   printf("  1280x960,  3,000 draw calls x  8 triangles of ~48 px:  %6.2f ms\n", scene(1280, 960, 3000, 8, 48, tex));
   printf("  1280x960,  3,000 draw calls x 16 triangles of ~96 px:  %6.2f ms\n", scene(1280, 960, 3000, 16, 96, tex));
   printf("  1920x1440, 3,000 draw calls x 16 triangles of ~144 px: %6.2f ms\n", scene(1920, 1440, 3000, 16, 144, tex));
   printf("  2880x2160, 3,000 draw calls x 16 triangles of ~216 px: %6.2f ms\n", scene(2880, 2160, 3000, 16, 216, tex));
   printf("GL error at end: 0x%x\ndone\n", glGetError());
   return 0;
}
