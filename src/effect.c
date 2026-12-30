#include "effect.h"
#include <string.h>

const char *const wave_names[] = {"Square", "Triangle", "Saw", "Noise"};
const char *const wave_tokens[] = {"WAV_SQUARE", "WAV_TRIANGLE", "WAV_SAWTOOTH", "WAV_NOISE"};
static const uint8_t magic[] = {'Z', 'S', 'F', 1};

static uint8_t segment_valid(const Segment *segment) {
    return segment->wave < WAVE_COUNT && segment->frames &&
           segment->from_hz <= EFFECT_MAX_HZ && segment->to_hz <= EFFECT_MAX_HZ;
}

uint16_t zsf_encode(const Effect *effect, uint8_t *data) {
    uint8_t *out = data + ZSF_HEADER_SIZE;
    if (!effect->count || effect->count > EFFECT_CAPACITY) return 0;
    memcpy(data, magic, sizeof magic);
    data[4] = effect->count;
    for (uint8_t i = 0; i < effect->count; ++i) {
        const Segment *s = &effect->segments[i];
        if (!segment_valid(s)) return 0;
        *out++ = s->wave;
        *out++ = s->frames;
        *out++ = s->from_hz & 255;
        *out++ = s->from_hz >> 8;
        *out++ = s->to_hz & 255;
        *out++ = s->to_hz >> 8;
    }
    return out - data;
}

static void decode_segment(Segment *s, const uint8_t *data) {
    s->wave = data[0];
    s->frames = data[1];
    s->from_hz = data[2] | ((uint16_t)data[3] << 8);
    s->to_hz = data[4] | ((uint16_t)data[5] << 8);
}

uint8_t zsf_decode(Effect *effect, const uint8_t *data, uint16_t size) {
    Segment s;
    uint8_t count;
    if (size < ZSF_HEADER_SIZE || memcmp(data, magic, sizeof magic)) return 0;
    count = data[4];
    if (!count || count > EFFECT_CAPACITY || size != ZSF_HEADER_SIZE + count * ZSF_RECORD_SIZE) return 0;
    for (uint8_t i = 0; i < count; ++i) {
        decode_segment(&s, data + ZSF_HEADER_SIZE + i * ZSF_RECORD_SIZE);
        if (!segment_valid(&s)) return 0;
    }
    for (uint8_t i = 0; i < count; ++i)
        decode_segment(&effect->segments[i], data + ZSF_HEADER_SIZE + i * ZSF_RECORD_SIZE);
    effect->count = count;
    return 1;
}

uint8_t effect_insert(Effect *effect, uint8_t at, const Segment *segment) {
    Segment value;
    if (effect->count >= EFFECT_CAPACITY || at > effect->count || !segment_valid(segment)) return 0;
    value = *segment;
    for (uint8_t i = effect->count; i > at; --i) effect->segments[i] = effect->segments[i - 1];
    effect->segments[at] = value;
    ++effect->count;
    return 1;
}

void effect_delete(Effect *effect, uint8_t at) {
    if (effect->count <= 1 || at >= effect->count) return;
    --effect->count;
    for (; at < effect->count; ++at) effect->segments[at] = effect->segments[at + 1];
}

void effect_move(Effect *effect, uint8_t from, uint8_t to) {
    Segment saved;
    saved = effect->segments[from];
    effect->segments[from] = effect->segments[to];
    effect->segments[to] = saved;
}

char *effect_number(char *out, uint16_t value) {
    char reversed[5];
    uint8_t count = 0;
    do {
        reversed[count++] = '0' + value % 10;
        value /= 10;
    } while (value);
    while (count) *out++ = reversed[--count];
    *out = 0;
    return out;
}
