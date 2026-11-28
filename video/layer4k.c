/* Can the TV's graphics layer be run at 3840x2160?
 *
 * usage: layer4k test                 only asks whether the sizes would be accepted; changes nothing
 *        layer4k set <layer> <w> <h> <seconds>
 *                                     takes administrative control of that DirectFB layer, sets the
 *                                     size, reports what the hardware layers say, waits, and puts
 *                                     the old size back
 *
 * Function positions (SetCooperativeLevel, GetConfiguration, TestConfiguration, SetConfiguration)
 * were checked against the TV's library with dfb/check_table.py.
 */
#include <dlfcn.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <directfb.h>

static volatile sig_atomic_t stop_asked;
static void on_stop(int sig) { (void)sig; stop_asked = 1; }

typedef union { DFBDisplayLayerConfig c; char room[1024]; } config_box;

static int (*GetLayerHandle)(uint32_t *, uint32_t *);
static int (*LayerGetSize)(uint32_t, uint32_t *, uint32_t *);
static int (*LayerGetCustomSize)(uint32_t, void *);
static int (*GetLayerIsEnabled)(uint32_t, uint8_t *);

static void hardware_report(const char *when)
{
   uint32_t n;
   if (!GetLayerHandle)
      return;
   for (n = 0; n < 2; n++)
   {
      uint32_t query = n, handle = 0, w = 0, h = 0, custom[6] = { 0 };
      uint8_t on = 0;
      if (GetLayerHandle(&query, &handle) != 0 || !handle)
         continue;
      LayerGetSize(handle, &w, &h);
      LayerGetCustomSize(handle, custom);
      GetLayerIsEnabled(handle, &on);
      printf("  %s: hardware layer %u %s, size %ux%u, source %ux%u shown at %ux%u\n", when, n, on ? "on" : "off", w, h,
             custom[2], custom[3], custom[4], custom[5]);
   }
}

