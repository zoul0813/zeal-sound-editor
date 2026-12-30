#include "effect.h"
#include <assert.h>
#include <string.h>

int main(void) {
    Effect source = {0}, opened = {0};
    Segment edge = {0, EFFECT_MAX_HZ, WAVE_NOISE, 255};
    Segment tone = {440, 440, WAVE_SQUARE, 1};
    uint8_t data[ZSF_CAPACITY + 1] = {0};
    static const uint8_t single[] = {'Z', 'S', 'F', 1, 1, 3, 255, 0, 0, 0x1d, 0x56};
    char text[6];
    uint16_t size;

    assert(effect_insert(&source, 0, &edge));
    size = zsf_encode(&source, data);
    assert(size == sizeof single && !memcmp(data, single, sizeof single));
    assert(zsf_decode(&opened, data, size));
    assert(opened.count == 1 && opened.segments[0].to_hz == EFFECT_MAX_HZ);

    for (uint8_t i = 1; i < EFFECT_CAPACITY; ++i)
        assert(effect_insert(&source, i, &tone));
    assert(!effect_insert(&source, EFFECT_CAPACITY, &tone));
    effect_move(&source, 0, 1);
    assert(source.segments[0].from_hz == 440 && source.segments[1].from_hz == 0);
    size = zsf_encode(&source, data);
    assert(size == ZSF_CAPACITY);
    assert(zsf_decode(&opened, data, size));
    assert(opened.count == EFFECT_CAPACITY && opened.segments[63].frames == 1);
    assert(!zsf_decode(&opened, data, size + 1));
    assert(!zsf_decode(&opened, data, size - 1));
    data[size - 5] = 0;
    assert(!zsf_decode(&opened, data, size));
    data[size - 5] = 1;
    data[size - 1] = 0xff;
    assert(!zsf_decode(&opened, data, size));
    data[size - 1] = 1;
    data[size - 6] = WAVE_COUNT;
    assert(!zsf_decode(&opened, data, size));
    data[3] = 2;
    assert(!zsf_decode(&opened, data, size));
    assert(opened.count == EFFECT_CAPACITY && opened.segments[63].frames == 1);
    effect_delete(&source, 1);
    assert(source.count == EFFECT_CAPACITY - 1 && source.segments[1].from_hz == 440);
    assert(effect_number(text, EFFECT_MAX_HZ) == text + 5 && !strcmp(text, "22045"));
    return 0;
}
