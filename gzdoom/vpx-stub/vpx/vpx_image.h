/* TV build: stand-in for libvpx, which is not built for the TV. Only the names GZDoom's film player
 * refers to. Opening a VP8/VP9 film fails cleanly (vpx_codec_dec_init returns an error). */
#ifndef TV_VPX_IMAGE_H
#define TV_VPX_IMAGE_H
typedef enum { VPX_IMG_FMT_NONE = 0, VPX_IMG_FMT_I420 = 0x102, VPX_IMG_FMT_I422 = 0x105, VPX_IMG_FMT_I444 = 0x106, VPX_IMG_FMT_I440 = 0x107 } vpx_img_fmt_t;
#define VPX_PLANE_Y 0
#define VPX_PLANE_U 1
#define VPX_PLANE_V 2
typedef struct vpx_image {
    vpx_img_fmt_t fmt;
    unsigned int d_w, d_h;
    unsigned char *planes[4];
    int stride[4];
} vpx_image_t;
#endif
