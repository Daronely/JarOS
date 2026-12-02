/*
 * JarOS 0.4.1 - Linear framebuffer driver.
 */
#ifndef JAROS_FB_H
#define JAROS_FB_H

#include <stdint.h>

struct jaros_boot_info;

int fb_init(struct jaros_boot_info *bi);      /* 0 = ok */
uint32_t fb_width(void);
uint32_t fb_height(void);

/* raw access for the console blitter */
uint8_t *fb_base_raw(void);
uint32_t fb_pitch_raw(void);

/* compose a hardware pixel from a 24-bit 0xRRGGBB colour */
uint32_t fb_pixel(uint32_t rgb);

void fb_rect(int x, int y, int w, int h, uint32_t rgb);
void fb_scroll_up(int pixels);
void fb_clear(uint32_t rgb);

#endif /* JAROS_FB_H */
