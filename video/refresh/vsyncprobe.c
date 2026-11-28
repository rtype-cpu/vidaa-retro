/* Asks the TV's two framebuffer devices for their timing and measures the time between vertical
 * syncs. Read-only: nothing is drawn and no setting is changed.   usage: vsyncprobe [count] */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/fb.h>

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000.0 + t.tv_nsec / 1e6; }
static int by(const void *a, const void *b) { double d = *(const double *)a - *(const double *)b; return d < 0 ? -1 : d > 0; }

int main(int argc, char **argv)
{
    int count = argc > 1 ? atoi(argv[1]) : 240, n, i;
    for (n = 0; n < 2; n++) {
        char path[32];
        struct fb_var_screeninfo v;
        struct fb_fix_screeninfo f;
        double *gap, t, last;
        int fd, got = 0;
        unsigned arg = 0;
        snprintf(path, sizeof path, "/dev/fb%d", n);
        fd = open(path, O_RDONLY);
        if (fd < 0) { printf("%s: cannot open: %s\n", path, strerror(errno)); continue; }
        memset(&v, 0, sizeof v); memset(&f, 0, sizeof f);
        if (ioctl(fd, FBIOGET_FSCREENINFO, &f) == 0) printf("%s: \"%.16s\", line length %u\n", path, f.id, f.line_length);
        if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0) {
            unsigned long long total = (unsigned long long)(v.xres + v.left_margin + v.right_margin + v.hsync_len) *
                                       (v.yres + v.upper_margin + v.lower_margin + v.vsync_len);
            printf("%s: visible %ux%u, virtual %ux%u, %u bits, pixel clock %u ps", path, v.xres, v.yres, v.xres_virtual,
                   v.yres_virtual, v.bits_per_pixel, v.pixclock);
            if (v.pixclock && total) printf(" -> %.2f Hz by its own timing figures", 1e12 / ((double)v.pixclock * total));
            printf("\n");
        }
        gap = malloc(count * sizeof *gap);
        last = now();
        for (i = 0; i < count + 1; i++) {
            if (ioctl(fd, FBIO_WAITFORVSYNC, &arg) != 0) { printf("%s: waiting for sync not supported: %s\n", path, strerror(errno)); break; }
            t = now();
            if (i) gap[got++] = t - last;        /* the first wait starts part-way through a frame */
            last = t;
        }
        if (got > 10) {
            double sum = 0;
            for (i = 0; i < got; i++) sum += gap[i];
            qsort(gap, got, sizeof *gap, by);
            printf("%s: %d syncs, average %.3f ms apart = %.2f Hz; shortest %.2f, middle %.2f, longest %.2f ms\n", path, got,
                   sum / got, 1000.0 * got / sum, gap[0], gap[got / 2], gap[got - 1]);
        }
        free(gap);
        close(fd);
    }
    return 0;
}
