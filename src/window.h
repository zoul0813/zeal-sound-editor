#ifndef ZSEFX_WINDOW_H
#define ZSEFX_WINDOW_H
#include <stdint.h>
/* One bounded transfer through MMU window zero. Window and IRQ state are
 * restored before returning; the supplied buffer must be outside page zero. */
void window_copy(uint8_t page, uint16_t offset, void *buffer, uint16_t length, uint8_t write);
#endif
