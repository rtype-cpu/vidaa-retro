/* The part of the host program for emulators that draw with the GPU themselves (HOST_GL): Flycast,
 * for the Dreamcast. Included by host.c just before main().
 *
 * How it differs from the other systems: the picture thread is not used. This (the main) thread owns
 * the GPU context on the screen surface. The emulator draws each frame into an off-screen frame
 * buffer made here, at the console's own resolution; when it hands the frame over (gl_present), that
 * frame buffer's texture is drawn to the screen, scaled to the full height at 4:3, and presented.
 * The emulator keeps its own record of GPU state and puts it back at the start of each frame, so
 * the drawing here only has to set everything it relies on itself.
 *
 * Flycast runs the console on a second thread of its own ("threaded rendering"); each call to
 * retro_run waits for the next finished frame and passes on the sound made since the last call.
 * Writing that sound waits when the sound buffer is full, which is what keeps the game at 60 a
 * second, as on the other systems.
 */
GFN(void *, eglGetProcAddress, (const char *));
GFN(void, glGenFramebuffers, (int, unsigned *));
GFN(void, glBindFramebuffer, (unsigned, unsigned));
GFN(void, glFramebufferTexture2D, (unsigned, unsigned, unsigned, unsigned, int));
GFN(void, glGenRenderbuffers, (int, unsigned *));
GFN(void, glBindRenderbuffer, (unsigned, unsigned));
GFN(void, glRenderbufferStorage, (unsigned, unsigned, int, int));
GFN(void, glFramebufferRenderbuffer, (unsigned, unsigned, unsigned, unsigned));
GFN(unsigned, glCheckFramebufferStatus, (unsigned));
GFN(void, glBindVertexArray, (unsigned));
GFN(void, glBindBuffer, (unsigned, unsigned));
GFN(void, glDisable, (unsigned));
GFN(void, glActiveTexture, (unsigned));
GFN(void, glColorMask, (unsigned char, unsigned char, unsigned char, unsigned char));

extern void retro_set_controller_port_device(unsigned port, unsigned device);

static struct
{
   struct retro_hw_render_callback hw;
   int hw_set, ready, unloaded, update_due;
   unsigned fbo, tex, depth, fbo_w, fbo_h;
   unsigned program;
   int u_scale;
   unsigned dupes;
   const char *resolution;
} gl;

static uintptr_t gl_framebuffer(void) { return gl.fbo; }
static retro_proc_address_t gl_proc(const char *name)
{
   void *p = dlsym(gpu.lib, name);
   if (!p && eglGetProcAddress) p = eglGetProcAddress(name);
   return (retro_proc_address_t)p;
}

/* The emulator's requests that only this kind of emulator makes. Returns 1 when it answered. */
static int gl_environment(unsigned cmd, void *data, bool *result)
{
   switch (cmd)
   {
      case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
         *result = true;
         return 1;
      case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER:
         *(unsigned *)data = RETRO_HW_CONTEXT_OPENGLES3;
         *result = true;
         return 1;
      case RETRO_ENVIRONMENT_SET_HW_RENDER:
      {
         struct retro_hw_render_callback *cb = data;
         cb->get_current_framebuffer = gl_framebuffer;
         cb->get_proc_address = gl_proc;
         gl.hw = *cb;
         gl.hw_set = 1;
         *result = true;
         return 1;
      }
      case RETRO_ENVIRONMENT_GET_VARIABLE:
      {
         /* settings that differ from the emulator's defaults */
         static const struct { const char *key, *value; } set[] = {
            { "reicast_threaded_rendering", "enabled" },
            { "reicast_alpha_sorting", "per-triangle (normal)" },
            { "reicast_digital_triggers", "enabled" },      /* the pad's buttons stand in for the triggers */
            { "reicast_auto_skip_frame", "disabled" },
            { "reicast_emulate_bba", "disabled" }, { "reicast_upnp", "disabled" }, { "reicast_dcnet", "disabled" } };
         struct retro_variable *v = data;
         unsigned i;
         if (!v || !v->key)
            return 0;
         if (!strcmp(v->key, "reicast_internal_resolution"))
         {
            v->value = gl.resolution ? gl.resolution : "640x480";
            *result = true;
            return 1;
         }
         for (i = 0; i < sizeof(set) / sizeof(set[0]); i++)
            if (!strcmp(v->key, set[i].key)) { v->value = set[i].value; *result = true; return 1; }
         return 0;
      }
      case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
         /* Flycast only plugs the memory card into the pad when it re-reads its settings after the
          * first start-up, so say "settings changed" once, after the pad has been connected. Without
          * this the game finds no memory card and cannot save. */
         *(bool *)data = gl.update_due != 0;
         gl.update_due = 0;
         *result = true;
         return 1;
      default:
         return 0;
   }
}

