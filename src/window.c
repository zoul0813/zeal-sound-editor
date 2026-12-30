#include "window.h"
#include "video.h"
#include <string.h>

static const __sfr __banked __at(0xf0) read_page0;
static __sfr __at(0xf0) page0;

/* The kernel lives in this window; no syscall may run until restored.
 * Sample IFF2 and keep its previous state, including nested DI callers. */
static byte irq_lock(void) __naked {
  __asm
    ld a,i
    di
    ld a,#0
    ret po
    inc a
    ret
  __endasm;
}
void window_copy(byte page, word offset, void *buf, word length, byte write) {
    byte irq, saved;
    if (!length || offset >= 16384u || length > 16384u - offset) return;
    irq = irq_lock();
    saved = read_page0;
    page0 = page;
    if (write) memcpy((void *)offset, buf, length);
    else memcpy(buf, (const void *)offset, length);
    page0 = saved;
    if (irq) __asm__("ei");
}
