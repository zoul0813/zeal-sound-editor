#ifndef ZSEFX_FILES_H
#define ZSEFX_FILES_H
#include "effect.h"

uint8_t file_suffix(const char *path, const char *suffix);
const char *file_load(const char *path, Effect *effect);
const char *file_save(const char *path, const Effect *effect, uint8_t exporting,
                      uint8_t overwrite, uint8_t *complete);

#endif
