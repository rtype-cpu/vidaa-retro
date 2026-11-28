/* TV build: stand-in for libvpx (see vpx_image.h). Every call reports failure. */
#ifndef TV_VPX_DECODER_H
#define TV_VPX_DECODER_H
#include "vpx_image.h"
typedef struct { int unused; } vpx_codec_iface_t;
typedef struct { int unused; } vpx_codec_ctx_t;
typedef const void *vpx_codec_iter_t;
typedef struct { unsigned int threads, w, h; } vpx_codec_dec_cfg_t;
enum { VPX_CODEC_OK = 0, VPX_CODEC_ERROR = 1 };
static inline int vpx_codec_dec_init(vpx_codec_ctx_t *c, vpx_codec_iface_t *i, const vpx_codec_dec_cfg_t *g, long f) { (void)c; (void)i; (void)g; (void)f; return VPX_CODEC_ERROR; }
static inline int vpx_codec_decode(vpx_codec_ctx_t *c, const unsigned char *d, unsigned int n, void *u, long dl) { (void)c; (void)d; (void)n; (void)u; (void)dl; return VPX_CODEC_ERROR; }
static inline int vpx_codec_control(vpx_codec_ctx_t *c, int id, ...) { (void)c; (void)id; return VPX_CODEC_ERROR; }
static inline vpx_image_t *vpx_codec_get_frame(vpx_codec_ctx_t *c, vpx_codec_iter_t *i) { (void)c; (void)i; return 0; }
static inline int vpx_codec_destroy(vpx_codec_ctx_t *c) { (void)c; return VPX_CODEC_OK; }
#endif
