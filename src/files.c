#include "files.h"
#include <string.h>
#include <zos_errors.h>
#include <zos_vfs.h>

static uint8_t buffer[ZSF_CAPACITY];
static char backup[PATH_MAX];
static char symbol[PATH_MAX + 4];

uint8_t file_suffix(const char *path, const char *suffix) {
    uint16_t length = strlen(path), ext = strlen(suffix);
    if (length <= ext || path[0] == '#') return 0;
    path += length - ext;
    while (*suffix) {
        char c = *path++;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c != *suffix++) return 0;
    }
    return 1;
}

static uint8_t transfer(zos_dev_t fd, void *data, uint16_t size, uint8_t writing) {
    uint8_t *p = data;
    while (size) {
        uint16_t available = 0x4000u - ((uint16_t)(uintptr_t)p & 0x3fffu);
        uint16_t requested = size < available ? size : available;
        uint16_t n = requested;
        if ((writing ? write(fd, p, &n) : read(fd, p, &n)) || !n || n > requested) return 0;
        size -= n;
        p += n;
    }
    return 1;
}

const char *file_load(const char *path, Effect *effect) {
    zos_stat_t info;
    zos_dev_t fd;
    uint8_t ok;
    if (!file_suffix(path, ".zsf")) return "Use a .zsf path";
    if (stat(path, &info)) return "Cannot find effect";
    if (info.s_size < ZSF_HEADER_SIZE || info.s_size > sizeof buffer) return "Invalid ZSF size";
    fd = open(path, O_RDONLY);
    if (fd < 0) return "Cannot open effect";
    ok = transfer(fd, buffer, (uint16_t)info.s_size, 0);
    if (close(fd) || !ok) return "Cannot read effect";
    if (!zsf_decode(effect, buffer, (uint16_t)info.s_size)) return "Invalid or unsupported ZSF";
    return 0;
}

static uint8_t write_text(zos_dev_t fd, const char *text) {
    return transfer(fd, (void *)text, strlen(text), 1);
}

static void make_symbol(const char *path) {
    const char *base = path;
    char *out;
    for (const char *p = path; *p; ++p)
        if (*p == '/' || *p == ':') base = p + 1;
    strcpy(symbol, "sfx_");
    out = symbol + 4;
    while (*base && base[1]) {
        char c = *base++;
        if (c == '.' && !base[1]) break;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) c = '_';
        *out++ = c;
    }
    *out = 0;
}

static uint8_t export_header(zos_dev_t fd, const char *path, const Effect *effect) {
    make_symbol(path);
    if (!write_text(fd, "#ifndef ZEAL_SOUND_EDITOR_") || !write_text(fd, symbol) ||
        !write_text(fd, "\n#define ZEAL_SOUND_EDITOR_") || !write_text(fd, symbol) ||
        !write_text(fd, "\n\n#include <zgdk/sound/sfx.h>\n\nstatic const sfx_seg ") ||
        !write_text(fd, symbol) || !write_text(fd, "[] = {\n")) return 0;
    for (uint8_t i = 0; i < effect->count; ++i) {
        const Segment *s = &effect->segments[i];
        char line[64], *out;
        strcpy(line, "    SFX_SEG(");
        strcat(line, wave_tokens[s->wave]);
        strcat(line, ", ");
        out = effect_number(line + strlen(line), s->from_hz);
        *out++ = ','; *out++ = ' ';
        out = effect_number(out, s->to_hz);
        *out++ = ','; *out++ = ' ';
        out = effect_number(out, s->frames);
        strcpy(out, "),\n");
        if (!write_text(fd, line)) return 0;
    }
    return write_text(fd, "    SFX_END\n};\n\n#endif\n");
}

static uint8_t copy_original(const char *path, uint32_t size) {
    zos_dev_t in = open(path, O_RDONLY), out;
    uint8_t ok = 1;
    if (in < 0) return 0;
    out = open(backup, O_WRONLY | O_CREAT);
    if (out < 0) { close(in); return 0; }
    while (size) {
        uint16_t n = size > sizeof buffer ? sizeof buffer : (uint16_t)size;
        ok = transfer(in, buffer, n, 0) && transfer(out, buffer, n, 1);
        if (!ok) break;
        size -= n;
    }
    if (close(in)) ok = 0;
    if (close(out)) ok = 0;
    if (!ok) rm(backup);
    return ok;
}

const char *file_save(const char *path, const Effect *effect, uint8_t exporting,
                      uint8_t overwrite, uint8_t *complete) {
    zos_stat_t info;
    zos_dev_t fd;
    uint8_t status, exists, ok;
    uint16_t size, length = strlen(path);
    *complete = 0;
    if (!file_suffix(path, exporting ? ".h" : ".zsf")) return "Check destination extension";
    size = zsf_encode(effect, buffer);
    if (!size) return "Invalid effect";
    status = stat(path, &info);
    exists = !status;
    if (!exists && status != ERR_NO_SUCH_ENTRY) return "Cannot check destination";
    if (!exists && overwrite) return "Destination changed, retry save";
    if (exists) {
        uint32_t original_size = info.s_size;
        if (!overwrite) return "Confirm overwrite first";
        if (original_size > 65536UL) return "Existing file is too large to back up";
        if (length + 2 >= PATH_MAX) return "Path too long for recovery copy";
        strcpy(backup, path);
        if (exporting) strcat(backup, "bk");
        else strcpy(backup + length - 3, "bsf");
        if (stat(backup, &info) != ERR_NO_SUCH_ENTRY) return "Move existing recovery copy first";
        if (!copy_original(path, original_size)) return "Cannot create recovery copy";
        if (!exporting) zsf_encode(effect, buffer);
    }
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0) return "Cannot open destination";
    ok = exporting ? export_header(fd, path, effect) : transfer(fd, buffer, size, 1);
    if (close(fd) || !ok) {
        if (!exists) {
            if (rm(path)) return "Write failed, partial file remains";
            return "Write failed";
        }
        return "Write failed, recovery copy kept";
    }
    *complete = 1;
    if (exists && rm(backup)) return "Written, recovery copy kept";
    return 0;
}
