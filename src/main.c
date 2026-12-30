#include "effect.h"
#include "files.h"
#include "video.h"
#include <string.h>
#include <zos_errors.h>
#include <zos_keyboard.h>
#include <zos_vfs.h>
#include <zgdk/sound/sfx.h>
#include <zgdk/sound/sounds.h>
#ifdef ZSEFX_ZUI_FORMS
#include "zeal_ui_form.h"
#endif

enum { TABLE_ROWS = 7, PLOT_X = 9, PLOT_W = 302, PLOT_Y = 34, PLOT_H = 39, TIMELINE_BOTTOM = 79 };
enum { EDIT, MENU, NUMBER, PATH, DISCARD, OVERWRITE, HELP, PRESETS };
enum { NEW, OPEN, SAVE, SAVE_AS, EXPORT, QUIT, INSERT, DUPLICATE, REMOVE,
       MOVE_UP, MOVE_DOWN, PLAY, GUIDE };
enum { WAVE, FROM, TO, FRAMES, FIELD_COUNT };
enum { INPUT_READY, INPUT_CHANGED, INPUT_NEW };

static const Segment tone[] = {{440, 440, WAVE_SQUARE, 12}};
static const Segment sweep[] = {{330, 900, WAVE_TRIANGLE, 12}};
static const Segment impact[] = {
    {3500, 900, WAVE_NOISE, 5}, {260, 75, WAVE_SAW, 7}, {550, 120, WAVE_NOISE, 12}
};
static const struct {
    const char *name;
    const Segment *segments;
    byte count;
} presets[] = {{"Tone", tone, 1}, {"Sweep", sweep, 1}, {"Impact", impact, 3}};

static Effect effect;
static sfx_seg playback[EFFECT_CAPACITY + 1];
static const byte hardware_wave[] = {WAV_SQUARE, WAV_TRIANGLE, WAV_SAWTOOTH, WAV_NOISE};
static byte mode, selection, first, field, dirty, pending, preset;
static byte running = 1, playing, audio_ready;
static char filename[PATH_MAX], path[PATH_MAX], digits[6];
static const char *status;
static const zui_rect dialog_area = {22, 54, 276, 94};
static byte input_repaint, input_submit;
static byte path_shift, caps_lock;
static const char *input_error, *shown_input_error;
#ifdef ZSEFX_ZUI_FORMS
static zui_text_dialog input_dialog;
static zui_form_state form_state;
#endif
static void draw(void);
static void command(byte action);

static void fill(word x, word y, word w, word h, byte color) {
    zui_rect area = {x, y, w, h};
    zui_fill(&editor_ui, area, color);
}

static void label(word x, word y, const char *text, byte ink, byte paper) {
    zui_label(&editor_ui, x, y, text, ink, paper);
}

static void number(word x, word y, word value, byte ink, byte paper) {
    char text[6];
    effect_number(text, value);
    label(x, y, text, ink, paper);
}

static const char *tail(const char *text, byte width) {
    size_t length = strlen(text);
    return length > width ? text + length - width : text;
}

static void footer_dirty(void) {
    label(306, 178, dirty ? "*" : " ", GOLD, PANEL);
}

static void footer_message(void) {
    label(8, 178, playing ? "Playing / Space stops" : status ? status :
          filename[0] ? tail(filename, 45) : "Untitled.zsf", status ? GOLD : MINT, PANEL);
}

static void set_status(const char *message) {
    if (status != message) {
        status = message;
        fill(8, 178, 270, 7, PANEL);
        footer_message();
    }
}

static void footer(void) {
    fill(0, 175, 320, 25, PANEL);
    zui_status(&editor_ui);
    footer_message();
    if (dirty) footer_dirty();
    label(8, 191, "SPACE PLAY   ENTER EDIT   F2 SAVE   F1 HELP", WHITE, PANEL);
}

static byte pitch_y(word hz, word peak) {
    return PLOT_Y + PLOT_H - 1 - (word)((uint32_t)hz * (PLOT_H - 1) / peak);
}

typedef struct {
    byte top[PLOT_W], bottom[PLOT_W];
} PitchSpans;

static PitchSpans curve, highlight;
static word plot_edges[EFFECT_CAPACITY + 1];
static byte plot_start_y[EFFECT_CAPACITY], plot_end_y[EFFECT_CAPACITY];
static byte plot_row[PLOT_W];
static word plot_total, plot_peak, highlight_start, highlight_end;

static void plot_column(PitchSpans *spans, word x, byte a, byte b) {
    spans->top[x] = a < b ? a : b;
    spans->bottom[x] = a < b ? b : a;
}

