/* Joins the TV's shared DirectFB graphics system as one more app.
 *
 *   dfbtest probe      connect, print what it finds and the function tables. Draws nothing.
 *   dfbtest window     also create an invisible window and print its function table.
 *   dfbtest surface    also get the window's drawing surface and print its function table.
 *   dfbtest show [s]   show a test picture in that window for s seconds (default 5), then leave.
 *
 * The TV's library is loaded at run time; only the public 1.4.2 headers are used to build this.
 *   dfbtest show s forcedry   set the flag the TV's present function wants (bit 0x20000 of our own
 *                             window surface), present one frame while invisible, then leave.
 *   dfbtest show s force      the same, and make the window visible once a frame is accepted.
 *
 * A built-in alarm ends the program if anything hangs.
 */
#include <dlfcn.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <directfb.h>

typedef DFBResult (*init_fn)(int *, char **[]);
typedef DFBResult (*create_fn)(IDirectFB **);

#define CHECK(call)                                                                     \
   do {                                                                                 \
      DFBResult r_ = (call);                                                            \
      printf("  %-52.52s -> %d\n", #call, (int)r_);                                     \
      if (r_ != DFB_OK) { printf("stopping\n"); goto done; }                            \
   } while (0)

/* The vendor may have changed these structures. Compare the size it allocated with the size the
 * public headers expect; a clear difference means calls could land on the wrong functions. */
static int layout(const char *name, void *interface, size_t expected)
{
   size_t got = malloc_usable_size(interface);
   int ok = got >= expected;
   printf("layout %-22s needs %zu bytes, allocated %zu: %s\n", name, expected, got, ok ? "large enough" : "TOO SMALL");
   return ok;
}

/* "dump" mode: list where each slot of an interface points, as an offset inside the library, so the
 * order can be compared with the public source before calling anything. */
static void dump(const char *name, void *interface, const char *base)
{
   void **slot = interface;
   size_t i, count = malloc_usable_size(interface) / sizeof(void *);
   for (i = 0; i < count; i++)
   {
      Dl_info info;
      const char *symbol = "";
      memset(&info, 0, sizeof(info));
      if (slot[i] && dladdr(slot[i], &info) && info.dli_fbase)
      {
         if (info.dli_sname && (char *)info.dli_saddr + 2 > (char *)slot[i]) symbol = info.dli_sname;
         printf("slot %s %u offset %lx %s %s\n", name, (unsigned)i, (unsigned long)((char *)slot[i] - (char *)info.dli_fbase),
                (const char *)info.dli_fbase == base ? "dfb" : "other", symbol);
      }
      else
         printf("slot %s %u value %p\n", name, (unsigned)i, slot[i]);
   }
}

static double now(void)
{
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return t.tv_sec + t.tv_nsec / 1e9;
}

int main(int argc, char **argv)
{
   IDirectFB *dfb = NULL;
   IDirectFBDisplayLayer *layer = NULL;
   IDirectFBWindow *window = NULL;
   IDirectFBSurface *surface = NULL;
   static union { DFBGraphicsDeviceDescription d; char room[4096]; } device_box;
   static union { DFBDisplayLayerConfig c; char room[1024]; } config_box;
   static union { DFBWindowDescription w; char room[1024]; } window_box;
#define device device_box.d
#define config config_box.c
#define wd window_box.w
   const char *mode = argc > 1 ? argv[1] : "probe";
   int stage = !strcmp(mode, "show") ? 3 : !strcmp(mode, "surface") ? 2 : !strcmp(mode, "window") || !strcmp(mode, "peek") ? 1 : 0;
   Dl_info self;
   int secs = argc > 2 ? atoi(argv[2]) : 5;
   void *lib;
   init_fn init;
   create_fn create;
   int ok = 1, result = 1;
   int force = argc > 3 && !strcmp(argv[3], "force"), dry = argc > 3 && !strcmp(argv[3], "forcedry");
   unsigned *forced = NULL, original = 0;

   setvbuf(stdout, NULL, _IONBF, 0);
   if (secs < 1 || secs > 20)
      secs = 5;
   alarm(secs + 15);

   lib = dlopen("libdirectfb-1.4.so.0", RTLD_NOW | RTLD_GLOBAL);
   if (!lib) { printf("cannot load the graphics library: %s\n", dlerror()); return 1; }
   init = (init_fn)dlsym(lib, "DirectFBInit");
   create = (create_fn)dlsym(lib, "DirectFBCreate");
   if (!init || !create) { printf("functions missing\n"); return 1; }

   CHECK(init(NULL, NULL));
   CHECK(create(&dfb));
   ok &= layout("IDirectFB", dfb, sizeof(*dfb));
   memset(&self, 0, sizeof(self));
   dladdr((void *)create, &self);
   if (stage == 0) dump("IDirectFB", dfb, self.dli_fbase);
   memset(&device, 0, sizeof(device));
   CHECK(dfb->GetDeviceDescription(dfb, &device));
   printf("graphics device: \"%.40s\" by \"%.40s\"\n", device.name, device.vendor);
   /* The TV keeps its apps' windows on its second layer, so the layer can be chosen: DFB_LAYER=1 */
   CHECK(dfb->GetDisplayLayer(dfb, getenv("DFB_LAYER") ? atoi(getenv("DFB_LAYER")) : DLID_PRIMARY, &layer));
   ok &= layout("IDirectFBDisplayLayer", layer, sizeof(*layer));
   if (stage == 0) dump("IDirectFBDisplayLayer", layer, self.dli_fbase);
   memset(&config, 0, sizeof(config));
   CHECK(layer->GetConfiguration(layer, &config));
   printf("main screen layer: %d x %d, pixel format 0x%08x\n", config.width, config.height, (unsigned)config.pixelformat);
   if (config.width < 320 || config.width > 8192 || config.height < 240 || config.height > 4320)
      ok = 0;
   if (!ok) { printf("the library does not match the public headers closely enough; not drawing\n"); goto done; }

   if (stage >= 1)
   {
      int w = 960, h = 540, frames = 0, presented = 0, x, y, pitch;
      void *pixels;
      double start;

      memset(&window_box, 0, sizeof(window_box));
      wd.flags = DWDESC_POSX | DWDESC_POSY | DWDESC_WIDTH | DWDESC_HEIGHT | DWDESC_PIXELFORMAT | DWDESC_CAPS;
      wd.caps = DWCAPS_DOUBLEBUFFER;
      wd.posx = (config.width - w) / 2;
      wd.posy = (config.height - h) / 2;
      wd.width = w;
      wd.height = h;
      /* match the layer's own pixel format, as the TV's app windows do */
      wd.pixelformat = getenv("DFB_LAYER") ? config.pixelformat : DSPF_ARGB;
      if (!strcmp(mode, "peek"))
      {
         /* Invisible windows (opacity stays 0) made in several ways. For each, report the two
          * values the TV's present function tests before refusing, and what presenting returns. */
         static const struct { unsigned caps, surface_caps; const char *name; } kinds[] = {
            { DWCAPS_NONE, 0, "plain" },
            { DWCAPS_DOUBLEBUFFER, 0, "double buffered" },
            { DWCAPS_ALPHACHANNEL | DWCAPS_DOUBLEBUFFER, 0, "alpha, double buffered" },
            { DWCAPS_NODECORATION, DSCAPS_DOUBLE, "surface double" },
            { DWCAPS_NODECORATION, DSCAPS_TRIPLE, "surface triple" },
            { DWCAPS_NODECORATION, DSCAPS_VIDEOONLY | DSCAPS_DOUBLE, "surface video memory" },
            { DWCAPS_NODECORATION, 0x00020000, "surface flag 0x20000" },
            { DWCAPS_NODECORATION, 0x00020000 | DSCAPS_DOUBLE, "surface flag 0x20000, double" },
         };
         unsigned k;
         for (k = 0; k < sizeof(kinds) / sizeof(kinds[0]); k++)
         {
            IDirectFBWindow *wi = NULL;
            IDirectFBSurface *su = NULL;
            DFBResult r;
            wd.flags = DWDESC_POSX | DWDESC_POSY | DWDESC_WIDTH | DWDESC_HEIGHT | DWDESC_PIXELFORMAT | DWDESC_CAPS;
            wd.caps = kinds[k].caps;
            wd.surface_caps = kinds[k].surface_caps;
            if (kinds[k].surface_caps)
               wd.flags |= DWDESC_SURFACE_CAPS;
            r = layer->CreateWindow(layer, &wd, &wi);
            if (r != DFB_OK) { printf("%-32s create refused %d\n", kinds[k].name, (int)r); continue; }
            r = wi->GetSurface(wi, &su);
            if (r == DFB_OK)
            {
               char *data = *(char **)su;                     /* the interface's private data */
               char *core = data ? *(char **)(data + 104) : NULL;
               char *own = data ? *(char **)(data + 1120) : NULL;
               unsigned flags = core ? *(unsigned *)(core + 216) : 0;
               unsigned region = own ? *(unsigned *)(own + 384) : 0;
               r = su->Flip(su, NULL, DSFLIP_NONE);
               printf("%-32s surface word 0x%08x (bit 0x20000 %s), window word 0x%08x, present -> %d%s\n",
                      kinds[k].name, flags, flags & 0x20000 ? "set" : "clear", region, (int)r,
                      r == DFB_OK ? "  ACCEPTED" : "");
               su->Release(su);
            }
            wi->Destroy(wi);
            wi->Release(wi);
         }
         result = 0;
         goto done;
      }
      CHECK(layer->CreateWindow(layer, &wd, &window));
      ok &= layout("IDirectFBWindow", window, sizeof(*window));
      if (stage == 1) { dump("IDirectFBWindow", window, self.dli_fbase); result = 0; goto done; }
      CHECK(window->GetSurface(window, &surface));
      ok &= layout("IDirectFBSurface", surface, sizeof(*surface));
      if (!ok) { printf("window layout differs; leaving\n"); goto done; }
      if (stage == 2) { dump("IDirectFBSurface", surface, self.dli_fbase); result = 0; goto done; }
      CHECK(window->SetStackingClass(window, DWSC_UPPER));
      if (!force && !dry)
      {
         CHECK(window->SetOpacity(window, 0xff));
         CHECK(window->RaiseToTop(window));
      }
      {
         DFBSurfaceCapabilities caps = DSCAPS_NONE;
         CHECK(surface->GetCapabilities(surface, &caps));
         printf("surface capabilities 0x%08x\n", (unsigned)caps);
      }
      if (force || dry)
      {
         /* Same two steps the library takes: private data, then the shared surface record. Only go on
          * if the word there is what earlier runs saw for this kind of window. */
         char *data = *(char **)surface;
         char *core = data ? *(char **)(data + 104) : NULL;
         unsigned *word = core ? (unsigned *)(core + 216) : NULL;
         if (!word || (*word != 0x18 && *word != 0x08))
         {
            printf("surface word is not as expected (0x%08x); not forcing\n", word ? *word : 0);
            goto done;
         }
         original = *word;
         forced = word;
         *forced = original | 0x20000;
         printf("surface word 0x%08x forced to 0x%08x\n", original, *forced);
      }

      start = now();
      while (now() - start < secs)
      {
         DFBResult r = surface->Lock(surface, DSLF_WRITE, &pixels, &pitch);
         if (r != DFB_OK) { printf("lock failed %d\n", (int)r); goto done; }
         for (y = 0; y < h; y++)
         {
            static const unsigned bars[8] = { 0xffffffff, 0xffffff00, 0xff00ffff, 0xff00ff00,
                                              0xffff00ff, 0xffff0000, 0xff0000ff, 0xff202020 };
            unsigned *row = (unsigned *)((char *)pixels + y * pitch);
            int box = (frames * 8) % (w - 80);
            for (x = 0; x < w; x++)
               row[x] = y < h * 2 / 3 ? bars[x * 8 / w]
                        : (x >= box && x < box + 80 ? 0xffffffff : 0xff101830);
         }
         {
            DFBResult u = surface->Unlock(surface);
            if (frames == 0)
            {
               const char *(*text)(DFBResult) = (const char *(*)(DFBResult))dlsym(lib, "DirectFBErrorString");
               void *p2;
               int pitch2;
               DFBResult l2 = surface->Lock(surface, DSLF_READ, &p2, &pitch2);
               DFBResult u2 = surface->Unlock(surface);
               printf("first unlock %d, second lock %d, second unlock %d (pitch %d)\n", (int)u, (int)l2, (int)u2, pitch);
               if (text)
                  printf("meaning of 422552493: %s | of 422552497: %s\n", text((DFBResult)422552493), text((DFBResult)422552497));
            }
         }
         /* Present the frame. If the TV refuses, carry on: report it and see whether it still appears. */
         r = surface->Flip(surface, NULL, DSFLIP_NONE);
         if (r != DFB_OK)
         {
            if (frames == 0)
            {
               DFBRegion whole = { 0, 0, w - 1, h - 1 };
               printf("flip refused: %d\n", (int)r);
               printf("flip of a region: %d\n", (int)surface->Flip(surface, &whole, DSFLIP_NONE));
            }
            if (frames % 30 == 29) window->RaiseToTop(window);
         }
         else
         {
            presented++;
            if (force && presented == 1)
            {
               printf("first frame accepted; making the window visible\n");
               CHECK(window->SetOpacity(window, 0xff));
               CHECK(window->RaiseToTop(window));
            }
         }
         if (dry || (force && !presented))
         {
            printf("one forced present -> %d%s\n", (int)r, r == DFB_OK ? "  ACCEPTED" : "");
            frames++;
            break;
         }
         usleep(15000);   /* pace the loop in case showing a frame does not wait for the screen */
         frames++;
      }
      printf("drew %d frames in %.1f s = %.1f a second; %d accepted for presenting\n",
             frames, now() - start, frames / (now() - start), presented);
      window->SetOpacity(window, 0);
   }
   result = 0;

done:
   if (getenv("DFB_HOLD")) sleep(atoi(getenv("DFB_HOLD")) % 15);   /* stay connected so dfbdump can see us */
   if (forced) { *forced = original; printf("surface word put back\n"); }
   if (surface) surface->Release(surface);
   if (window) { if (stage >= 2) window->Destroy(window); window->Release(window); }
   if (layer) layer->Release(layer);
   if (dfb) dfb->Release(dfb);
   printf("disconnected, exit %d\n", result);
   return result;
}
