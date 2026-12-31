#include "video.h"
#include "window.h"
#include "zeal_ui_suite.h"
#include <string.h>
#include <zos_vfs.h>
#include <zos_video.h>
#include <zvb_gfx.h>

#define VIDEO_PAGE (VID_MEM_PHYS_ADDR_START >> 14)
#define BITMAP_PAGE (VID_MEM_TILESET_ADDR >> 14)
#define PAGE_BYTES 16384u

zui editor_ui;
static gfx_context gfx;
static word original[256];
static byte row[320], solid[320];
static zui_rect clip;

void video_clip(const zui_rect *area) {
    if (area) clip = *area;
    else clip.w = 0;
}

byte video_crop(zui_rect *area) {
    int16_t right, bottom, clip_right, clip_bottom;
    if (!clip.w) return area->w && area->h;
    right = area->x + area->w;
    bottom = area->y + area->h;
    clip_right = clip.x + clip.w;
    clip_bottom = clip.y + clip.h;
    if (area->x < clip.x) area->x = clip.x;
    if (area->y < clip.y) area->y = clip.y;
    if (right > clip_right) right = clip_right;
    if (bottom > clip_bottom) bottom = clip_bottom;
    if (right <= area->x || bottom <= area->y) return 0;
    area->w = right - area->x;
    area->h = bottom - area->y;
    return 1;
}

static void bitmap_copy(word x, word y, void *data, word width, byte write) {
    byte *pixels = data;
    word address = y * 320u + x;
    word offset = address & (PAGE_BYTES - 1);
    word first = PAGE_BYTES - offset;
    byte page = BITMAP_PAGE + (address >> 14);
    if (first < width) {
        window_copy(page++, offset, pixels, first, write);
        pixels += first;
        width -= first;
        offset = 0;
    }
    window_copy(page, offset, pixels, width, write);
}

void cursor_transfer(void *target, word x, word y, byte w, byte h, byte *pixels, byte write) {
    (void)target;
    while (h--) {
        bitmap_copy(x, y++, pixels, w, write);
        pixels += 8;
    }
}

static void write_row(void *target, word x, word y, const byte *pixels, word width) {
    zui_rect area = {x, y, width, 1};
    (void)target;
    if (video_crop(&area)) bitmap_copy(area.x, y, (void *)(pixels + ((word)area.x - x)), area.w, 1);
}

static void fill(void *target, word x, word y, word w, word h, byte color) {
    zui_rect area = {x, y, w, h};
    (void)target;
    if (!video_crop(&area)) return;
    memset(solid, color, area.w);
    for (word i = 0; i < area.h; ++i) bitmap_copy(area.x, area.y + i, solid, area.w, 1);
}

static const zui_renderer renderer = {fill, write_row, 0};

byte video_start(void) {
    byte border = BG;
    if (!zui_init(&editor_ui, &zui_suite_theme, &renderer, 0, 320, 200, row, sizeof row)) return 0;
    window_copy(VIDEO_PAGE, VID_MEM_PALETTE_OFFSET, original, sizeof original, 0);
    gfx_enable_screen(0);
    if (gfx_initialize(ZVB_CTRL_VID_MODE_BITMAP_320_MODE, &gfx)) {
        video_stop();
        return 0;
    }
    window_copy(VIDEO_PAGE, VID_MEM_PALETTE_OFFSET + 2 * BG,
                (void *)zui_suite_theme.rgb565, sizeof zui_suite_theme.rgb565, 1);
    window_copy(BITMAP_PAGE + 3, PAGE_BYTES - 1, &border, 1, 1);
    fill(0, 0, 0, 320, 200, BG);
    gfx_enable_screen(1);
    return 1;
}

void video_stop(void) {
    ioctl(DEV_STDOUT, CMD_RESET_SCREEN, 0);
    window_copy(VIDEO_PAGE, VID_MEM_PALETTE_OFFSET, original, sizeof original, 1);
}

void video_next_frame(void) {
    gfx_wait_end_vblank(&gfx);
    gfx_wait_vblank(&gfx);
}

byte video_in_vblank(void) {
    return (zvb_ctrl_status & (1u << ZVB_CTRL_STATUS_VBLANK_BIT)) != 0;
}