static void plot_segment(PitchSpans *spans, byte segment) {
    word x = plot_edges[segment], end = plot_edges[segment + 1];
    byte y0 = plot_start_y[segment], y1 = plot_end_y[segment];
    word width = end - x, error = 0;
    byte rise = y0 < y1 ? y1 - y0 : y0 - y1;
    int step = y0 < y1 ? 1 : -1;
    if (!width) {
        plot_column(spans, x < PLOT_W ? x : PLOT_W - 1, y0, y1);
        return;
    }
    while (x < end) {
        byte y = y0;
        error += rise;
        while (error >= width) {
            y += step;
            error -= width;
        }
        plot_column(spans, x++, y0, y);
        y0 = y;
    }
}

static void highlight_bounds(word *start, word *end) {
    *start = plot_edges[selection];
    if (*start == PLOT_W) --*start;
    *end = plot_edges[selection + 1];
    if (*end <= *start) *end = *start + 1;
}

static void prepare_highlight(void) {
    highlight_bounds(&highlight_start, &highlight_end);
    plot_segment(&highlight, selection);
}

static void prepare_timeline(void) {
    word elapsed = 0;
    plot_total = 0;
    plot_peak = 1;
    for (byte i = 0; i < effect.count; ++i) {
        const Segment *s = &effect.segments[i];
        plot_total += s->frames;
        if (s->from_hz > plot_peak) plot_peak = s->from_hz;
        if (s->to_hz > plot_peak) plot_peak = s->to_hz;
    }
    plot_edges[0] = 0;
    for (byte i = 0; i < effect.count; ++i) {
        const Segment *s = &effect.segments[i];
        elapsed += s->frames;
        plot_edges[i + 1] = (word)((uint32_t)elapsed * PLOT_W / plot_total);
        plot_start_y[i] = pitch_y(s->from_hz, plot_peak);
        plot_end_y[i] = pitch_y(s->to_hz, plot_peak);
        plot_segment(&curve, i);
    }
    prepare_highlight();
}

static byte plot_paper(byte y) {
    return (y - PLOT_Y) % 12 == 0 ? EDGE : PANEL;
}

static void write_plot_row(word start, word end, byte y) {
    editor_ui.renderer->write(editor_ui.target, PLOT_X + start, y, plot_row + start, end - start);
}

static void highlight_bar(byte ink) {
    fill(PLOT_X + highlight_start, 75, highlight_end - highlight_start, 1, ink);
}

static void draw_timeline(void) {
    zui_rect plot = {PLOT_X, PLOT_Y, PLOT_W, PLOT_H};
    word start_col, end_col;
    fill(6, 15, 308, TIMELINE_BOTTOM - 15, PANEL);
    label(10, 18, "PITCH / FRAMES", MINT, PANEL);
    number(171, 18, plot_peak, WHITE, PANEL);
    label(205, 18, "HZ MAX", WHITE, PANEL);
    number(256, 18, plot_total, WHITE, PANEL);
    label(290, 18, "FR", WHITE, PANEL);
    highlight_bar(GOLD);
    if (!video_crop(&plot)) return;
    start_col = plot.x - PLOT_X;
    end_col = start_col + plot.w;
    for (byte y = plot.y; y < plot.y + plot.h; ++y) {
        byte paper = plot_paper(y);
        for (word col = start_col; col < end_col; ++col) {
            if (col >= highlight_start && col < highlight_end)
                plot_row[col] = y >= highlight.top[col] && y <= highlight.bottom[col] ? GOLD : paper;
            else
                plot_row[col] = y >= curve.top[col] && y <= curve.bottom[col] ? MINT : paper;
        }
        write_plot_row(start_col, end_col, y);
    }
}

static void repaint_highlight(byte active, word shared_col) {
    byte top = PLOT_Y + PLOT_H - 1, bottom = PLOT_Y;
    byte ink = active ? GOLD : MINT;
    byte bar = active ? GOLD : PANEL;
    for (word col = highlight_start; col < highlight_end; ++col) {
        if (curve.top[col] < top) top = curve.top[col];
        if (highlight.top[col] < top) top = highlight.top[col];
        if (curve.bottom[col] > bottom) bottom = curve.bottom[col];
        if (highlight.bottom[col] > bottom) bottom = highlight.bottom[col];
    }
    /* Several short segments can share a pixel column. Restore the base
       curve wherever it differs from the selected segment at that column. */
    for (byte y = top; y <= bottom; ++y) {
        word run = highlight_end;
        byte paper = plot_paper(y);
        for (word col = highlight_start; col < highlight_end; ++col) {
            byte base_pixel = y >= curve.top[col] && y <= curve.bottom[col];
            byte selected_pixel = y >= highlight.top[col] && y <= highlight.bottom[col];
            if (col != shared_col && (base_pixel || selected_pixel)) {
                if (run == highlight_end) run = col;
                plot_row[col] = (active ? selected_pixel : base_pixel) ? ink : paper;
            } else if (run < highlight_end) {
                write_plot_row(run, col, y);
                run = highlight_end;
            }
        }
        if (run < highlight_end) write_plot_row(run, highlight_end, y);
    }
    if (shared_col >= highlight_start && shared_col < highlight_end) {
        if (shared_col > highlight_start)
            fill(PLOT_X + highlight_start, 75, shared_col - highlight_start, 1, bar);
        if (shared_col + 1 < highlight_end)
            fill(PLOT_X + shared_col + 1, 75, highlight_end - shared_col - 1, 1, bar);
    } else highlight_bar(bar);
}

