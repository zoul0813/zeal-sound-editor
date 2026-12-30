#ifndef ZSEFX_EFFECT_H
#define ZSEFX_EFFECT_H

#include <stdint.h>

#define EFFECT_CAPACITY 64
#define EFFECT_MAX_HZ 22045u
#define ZSF_HEADER_SIZE 5
#define ZSF_RECORD_SIZE 6
#define ZSF_CAPACITY (ZSF_HEADER_SIZE + EFFECT_CAPACITY * ZSF_RECORD_SIZE)

enum { WAVE_SQUARE, WAVE_TRIANGLE, WAVE_SAW, WAVE_NOISE, WAVE_COUNT };

typedef struct {
    uint16_t from_hz, to_hz;
    uint8_t wave, frames;
} Segment;

typedef struct {
    Segment segments[EFFECT_CAPACITY];
    uint8_t count;
} Effect;

extern const char *const wave_names[WAVE_COUNT];
extern const char *const wave_tokens[WAVE_COUNT];
uint16_t zsf_encode(const Effect *effect, uint8_t *data);
uint8_t zsf_decode(Effect *effect, const uint8_t *data, uint16_t size);
uint8_t effect_insert(Effect *effect, uint8_t at, const Segment *segment);
void effect_delete(Effect *effect, uint8_t at);
void effect_move(Effect *effect, uint8_t from, uint8_t to);
char *effect_number(char *out, uint16_t value);

#endif
