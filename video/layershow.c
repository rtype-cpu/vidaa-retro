/* Switches a hardware graphics layer on (MI_OSD_LayerShow) and reports the layers' state.
 * usage: layershow <hardware layer number>      or: layershow report
 * Joins the TV's graphics system first, which is what initialises the maker's library. */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <directfb.h>

int main(int argc, char **argv)
{
   static IDirectFB *dfb;
   DFBResult (*init)(int *, char **[]);
   DFBResult (*create)(IDirectFB **);
   int (*GetLayerHandle)(uint32_t *, uint32_t *);
   int (*LayerGetSize)(uint32_t, uint32_t *, uint32_t *);
   int (*LayerGetCustomSize)(uint32_t, void *);
   int (*GetLayerIsEnabled)(uint32_t, uint8_t *);
   int (*LayerShow)(uint32_t);
   void *lib, *mi;
   uint32_t n;

   if (argc != 2) { fprintf(stderr, "usage: %s layer|report\n", argv[0]); return 2; }
   setvbuf(stdout, NULL, _IOLBF, 0);
   alarm(30);
   lib = dlopen("libdirectfb-1.4.so.0", RTLD_NOW | RTLD_GLOBAL);
   if (!lib) return 1;
   init = (DFBResult (*)(int *, char **[]))dlsym(lib, "DirectFBInit");
   create = (DFBResult (*)(IDirectFB **))dlsym(lib, "DirectFBCreate");
   if (!init || !create || init(NULL, NULL) != DFB_OK || create(&dfb) != DFB_OK) { printf("could not join the graphics system\n"); return 1; }
   mi = dlopen("libmi.so", RTLD_NOW | RTLD_NOLOAD);
   if (!mi) { printf("libmi.so is not loaded\n"); return 1; }
   GetLayerHandle = dlsym(mi, "MI_OSD_GetLayerHandle");
   LayerGetSize = dlsym(mi, "MI_OSD_LayerGetSize");
   LayerGetCustomSize = dlsym(mi, "MI_OSD_LayerGetCustomSize");
   GetLayerIsEnabled = dlsym(mi, "MI_OSD_GetLayerIsEnabled");
   LayerShow = dlsym(mi, "MI_OSD_LayerShow");
   if (!GetLayerHandle || !LayerGetSize || !LayerGetCustomSize || !GetLayerIsEnabled || !LayerShow) { printf("functions missing\n"); return 1; }
   printf("joined the graphics system\n");
   if (strcmp(argv[1], "report"))
   {
      uint32_t query = (uint32_t)atoi(argv[1]), handle = 0;
      if (GetLayerHandle(&query, &handle) == 0 && handle)
         printf("show hardware layer %u (handle 0x%x): result %d\n", query, handle, LayerShow(handle));
   }
   for (n = 0; n < 2; n++)
   {
      uint32_t query = n, handle = 0, w = 0, h = 0, custom[6] = { 0 };
      uint8_t on = 0;
      if (GetLayerHandle(&query, &handle) != 0 || !handle) continue;
      LayerGetSize(handle, &w, &h);
      LayerGetCustomSize(handle, custom);
      GetLayerIsEnabled(handle, &on);
      printf("hardware layer %u %s, size %ux%u, source %ux%u shown at %ux%u\n", n, on ? "on" : "off", w, h, custom[2], custom[3], custom[4], custom[5]);
   }
   dfb->Release(dfb);
   return 0;
}
