/* Query-only test of the TV maker's graphics-layer and display interfaces (libmi.so).
 *
 * It asks questions and changes nothing: which graphics layers exist, how big they are, what the
 * layer hardware says it can do, and what the display reports. The aim is to learn whether a
 * graphics layer larger than 1920x1080 is possible.
 *
 * The program joins the TV's graphics system first (as dfbdump does), because that is what
 * initialises the maker's library inside a process; it makes no window.
 *
 * Argument shapes were recovered from the library's machine code (tools/armdis.py, tools/mi_map.py):
 *   MI_OSD_GetLayerHandle(u32 *query, u32 *handle)          query = layer number
 *   MI_OSD_LayerGetSize(handle, u32 *width, u32 *height)
 *   MI_OSD_LayerGetCustomSize(handle, 24-byte struct)
 *   MI_OSD_LayerQueryCapability(handle, type, void *out)
 *   MI_OSD_GetLayerIsEnabled(...), MI_DISP_GetCaps(32-byte struct)
 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <directfb.h>

static void dump(const char *label, const void *data, int bytes)
{
   const uint32_t *w = data;
   int i;
   printf("%s:", label);
   for (i = 0; i < bytes / 4; i++)
      printf(" %08x", w[i]);
   printf("\n");
}

/* how many leading bytes of a buffer pre-filled with 0xAA were changed */
static int written(const uint8_t *buf, int size)
{
   int last = -1, i;
   for (i = 0; i < size; i++)
      if (buf[i] != 0xAA)
         last = i;
   return last + 1;
}

int main(void)
{
   static IDirectFB *dfb;
   DFBResult (*init)(int *, char **[]);
   DFBResult (*create)(IDirectFB **);
   void *dfblib, *mi;
   int (*GetLayerHandle)(uint32_t *, uint32_t *);
   int (*LayerGetSize)(uint32_t, uint32_t *, uint32_t *);
   int (*LayerGetCustomSize)(uint32_t, void *);
   int (*LayerQueryCapability)(uint32_t, uint32_t, void *);
   int (*DispGetCaps)(void *);
   int (*GetLayerIsEnabled)(uint32_t, uint8_t *);
   int (*GetLayerZorder)(void *);
   uint32_t layer;

   setvbuf(stdout, NULL, _IOLBF, 0);
   alarm(30);
   dfblib = dlopen("libdirectfb-1.4.so.0", RTLD_NOW | RTLD_GLOBAL);
   if (!dfblib) { printf("cannot load the graphics library: %s\n", dlerror()); return 1; }
   init = (DFBResult (*)(int *, char **[]))dlsym(dfblib, "DirectFBInit");
   create = (DFBResult (*)(IDirectFB **))dlsym(dfblib, "DirectFBCreate");
   if (!init || !create || init(NULL, NULL) != DFB_OK || create(&dfb) != DFB_OK) { printf("could not join the graphics system\n"); return 1; }
   printf("joined the graphics system\n");

   mi = dlopen("libmi.so", RTLD_NOW | RTLD_NOLOAD);
   printf("libmi.so already loaded in this process: %s\n", mi ? "yes" : "no");
   if (!mi)
      mi = dlopen("libmi.so", RTLD_NOW);
   if (!mi) { printf("cannot load libmi.so: %s\n", dlerror()); goto done; }
   GetLayerHandle = dlsym(mi, "MI_OSD_GetLayerHandle");
   LayerGetSize = dlsym(mi, "MI_OSD_LayerGetSize");
   LayerGetCustomSize = dlsym(mi, "MI_OSD_LayerGetCustomSize");
   LayerQueryCapability = dlsym(mi, "MI_OSD_LayerQueryCapability");
   DispGetCaps = dlsym(mi, "MI_DISP_GetCaps");
   GetLayerIsEnabled = dlsym(mi, "MI_OSD_GetLayerIsEnabled");
   GetLayerZorder = dlsym(mi, "MI_OSD_Get_LayerZorder");
   if (!GetLayerHandle || !LayerGetSize || !LayerGetCustomSize || !LayerQueryCapability || !DispGetCaps) { printf("functions missing\n"); goto done; }

   for (layer = 0; layer < 6; layer++)
   {
      uint32_t query = layer, handle = 0, w = 0, h = 0, type;
      uint32_t custom[6];
      int r = GetLayerHandle(&query, &handle);
      printf("\nlayer %u: handle 0x%x (result %d)\n", layer, handle, r);
      if (r != 0 || !handle)
         continue;
      if (GetLayerIsEnabled)
      {
         uint8_t on = 0xEE;
         r = GetLayerIsEnabled(handle, &on);
         printf("  enabled: %u (result %d)\n", on, r);
      }
      r = LayerGetSize(handle, &w, &h);
      printf("  size %ux%u (result %d)\n", w, h, r);
      memset(custom, 0, sizeof(custom));
      r = LayerGetCustomSize(handle, custom);
      printf("  custom size result %d;", r);
      dump("", custom, sizeof(custom));
      for (type = 0; type < 5; type++)
      {
         static uint8_t out[512];
         int n;
         memset(out, 0xAA, sizeof(out));
         r = LayerQueryCapability(handle, type, out);
         n = written(out, sizeof(out));
         if (r == 0 || n)
         {
            printf("  capability %u: result %d, %d bytes written;", type, r, n);
            dump("", out, n > 64 ? 64 : (n + 3) & ~3);
         }
      }
   }

   if (GetLayerZorder)
   {
      uint32_t z[3] = { 0, 0, 0 };
      int r = GetLayerZorder(z);
      printf("\nlayer order: result %d;", r);
      dump("", z, sizeof(z));
   }
   {
      /* what DirectFB itself reports for its layers 0 and 1 */
      int n;
      for (n = 0; n < 2; n++)
      {
         static union { DFBDisplayLayerConfig c; char room[1024]; } box;
         IDirectFBDisplayLayer *l = NULL;
         if (dfb->GetDisplayLayer(dfb, n, &l) == DFB_OK && l)
         {
            memset(&box, 0, sizeof(box));
            if (l->GetConfiguration(l, &box.c) == DFB_OK)
               printf("DirectFB layer %d: %dx%d, pixel format 0x%08x, buffer mode %d, options 0x%x\n", n, box.c.width, box.c.height,
                      (unsigned)box.c.pixelformat, (int)box.c.buffermode, (unsigned)box.c.options);
            l->Release(l);
         }
      }
   }
   {
      uint32_t caps[8];
      int r;
      memset(caps, 0, sizeof(caps));
      r = DispGetCaps(caps);
      printf("\ndisplay capabilities: result %d;", r);
      dump("", caps, sizeof(caps));
   }

done:
   if (dfb) dfb->Release(dfb);
   printf("done\n");
   return 0;
}
