#include <stddef.h>
/*
 * JarOS 0.3.0 - Linear framebuffer driver.
 *
 * The bootloader negotiated and validated a direct-access GOP mode and
 * recorded the address, pitch and per-channel masks; here we only need
 * to compose pixels. Colours are specified as 0xRRGGBB regardless of
 * the panel's channel order.
 */
#include "fb.h"
#include "jaros/boot_protocol.h"

static uint8_t *fb;
static uint32_t fb_w, fb_h, fb_pitch;
static uint8_t r_pos, g_pos, b_pos;   /* shift of each 8-bit channel */
static uint32_t fb_rmask, fb_gmask, fb_bmask;

static int mask_shift(uint32_t mask)
{
    int s = 0;
    if (!mask) return -1;
    while (!(mask & 1)) {
        mask >>= 1;
        s++;
    }
    return s;
}

int fb_init(struct jaros_boot_info *bi)
{
    if (!bi->fb_addr || bi->fb_bpp != 32 || !bi->fb_pitch ||
        !bi->fb_width || !bi->fb_height)
        return -1;

    fb = (uint8_t *)(uintptr_t)bi->fb_addr;
    fb_w = bi->fb_width;
    fb_h = bi->fb_height;
    fb_pitch = bi->fb_pitch;

    fb_rmask = bi->fb_rmask;
    fb_gmask = bi->fb_gmask;
    fb_bmask = bi->fb_bmask;

    int rp = mask_shift(fb_rmask);
    int gp = mask_shift(fb_gmask);
    int bp = mask_shift(fb_bmask);
    if (rp < 0 || gp < 0 || bp < 0)
        return -1;

    r_pos = (uint8_t)rp;
    g_pos = (uint8_t)gp;
    b_pos = (uint8_t)bp;
    return 0;
}

uint32_t fb_width(void) { return fb_w; }
uint32_t fb_height(void) { return fb_h; }
uint8_t *fb_base_raw(void) { return fb; }
uint32_t fb_pitch_raw(void) { return fb_pitch; }

uint32_t fb_pixel(uint32_t rgb)
{
    uint32_t r = (rgb >> 16) & 0xFF;
    uint32_t g = (rgb >> 8) & 0xFF;
    uint32_t b = rgb & 0xFF;
    return ((r << r_pos) & fb_rmask) |
           ((g << g_pos) & fb_gmask) |
           ((b << b_pos) & fb_bmask);
}

void fb_rect(int x, int y, int w, int h, uint32_t rgb)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)fb_w) w = (int)fb_w - x;
    if (y + h > (int)fb_h) h = (int)fb_h - y;
    if (w <= 0 || h <= 0)
        return;

    uint32_t px = fb_pixel(rgb);
    for (int j = 0; j < h; j++) {
        uint32_t *line = (uint32_t *)(fb + (size_t)(y + j) * fb_pitch);
        for (int i = 0; i < w; i++)
            line[x + i] = px;
    }
}

void fb_scroll_up(int pixels)
{
    if (pixels <= 0)
        return;
    if (pixels >= (int)fb_h) {
        fb_clear(0x000000);
        return;
    }
    /* move the visible region up one block */
    uint8_t *dst = fb;
    uint8_t *src = fb + (size_t)pixels * fb_pitch;
    size_t move = (size_t)(fb_h - pixels) * fb_pitch;
    for (size_t i = 0; i < move; i++)
        dst[i] = src[i];
    /* blank the freed lines */
    uint8_t *blank = fb + (size_t)(fb_h - pixels) * fb_pitch;
    for (size_t i = 0; i < (size_t)pixels * fb_pitch; i++)
        blank[i] = 0;
}

void fb_clear(uint32_t rgb)
{
    fb_rect(0, 0, (int)fb_w, (int)fb_h, rgb);
}
