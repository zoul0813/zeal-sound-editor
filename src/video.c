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

static void write_row(void *target, word x, word y, const byte *pixels, word width) {
    word address = y * 320u + x;
    word offset = address & (PAGE_BYTES - 1);
    word first = PAGE_BYTES - offset;
    byte page = BITMAP_PAGE + (address >> 14);
    (void)target;
    if (first < width) {
        window_copy(page++, offset, (void *)pixels, first, 1);
        pixels += first;
        width -= first;
        offset = 0;
    }
    window_copy(page, offset, (void *)pixels, width, 1);
}

static void fill(void *target, word x, word y, word w, word h, byte color) {
    memset(solid, color, w);
    while (h--) write_row(target, x, y++, solid, w);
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
