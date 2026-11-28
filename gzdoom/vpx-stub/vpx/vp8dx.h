/* TV build: stand-in for libvpx (see vpx_image.h). */
#ifndef TV_VP8DX_H
#define TV_VP8DX_H
#include "vpx_decoder.h"
#define VP8D_GET_FRAME_CORRUPTED 258
static vpx_codec_iface_t vpx_codec_vp8_dx_algo, vpx_codec_vp9_dx_algo;
#endif
