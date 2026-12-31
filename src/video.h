#ifndef EDITOR_VIDEO_H
#define EDITOR_VIDEO_H

#include "zeal_ui.h"

typedef uint8_t byte;
typedef uint16_t word;
enum { BG = 250, PANEL, EDGE, WHITE, MINT, GOLD };
extern zui editor_ui;
byte video_start(void);
void video_stop(void);
void video_next_frame(void);
byte video_in_vblank(void);
void video_clip(const zui_rect *area);
byte video_crop(zui_rect *area);
void cursor_transfer(void *, word x, word y, byte w, byte h, byte *pixels, byte write);

#endif