/* After the game is loaded and the screen surface exists: the GPU context, the frame buffer the
 * emulator draws into, and the program that puts it on screen. */
static int gl_begin(IDirectFBSurface *target)
{
   static const float corners[] = { -1, -1,   1, -1,   -1, 1,   1, 1 };
   struct retro_system_av_info av;
   unsigned vs, fs;
   int linked = 0;

   (void)corners;
   if (!gl.hw_set) { printf("GPU: the emulator did not ask for a GPU context\n"); return 0; }
   if (!gpu_start(target)) { printf("GPU: no context on the screen surface; this emulator cannot run without it\n"); return 0; }
   gpu.missing = 0;
   GLOAD(eglGetProcAddress); GLOAD(glGenFramebuffers); GLOAD(glBindFramebuffer); GLOAD(glFramebufferTexture2D);
   GLOAD(glGenRenderbuffers); GLOAD(glBindRenderbuffer); GLOAD(glRenderbufferStorage); GLOAD(glFramebufferRenderbuffer);
   GLOAD(glCheckFramebufferStatus); GLOAD(glBindVertexArray); GLOAD(glBindBuffer); GLOAD(glDisable);
   GLOAD(glActiveTexture); GLOAD(glColorMask);
   if (gpu.missing)
      return 0;

   memset(&av, 0, sizeof(av));
   retro_get_system_av_info(&av);
   gl.fbo_w = av.geometry.max_width > 640 ? av.geometry.max_width : 640;
   gl.fbo_h = av.geometry.max_height > 480 ? av.geometry.max_height : 480;
   printf("emulator picture %ux%u (frame buffer %ux%u), %.2f frames a second, sound %.0f Hz\n", av.geometry.base_width,
          av.geometry.base_height, gl.fbo_w, gl.fbo_h, av.timing.fps, av.timing.sample_rate);

   glGenFramebuffers(1, &gl.fbo);
   glBindFramebuffer(0x8D40, gl.fbo);
   glGenTextures(1, &gl.tex);
   glBindTexture(G_TEXTURE_2D, gl.tex);
   glTexImage2D(G_TEXTURE_2D, 0, 0x1908, (int)gl.fbo_w, (int)gl.fbo_h, 0, 0x1908, 0x1401, NULL);
   glTexParameteri(G_TEXTURE_2D, G_TEXTURE_MIN_FILTER, G_LINEAR);
   glTexParameteri(G_TEXTURE_2D, G_TEXTURE_MAG_FILTER, G_LINEAR);
   glTexParameteri(G_TEXTURE_2D, G_TEXTURE_WRAP_S, G_CLAMP_TO_EDGE);
   glTexParameteri(G_TEXTURE_2D, G_TEXTURE_WRAP_T, G_CLAMP_TO_EDGE);
   glFramebufferTexture2D(0x8D40, 0x8CE0, G_TEXTURE_2D, gl.tex, 0);
   if (gl.hw.depth)
   {
      glGenRenderbuffers(1, &gl.depth);
      glBindRenderbuffer(0x8D41, gl.depth);
      glRenderbufferStorage(0x8D41, gl.hw.stencil ? 0x88F0 /* depth 24 + stencil 8 */ : 0x81A6, (int)gl.fbo_w, (int)gl.fbo_h);
      glFramebufferRenderbuffer(0x8D40, 0x8D00, 0x8D41, gl.depth);
      if (gl.hw.stencil)
         glFramebufferRenderbuffer(0x8D40, 0x8D20, 0x8D41, gl.depth);
   }
   if (glCheckFramebufferStatus(0x8D40) != 0x8CD5) { printf("GPU: the frame buffer is not complete\n"); return 0; }
   glClear(G_COLOR_BUFFER_BIT);
   glBindFramebuffer(0x8D40, 0);

   /* the emulator's picture is in the bottom-left part of the texture: scale says how much of it */
   vs = gpu_shader(G_VERTEX_SHADER,
      "attribute vec2 pos; uniform vec2 scale; varying vec2 uv;"
      "void main(){ uv = (pos * 0.5 + 0.5) * scale; gl_Position = vec4(pos, 0.0, 1.0); }");
   fs = gpu_shader(G_FRAGMENT_SHADER,
      "precision mediump float; varying highp vec2 uv; uniform sampler2D game;"
      "void main(){ gl_FragColor = vec4(texture2D(game, uv).rgb, 1.0); }");
   gl.program = glCreateProgram();
   if (!vs || !fs) { printf("GPU: a shader did not compile\n"); return 0; }
   glAttachShader(gl.program, vs);
   glAttachShader(gl.program, fs);
   glBindAttribLocation(gl.program, 0, "pos");
   glLinkProgram(gl.program);
   glGetProgramiv(gl.program, G_LINK_STATUS, &linked);
   if (!linked) { printf("GPU: program did not link\n"); return 0; }
   glUseProgram(gl.program);
   glUniform1i(glGetUniformLocation(gl.program, "game"), 0);
   gl.u_scale = glGetUniformLocation(gl.program, "scale");

   retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
   gl.update_due = 1;
   if (gl.hw.context_reset)
      gl.hw.context_reset();
   gl.ready = 1;
   return 1;
}