static void update_highlight(void) {
    word start, end, shared_col = PLOT_W;
    byte old_top = 0, old_bottom = 0;
    highlight_bounds(&start, &end);
    if (start < highlight_end && highlight_start < end) {
        /* Distinct segments intersect only when projected onto one column. */
        shared_col = start > highlight_start ? start : highlight_start;
        old_top = highlight.top[shared_col];
        old_bottom = highlight.bottom[shared_col];
    }
    repaint_highlight(0, shared_col);
    prepare_highlight();
    repaint_highlight(1, shared_col);
    if (shared_col != PLOT_W) {
        for (byte y = PLOT_Y; y < PLOT_Y + PLOT_H; ++y) {
            byte before = y >= old_top && y <= old_bottom;
            byte after = y >= highlight.top[shared_col] && y <= highlight.bottom[shared_col];
            if (before != after) fill(PLOT_X + shared_col, y, 1, 1, after ? GOLD : plot_paper(y));
        }
    }
}

static void timeline(void) {
    prepare_timeline();
    draw_timeline();
}

static const word columns[] = {43, 130, 194, 259};

static void table_row(byte i) {
    byte r = i - first, y = 96 + r * 10;
    byte paper = i == selection ? EDGE : PANEL;
    const Segment *segment = &effect.segments[i];
    zui_rect row = {7, y - 1, 306, 10};
    if (!video_crop(&row)) return;
    fill(7, y - 1, 306, 10, paper);
    number(10, y, i + 1, WHITE, paper);
    label(columns[WAVE], y, wave_names[segment->wave], i == selection && field == WAVE ? GOLD : WHITE, paper);
    number(columns[FROM], y, segment->from_hz, i == selection && field == FROM ? GOLD : WHITE, paper);
    number(columns[TO], y, segment->to_hz, i == selection && field == TO ? GOLD : WHITE, paper);
    number(columns[FRAMES], y, segment->frames, i == selection && field == FRAMES ? GOLD : WHITE, paper);
    if (r == TABLE_ROWS - 1 && first + TABLE_ROWS < effect.count) label(299, 162, "V", GOLD, PANEL);
}

static void table_rows(void) {
    fill(299, 84, 6, 7, PANEL);
    fill(299, 162, 6, 7, PANEL);
    if (first) label(299, 84, "^", GOLD, PANEL);
    for (byte r = 0; r < TABLE_ROWS && first + r < effect.count; ++r)
        table_row(first + r);
}

static void table(void) {
    fill(6, 82, 308, 90, PANEL);
    label(10, 84, "#", MINT, PANEL);
    label(columns[WAVE], 84, "WAVE", MINT, PANEL);
    label(columns[FROM], 84, "FROM HZ", MINT, PANEL);
    label(columns[TO], 84, "TO HZ", MINT, PANEL);
    label(columns[FRAMES], 84, "FRAMES", MINT, PANEL);
    table_rows();
}