int main(int argc, char **argv)
{
   static IDirectFB *dfb;
   DFBResult (*init)(int *, char **[]);
   DFBResult (*create)(IDirectFB **);
   void *lib, *mi;
   int set = argc == 6 && !strcmp(argv[1], "set");
   int result = 1;

   int restore = argc == 2 && !strcmp(argv[1], "restore");
   if (!(argc == 2 && !strcmp(argv[1], "test")) && !set && !restore)
   {
      fprintf(stderr, "usage: %s test | set layer width height seconds\n", argv[0]);
      return 2;
   }
   setvbuf(stdout, NULL, _IOLBF, 0);
   signal(SIGTERM, on_stop);
   signal(SIGINT, on_stop);
   signal(SIGHUP, on_stop);
   alarm(90);
   lib = dlopen("libdirectfb-1.4.so.0", RTLD_NOW | RTLD_GLOBAL);
   if (!lib) { printf("cannot load the graphics library: %s\n", dlerror()); return 1; }
   init = (DFBResult (*)(int *, char **[]))dlsym(lib, "DirectFBInit");
   create = (DFBResult (*)(IDirectFB **))dlsym(lib, "DirectFBCreate");
   if (!init || !create || init(NULL, NULL) != DFB_OK || create(&dfb) != DFB_OK) { printf("could not join the graphics system\n"); return 1; }
   mi = dlopen("libmi.so", RTLD_NOW | RTLD_NOLOAD);
   if (mi)
   {
      GetLayerHandle = dlsym(mi, "MI_OSD_GetLayerHandle");
      LayerGetSize = dlsym(mi, "MI_OSD_LayerGetSize");
      LayerGetCustomSize = dlsym(mi, "MI_OSD_LayerGetCustomSize");
      GetLayerIsEnabled = dlsym(mi, "MI_OSD_GetLayerIsEnabled");
      if (!LayerGetSize || !LayerGetCustomSize || !GetLayerIsEnabled) GetLayerHandle = NULL;
   }
   printf("joined the graphics system\n");

   if (!set)
   {
      static const int sizes[][2] = { { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 } };
      int id, k;
      for (id = restore ? 1 : 0; id >= 0 && id < 2; id += restore ? -1 : 1)
      {
         IDirectFBDisplayLayer *layer = NULL;
         static config_box now;
         if (dfb->GetDisplayLayer(dfb, id, &layer) != DFB_OK || !layer) { printf("layer %d: not available\n", id); continue; }
         memset(&now, 0, sizeof(now));
         layer->GetConfiguration(layer, &now.c);
         printf("layer %d now: %dx%d, format 0x%08x, buffer mode %d, options 0x%x\n", id, now.c.width, now.c.height,
                (unsigned)now.c.pixelformat, (int)now.c.buffermode, (unsigned)now.c.options);
         for (k = 0; k < (restore ? 1 : 3); k++)
         {
            static config_box ask;
            DFBDisplayLayerConfigFlags failed = 0;
            DFBResult r;
            memset(&ask, 0, sizeof(ask));
            ask.c.flags = DLCONF_WIDTH | DLCONF_HEIGHT;
            ask.c.width = sizes[k][0];
            ask.c.height = sizes[k][1];
            r = layer->TestConfiguration(layer, &ask.c, &failed);
            printf("  would %dx%d be accepted? result %d, failed fields 0x%x -> %s\n", sizes[k][0], sizes[k][1], (int)r,
                   (unsigned)failed, r == DFB_OK ? "YES" : "no");
         }
         layer->Release(layer);
      }
      hardware_report("hardware");
      result = 0;
   }
   else
   {
      int id = atoi(argv[2]), w = atoi(argv[3]), h = atoi(argv[4]), seconds = atoi(argv[5]), i;
      IDirectFBDisplayLayer *layer = NULL;
      static config_box old, ask, got;
      DFBResult r;
      if (seconds < 1 || seconds > 30) seconds = 10;
      if (dfb->GetDisplayLayer(dfb, id, &layer) != DFB_OK || !layer) { printf("layer %d: not available\n", id); goto done; }
      memset(&old, 0, sizeof(old));
      r = layer->GetConfiguration(layer, &old.c);
      printf("layer %d before: %dx%d (result %d)\n", id, old.c.width, old.c.height, (int)r);
      hardware_report("before");
      r = layer->SetCooperativeLevel(layer, DLSCL_ADMINISTRATIVE);
      printf("administrative control: result %d\n", (int)r);
      if (r != DFB_OK) { layer->Release(layer); goto done; }
      memset(&ask, 0, sizeof(ask));
      ask.c.flags = DLCONF_WIDTH | DLCONF_HEIGHT;
      ask.c.width = w;
      ask.c.height = h;
      r = layer->SetConfiguration(layer, &ask.c);
      printf("set %dx%d: result %d\n", w, h, (int)r);
      memset(&got, 0, sizeof(got));
      layer->GetConfiguration(layer, &got.c);
      printf("layer %d reports: %dx%d\n", id, got.c.width, got.c.height);
      hardware_report("after set");
      for (i = 0; i < seconds * 10 && !stop_asked; i++)
         usleep(100000);
      memset(&ask, 0, sizeof(ask));
      ask.c.flags = DLCONF_WIDTH | DLCONF_HEIGHT;
      ask.c.width = old.c.width;
      ask.c.height = old.c.height;
      r = layer->SetConfiguration(layer, &ask.c);
      printf("put back %dx%d: result %d\n", old.c.width, old.c.height, (int)r);
      memset(&got, 0, sizeof(got));
      layer->GetConfiguration(layer, &got.c);
      printf("layer %d reports: %dx%d\n", id, got.c.width, got.c.height);
      hardware_report("after restore");
      r = layer->SetCooperativeLevel(layer, DLSCL_SHARED);
      printf("control given back: result %d\n", (int)r);
      layer->Release(layer);
      result = 0;
   }

done:
   if (dfb) dfb->Release(dfb);
   printf("done, exit %d\n", result);
   return result;
}