/* Called by the emulator at the end of each retro_run. data is NULL when it has no new frame. */
static void gl_present(const void *data, unsigned w, unsigned h)
{
   static const float corners[] = { -1, -1,   1, -1,   -1, 1,   1, 1 };
   int out_h, out_w;
   double t0, t1, t2;

   if (!gl.ready)
      return;
   picture = (const uint16_t *)corners;              /* tells the main loop that frames are arriving */
   width = w;
   height = h;
   if (!data) { gl.dupes++; return; }
   if (w > gl.fbo_w) w = gl.fbo_w;
   if (h > gl.fbo_h) h = gl.fbo_h;

   t0 = now();
   out_h = SURFACE_H;
   out_w = SURFACE_H * 4 / 3;
   glBindFramebuffer(0x8D40, 0);
   glBindVertexArray(0);
   glBindBuffer(0x8892, 0);
   glDisable(0x0B71);                                /* depth test */
   glDisable(0x0B90);                                /* stencil test */
   glDisable(0x0C11);                                /* scissor */
   glDisable(0x0BE2);                                /* blend */
   glDisable(0x0B44);                                /* cull */
   glColorMask(1, 1, 1, 1);
   glUseProgram(gl.program);
   glActiveTexture(0x84C0);
   glBindTexture(G_TEXTURE_2D, gl.tex);
   glVertexAttribPointer(0, 2, G_FLOAT, 0, 8, corners);
   glEnableVertexAttribArray(0);
   glUniform2f(gl.u_scale, (float)w / (float)gl.fbo_w, (float)h / (float)gl.fbo_h);
   glViewport(0, 0, SURFACE_W, SURFACE_H);
   glClearColor(0, 0, 0, 1);
   glClear(G_COLOR_BUFFER_BIT);
   glViewport((SURFACE_W - out_w) / 2, 0, out_w, out_h);
   glDrawArrays(G_TRIANGLE_STRIP, 0, 4);
   t1 = now();
   if (!eglSwapBuffers(gpu.display, gpu.surface))
   {
      if (++refused == 1) printf("GPU: present failed (0x%x)\n", eglGetError());
      if (refused > 30) show_failed = 1;
   }
   else
      shown++;
   t2 = now();
   copy_time += t1 - t0;
   flip_time += t2 - t1;
}

/* Before the screen surface is given back: the emulator frees what it made on the GPU, then the
 * context goes. */
static void gl_end(void)
{
   if (gl.unloaded)
      return;
   gl.unloaded = 1;
   if (gl.ready && gl.hw.context_destroy)
      gl.hw.context_destroy();
   gl.ready = 0;
   retro_unload_game();
   if (gpu.on || gpu.display)
      gpu_stop();
}