#ifdef ZSEFX_ZUI_DROPDOWN
static const zui_dropdown_tab tabs[] = {
#else
static const struct {
    const char *label;
    word x;
    byte width, first, count;
} tabs[] = {
#endif
    {"FILE", 48, 36, 0, 6}, {"SEGMENT", 94, 54, 6, 5}, {"PREVIEW", 158, 54, 11, 1},
    {"HELP", 222, 36, 12, 1}
};
static const char *const menu_labels[] = {
    "New from preset", "Open .zsf", "Save", "Save as .zsf", "Export ZGDK .h", "Quit",
    "Insert after", "Duplicate", "Delete", "Move up", "Move down", "Play effect", "Keyboard help"
};
static const char *const shortcuts[] = {
    "N", "O", "F2", "S", "X", "Q", "A", "D", "DEL", "[", "]", "SPACE", "F1"
};

#define TAB_COUNT (sizeof tabs / sizeof tabs[0])

static void restore_workspace(const zui_rect *area) {
    zui_rect plot_panel = {6, 15, 308, TIMELINE_BOTTOM - 15};
    zui_rect table_panel = {6, 82, 308, 90};
    video_clip(area);
    zui_fill(&editor_ui, *area, BG);
    if (video_crop(&plot_panel)) draw_timeline();
    if (video_crop(&table_panel)) table();
    video_clip(0);
}

#ifdef ZSEFX_ZUI_DROPDOWN
static zui_dropdown dropdown;

static void menu_item(byte index, zui_dropdown_item *item) {
    item->label = menu_labels[index];
    item->shortcut = shortcuts[index];
    item->command = index;
    item->checked = 0;
}

static const zui_dropdown_bar menu = {
    &editor_ui, tabs, menu_item, restore_workspace, TAB_COUNT, 156
};

static void draw_tabs(void) {
    zui_dropdown_tabs(&menu);
}

static void open_menu(void) {
    zui_dropdown_open(&menu, &dropdown, 0);
}

static void handle_menu(byte key) {
    byte nav, result;
    switch (key) {
    case KB_LEFT_ARROW: nav = ZUI_MENU_LEFT; break;
    case KB_RIGHT_ARROW: nav = ZUI_MENU_RIGHT; break;
    case KB_UP_ARROW: nav = ZUI_MENU_UP; break;
    case KB_DOWN_ARROW: nav = ZUI_MENU_DOWN; break;
    case '\n': nav = ZUI_MENU_ACCEPT; break;
    case KB_ESC: case KB_F10: nav = ZUI_MENU_CANCEL; break;
    default: return;
    }
    result = zui_dropdown_key(&menu, &dropdown, nav);
    if (result == ZUI_MENU_OPEN) return;
    mode = EDIT;
    if (result != ZUI_MENU_CLOSED) command(result);
}
#else
/* Released SDKs without the dropdown controller still provide the menu primitives. */
static byte menu_tab, menu_row;
static zui_rect menu_area;

static void draw_tab(byte tab, byte active) {
    const zui_rect *header = &editor_ui.layout->header;
    zui_rect area = {tabs[tab].x, header->y, tabs[tab].width, header->h};
    zui_menu_tab(&editor_ui, area, tabs[tab].label, active);
}

static void draw_tabs(void) {
    for (byte i = 0; i < TAB_COUNT; ++i) draw_tab(i, 0);
}

static void draw_menu_row(byte row) {
    byte item = tabs[menu_tab].first + row;
    zui_rect area = {menu_area.x, menu_area.y + row * ZUI_MENU_ROW_HEIGHT,
                     menu_area.w, ZUI_MENU_ROW_HEIGHT};
    zui_menu_row(&editor_ui, area, menu_labels[item], shortcuts[item], 0, row == menu_row);
}

static void show_menu(byte tab) {
    menu_tab = tab;
    menu_row = 0;
    zui_menu_rect(&editor_ui, &menu_area, tabs[tab].x, 156, 0, tabs[tab].count);
    draw_tab(tab, 1);
    for (byte i = 0; i < tabs[tab].count; ++i) draw_menu_row(i);
}

static void open_menu(void) {
    show_menu(0);
}

static void close_menu(void) {
    draw_tab(menu_tab, 0);
    restore_workspace(&menu_area);
}

static void handle_menu(byte key) {
    byte row = menu_row, last = tabs[menu_tab].count - 1;
    switch (key) {
    case KB_LEFT_ARROW:
        close_menu();
        show_menu(menu_tab ? menu_tab - 1 : TAB_COUNT - 1);
        return;
    case KB_RIGHT_ARROW:
        close_menu();
        show_menu((menu_tab + 1) % TAB_COUNT);
        return;
    case KB_UP_ARROW: menu_row = row ? row - 1 : last; break;
    case KB_DOWN_ARROW: menu_row = row == last ? 0 : row + 1; break;
    case '\n':
    case KB_ESC:
    case KB_F10:
        close_menu();
        mode = EDIT;
        if (key == '\n') command(tabs[menu_tab].first + row);
        return;
    default: return;
    }
    if (row != menu_row) {
        draw_menu_row(row);
        draw_menu_row(menu_row);
    }
}
#endif

static void draw(void) {
    fill(0, 0, 320, 200, BG);
    zui_fill(&editor_ui, editor_ui.layout->header, PANEL);
    label(7, 2, "ZSEFX", MINT, PANEL);
    draw_tabs();
    label(267, 2, "F10 MENU", WHITE, PANEL);
    timeline();
    table();
    footer();
}

static void dialog(const char *title) {
    zui_rect area;
    area = dialog_area;
    zui_dialog(&editor_ui, area, title);
}

static void dialog_input(void) {
#ifdef ZSEFX_ZUI_FORMS
    zui_form_draw_field(&editor_ui, &input_dialog.form, &form_state, 0);
#else
    zui_rect area = {33, 95, 254, 13};
    zui_field(&editor_ui, area, mode == PATH ? path : digits, 40, 1);
#endif
}

static void draw_modal(void) {
    switch (mode) {
#ifdef ZSEFX_ZUI_FORMS
    case NUMBER:
    case PATH:
        zui_form_draw(&editor_ui, &input_dialog.form, &form_state);
        break;
#else
    case NUMBER:
        dialog(field == FRAMES ? "Duration in frames" : "Frequency in Hz");
        label(34, 80, field == FRAMES ? "1 to 255 frames" : "0 to 22045 Hz", MINT, PANEL);
        dialog_input();
        label(34, 125, "ENTER APPLY   ESC CANCEL   DEL CLEAR", WHITE, PANEL);
        break;
    case PATH:
        dialog(pending == OPEN ? "Open effect" : pending == EXPORT ? "Export ZGDK header" : "Save effect");
        label(34, 80, pending == EXPORT ? "Destination .h path" : "Effect .zsf path", MINT, PANEL);
        dialog_input();
        label(34, 125, "ENTER OK   ESC CANCEL   DEL CLEAR", WHITE, PANEL);
        break;
#endif
    case DISCARD:
    case OVERWRITE:
        dialog(mode == DISCARD ? "Discard unsaved changes?" : "Overwrite existing file?");
        if (mode == OVERWRITE) label(34, 86, tail(path, 40), GOLD, PANEL);
        label(34, 125, "Y CONFIRM   N OR ESC CANCEL", WHITE, PANEL);
        break;
    case PRESETS:
        dialog("New effect");
        for (byte i = 0; i < sizeof presets / sizeof presets[0]; ++i) {
            zui_rect area = {34, 75 + i * 15, 250, 13};
            zui_button(&editor_ui, area, presets[i].name, i == preset);
        }
        label(34, 126, "UP/DOWN SELECT   ENTER OK   ESC CANCEL", WHITE, PANEL);
        break;
    case HELP:
        dialog("Keyboard help");
        label(34, 74, "ARROWS SELECT CELL   ENTER EDIT", WHITE, PANEL);
        label(34, 85, "ENTER ON WAVE CYCLES THE WAVEFORM", WHITE, PANEL);
        label(34, 96, "A INSERT   D DUPLICATE   DEL DELETE", WHITE, PANEL);
        label(34, 107, "[ / ] MOVE   PGUP/PGDN SCROLL", WHITE, PANEL);
        label(34, 118, "N NEW  O OPEN  S SAVE AS  X EXPORT", WHITE, PANEL);
        label(34, 129, "F10 MENU   SPACE PREVIEW   ESC RETURN", WHITE, PANEL);
        break;
    }
}

static void begin_input(void) {
#ifdef ZSEFX_ZUI_FORMS
    memset(&form_state, 0, sizeof form_state);
    if (mode == PATH) {
        zui_path_dialog_init(&input_dialog, &dialog_area, pending != OPEN,
                             pending == EXPORT ? "Destination .h path" : "Effect .zsf path",
                             path, sizeof path);
        input_dialog.form.title = pending == OPEN ? "Open effect" :
                                  pending == EXPORT ? "Export ZGDK header" : "Save effect";
    } else {
        zui_text_dialog_init(&input_dialog, &dialog_area,
                             field == FRAMES ? "Duration in frames" : "Frequency in Hz",
                             field == FRAMES ? "1 to 255 frames" : "0 to 22045 Hz",
                             digits, sizeof digits);
        input_dialog.form.hint = "ENTER APPLY   ESC CANCEL   DEL CLEAR";
    }
#endif
    input_error = shown_input_error = 0;
    input_repaint = INPUT_NEW;
    input_submit = 0;
    path_shift = 0;
}

static void input_changed(void) {
    input_error = 0;
    if (input_repaint == INPUT_READY) input_repaint = INPUT_CHANGED;
}

static void repaint_input(void) {
    if (mode == PATH || mode == NUMBER) {
        if (input_repaint == INPUT_NEW) draw_modal();
        else if (input_repaint == INPUT_CHANGED) dialog_input();
        if (input_error != shown_input_error) {
            fill(34, 112, 252, 7, PANEL);
            if (input_error) label(34, 112, input_error, GOLD, PANEL);
            shown_input_error = input_error;
        }
    }
    input_repaint = INPUT_READY;
}

static void return_to_editor(const char *message) {
    status = message;
    mode = EDIT;
    draw();
}

static void dismiss_dialog(const char *message, byte plot_changed) {
    if (mode != EDIT) {
        zui_rect damage;
        damage = dialog_area;
        /* Include the two pixels of shadow below and to the right. */
        damage.w += 2;
        damage.h += 2;
        if (plot_changed) {
            timeline();
            damage.h -= TIMELINE_BOTTOM - damage.y;
            damage.y = TIMELINE_BOTTOM;
        }
        restore_workspace(&damage);
    }
    mode = EDIT;
    set_status(message);
}

static void select_row(byte row) {
    selection = row;
    if (selection < first) first = selection;
    if (selection >= first + TABLE_ROWS) first = selection - TABLE_ROWS + 1;
    if (effect.count <= TABLE_ROWS) first = 0;
    else if (first > effect.count - TABLE_ROWS) first = effect.count - TABLE_ROWS;
}

static void load_preset(void) {
    effect.count = presets[preset].count;
    memcpy(effect.segments, presets[preset].segments, effect.count * sizeof(Segment));
    filename[0] = 0;
    selection = first = field = dirty = 0;
}

static void stop_preview(void) {
    sfx_play(0);
    playing = 0;
}

static void start_preview(void) {
    if (!audio_ready) {
        return_to_editor("Sound hardware unavailable");
        return;
    }
    for (byte i = 0; i < effect.count; ++i) {
        const Segment *s = &effect.segments[i];
        playback[i].wave = hardware_wave[s->wave];
        playback[i].from_div = SFX_DIV(s->from_hz);
        playback[i].to_div = SFX_DIV(s->to_hz);
        playback[i].frames = s->frames;
    }
    playback[effect.count].frames = 0;
    sfx_play(playback);
    playing = 1;
    status = 0;
    footer();
}

static void path_begin(byte action) {
    mode = PATH;
    if (action == OPEN) path[0] = 0;
    else if (action == EXPORT) {
        if (filename[0]) {
            strcpy(path, filename);
            strcpy(path + strlen(path) - 3, "h");
        } else strcpy(path, "effect.h");
    } else if (filename[0]) strcpy(path, filename);
    else strcpy(path, "effect.zsf");
    begin_input();
}

static void file_write(byte overwrite) {
    byte complete, was_dirty = dirty;
    const char *error = file_save(path, &effect, pending == EXPORT, overwrite, &complete);
    if (complete && pending != EXPORT) {
        strcpy(filename, path);
        dirty = 0;
    }
    dismiss_dialog(error ? error : pending == EXPORT ? "ZGDK header exported" : "Effect saved", 0);
    if (dirty != was_dirty) footer_dirty();
}

static const char *open_effect(const char *name) {
    const char *error = file_load(name, &effect);
    if (!error) {
        strcpy(filename, name);
        selection = first = field = dirty = 0;
    }
    return error;
}

static void path_accept(void) {
    zos_stat_t info;
    if (pending == OPEN) {
        input_error = open_effect(path);
        if (!input_error) return_to_editor(0);
    } else if (!file_suffix(path, pending == EXPORT ? ".h" : ".zsf")) {
        input_error = "Check file extension";
    } else if (!stat(path, &info)) {
        mode = OVERWRITE;
        draw_modal();
    } else file_write(0);
}

static void begin(byte action) {
    switch (action) {
    case NEW:
        mode = PRESETS;
        preset = 0;
        draw_modal();
        break;
    case QUIT: running = 0; break;
    case SAVE:
        if (filename[0]) {
            strcpy(path, filename);
            path_accept();
            break;
        }
        /* Fall through to the path dialog for an untitled effect. */
    default: path_begin(action); break;
    }
}

static void edit_cell(void) {
    Segment *s = &effect.segments[selection];
    if (field == WAVE) {
        s->wave = (s->wave + 1) % WAVE_COUNT;
        dirty = 1;
        table_row(selection);
        footer_dirty();
        set_status(0);
        return;
    }
    effect_number(digits, field == FROM ? s->from_hz : field == TO ? s->to_hz : s->frames);
    mode = NUMBER;
    begin_input();
}

static void accept_number(void) {
    uint32_t value = 0;
    word limit = field == FRAMES ? 255 : EFFECT_MAX_HZ;
    Segment *s = &effect.segments[selection];
    word previous = field == FROM ? s->from_hz : field == TO ? s->to_hz : s->frames;
    for (const char *p = digits; *p; ++p) value = value * 10 + (*p - '0');
    if (!digits[0] || value > limit || (!value && field == FRAMES)) {
        input_error = "Value out of range";
        return;
    }
    if (value == previous) {
        dismiss_dialog(0, 0);
        return;
    }
    if (field == FROM) s->from_hz = (word)value;
    else if (field == TO) s->to_hz = (word)value;
    else s->frames = (byte)value;
    dirty = 1;
    dismiss_dialog(0, 1);
    table_row(selection);
    footer_dirty();
}

static void command(byte action) {
    const char *message = 0;
    byte changed = 0;
    pending = action;
    if (action <= QUIT) {
        if (dirty && (action == NEW || action == OPEN || action == QUIT)) {
            mode = DISCARD;
            draw_modal();
        } else begin(action);
        return;
    }
    switch (action) {
    case INSERT:
    case DUPLICATE: {
        const Segment *source = tone;
        if (action == DUPLICATE) source = &effect.segments[selection];
        if (effect_insert(&effect, selection + 1, source)) {
            select_row(selection + 1);
            changed = 1;
        } else message = "Effect already has 64 segments";
        break;
    }
    case REMOVE:
        if (effect.count == 1) message = "Keep at least one segment";
        else {
            effect_delete(&effect, selection);
            select_row(selection < effect.count ? selection : effect.count - 1);
            changed = 1;
        }
        break;
    case MOVE_UP:
    case MOVE_DOWN:
        if ((action == MOVE_UP && selection) ||
            (action == MOVE_DOWN && selection + 1 < effect.count)) {
            byte next = action == MOVE_UP ? selection - 1 : selection + 1;
            effect_move(&effect, selection, next);
            select_row(next);
            changed = 1;
        }
        break;
    case PLAY: start_preview(); return;
    case GUIDE: mode = HELP; draw_modal(); return;
    }
    if (changed) {
        dirty = 1;
        timeline();
        table();
        footer_dirty();
    }
    set_status(message);
}

static byte input_key(byte key) {
#ifdef ZSEFX_ZUI_FORMS
    byte action = key == KB_DELETE ? ZUI_FORM_CLEAR :
                  key == '\b' ? ZUI_FORM_BACKSPACE : ZUI_FORM_TYPE;
    return zui_form_key(&input_dialog.form, &form_state, action, key) == ZUI_FORM_FIELD_CHANGED;
#else
    char *text = mode == PATH ? path : digits;
    word capacity = mode == PATH ? sizeof path : sizeof digits;
    size_t len = strlen(text);
    if (key == KB_DELETE) text[0] = 0;
    else if (key == '\b' && len) text[len - 1] = 0;
    else if (key >= 32 && key <= 126 && len + 1 < capacity) {
        text[len] = key;
        text[len + 1] = 0;
    } else return 0;
    return 1;
#endif
}

static void handle_modal(byte key) {
    byte accept = key == '\n';
    if (key == KB_ESC) { dismiss_dialog(0, 0); return; }
    switch (mode) {
    case NUMBER:
        if (input_submit) return;
        if (accept) input_submit = 1;
        else if (key == KB_DELETE || key == '\b' || (key >= '0' && key <= '9')) {
            if (input_key(key)) input_changed();
        }
        break;
    case PATH:
        if (input_submit) return;
        if (accept) input_submit = 1;
        else if (input_key(key)) input_changed();
        break;
    case DISCARD:
    case OVERWRITE:
        if (key == 'n') dismiss_dialog(0, 0);
        else if (key == 'y') {
            if (mode == OVERWRITE) file_write(1);
            else begin(pending);
        }
        break;
    case HELP:
        if (accept || key == KB_F1) dismiss_dialog(0, 0);
        break;
    case PRESETS:
        if (accept) { load_preset(); return_to_editor(0); }
        else if (key == KB_UP_ARROW && preset) { --preset; draw_modal(); }
        else if (key == KB_DOWN_ARROW && preset + 1 < sizeof presets / sizeof presets[0]) {
            ++preset;
            draw_modal();
        }
        break;
    }
}

static void handle_key(byte key) {
    static const byte actions[] = {'n', 'o', KB_F2, 's', 'x', 'q', 'a', 'd', KB_DELETE,
                                   '[', ']', ' ', KB_F1};
    byte old_selection, old_first, old_field;
    if (playing) {
        stop_preview();
        footer();
        if (key == ' ' || key == KB_ESC) return;
    }
    if (mode == MENU) { handle_menu(key); return; }
    if (mode != EDIT) { handle_modal(key); return; }
    for (byte i = 0; i < sizeof actions; ++i)
        if (key == actions[i]) { command(i); return; }
    old_selection = selection;
    old_first = first;
    old_field = field;
    switch (key) {
    case KB_F10:
        mode = MENU;
        open_menu();
        return;
    case '\n': edit_cell(); return;
    case KB_UP_ARROW: if (selection) select_row(selection - 1); break;
    case KB_DOWN_ARROW: if (selection + 1 < effect.count) select_row(selection + 1); break;
    case KB_LEFT_ARROW: if (field) --field; break;
    case KB_RIGHT_ARROW: if (field + 1 < FIELD_COUNT) ++field; break;
    case KB_HOME: select_row(0); break;
    case KB_END: select_row(effect.count - 1); break;
    case KB_PG_UP: select_row(selection >= TABLE_ROWS ? selection - TABLE_ROWS : 0); break;
    case KB_PG_DOWN:
        select_row(selection + TABLE_ROWS < effect.count ? selection + TABLE_ROWS : effect.count - 1);
        break;
    default: return;
    }
    if (selection != old_selection) {
        update_highlight();
        if (first != old_first) table_rows();
        else {
            table_row(old_selection);
            table_row(selection);
        }
    } else if (field != old_field) table_row(selection);
    set_status(0);
}

static byte normalized_key(byte key) {
    if (key == KB_NUMPAD_ENTER) return '\n';
    if (key == KB_NUMPAD_DOT) return mode == PATH ? '.' : KB_DELETE;
    if ((mode == NUMBER || mode == PATH) && key >= KB_NUMPAD_0 && key <= KB_NUMPAD_9)
        return '0' + key - KB_NUMPAD_0;
    return key;
}

static void keyboard_event(byte raw) {
    static byte released, down[256];
    byte identity, key, repeat;
    if (raw == KB_RELEASED) { released = 1; return; }
    if (raw == KB_LEFT_SHIFT || raw == KB_RIGHT_SHIFT) {
        byte mask = raw == KB_LEFT_SHIFT ? 1 : 2;
        if (released) path_shift &= ~mask;
        else if (mode == PATH) path_shift |= mask;
        released = 0;
        return;
    }

    /* Keep release tracking independent of the current dialog and its key mapping. */
    identity = raw;
    if (raw == KB_NUMPAD_ENTER) identity = '\n';
    if (raw == KB_NUMPAD_DOT) identity = KB_DELETE;
    if (released) {
        down[identity] = 0;
        released = 0;
        return;
    }

    key = normalized_key(raw);
    repeat = (mode == PATH || mode == NUMBER) ? key == '\b' :
             (key >= KB_UP_ARROW && key <= KB_RIGHT_ARROW);
    if (down[identity] && !repeat) return;
    down[identity] = 1;
    if (key == KB_CAPS_LOCK) {
        caps_lock ^= 1;
        return;
    }
    if (mode == PATH) {
        if (key >= 'a' && key <= 'z' && (!!path_shift != caps_lock)) key -= 'a' - 'A';
        if (path_shift && key == ';') key = ':';
        if (path_shift && key == '-') key = '_';
    }
    handle_key(key);
}

static void poll_keyboard(void) {
    static byte keys[64];
    static byte quiet_frames, previous_blank;
    byte received = 0;
    word count;
    /* Drain the raw queue before painting. Allow room for release markers as well as keys. */
    do {
        count = sizeof keys;
        if (read(DEV_STDIN, keys, &count)) { running = 0; return; }
        if (count) received = 1;
        for (word i = 0; i < count && running; ++i) keyboard_event(keys[i]);
    } while (count && running);
    if (!running || (mode != PATH && mode != NUMBER)) return;
    if (input_repaint != INPUT_READY || input_submit || input_error != shown_input_error) {
        byte blank = video_in_vblank();
        /* Keep polling through a quiet video frame so a PS/2 burst can finish. */
        if (received) quiet_frames = 0;
        else if (blank && !previous_blank) ++quiet_frames;
        previous_blank = blank;
        if (quiet_frames < 2) return;
        if (input_submit) {
            input_submit = 0;
            if (mode == PATH) path_accept();
            else accept_number();
        }
        repaint_input();
    }
}

int main(int argc, char **argv) {
    if (ioctl(DEV_STDIN, KB_CMD_SET_MODE, (void *)(KB_MODE_RAW | KB_READ_NON_BLOCK))) return 1;
    if (!video_start()) {
        ioctl(DEV_STDIN, KB_CMD_SET_MODE, (void *)KB_MODE_COOKED);
        return 1;
    }
    audio_ready = sound_init_hardware() == 0;
    if (audio_ready) sfx_init(VOICE3, VOL_75);
    load_preset();
    /* Zeal OS passes user arguments starting at argv[0]. */
    if (argc && argv && argv[0] && argv[0][0]) {
        if (strlen(argv[0]) >= sizeof filename) status = "Effect path is too long";
        else status = open_effect(argv[0]);
    }
    draw();
    while (running) {
        if (playing) {
            video_next_frame();
            sfx_tick();
            if (!sfx_active()) { playing = 0; footer(); }
        }
        poll_keyboard();
    }
    if (audio_ready) { stop_preview(); sound_deinit(); }
    ioctl(DEV_STDIN, KB_CMD_SET_MODE, (void *)KB_MODE_COOKED);
    video_stop();
    return 0;
}
