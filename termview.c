/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "termview.h"

#include <string.h>

static uint32_t next_line(const ul_termview *view, const char *text);
static uint32_t drop_prefix(ul_termview *view, uint32_t cut);
static void write_text(ul_termview *view, const char *text);
static void erase_line(ul_termview *view, uint32_t start, uint32_t end, unsigned int mode);

void ul_termview_apply(ul_termview *view, ul_termstr_command command, const char *text, unsigned int parameter) {
    if (command == UL_TERMSTR_TEXT) {
        write_text(view, text);
        return;
    }
    if (command == UL_TERMSTR_CLEAR) {
        view->length = view->cursor = 0;
        view->text[0] = '\0';
        return;
    }

    /* The cursor stays on the last logical line. Only its soft wraps matter. */
    uint32_t start = 0, end = view->length;
    if (command != UL_TERMSTR_NEWLINE || view->cursor < view->length) {
        end = view->cursor;
        while (end && view->text[end - 1] != '\n')
            end--;
        do {
            start = end;
            end += next_line(view, view->text + start);
        } while (end <= view->cursor && end < view->length);
    }

    if (command == UL_TERMSTR_NEWLINE) {
        view->cursor = end;
        if (end == view->length)
            write_text(view, "\n");
    } else if (command == UL_TERMSTR_CARRIAGE_RETURN) {
        view->cursor = start;
    } else if (command == UL_TERMSTR_BACKSPACE) {
        if (view->cursor > start)
            _lv_txt_encoded_prev(view->text, &view->cursor);
    } else if (command == UL_TERMSTR_TAB) {
        uint32_t column = _lv_txt_encoded_get_char_id(view->text + start, view->cursor - start);
        uint32_t count = 8 - column % 8;
        while (count && view->cursor < end) {
            _lv_txt_encoded_next(view->text, &view->cursor);
            count--;
        }
        if (count && end == view->length)
            write_text(view, &"        "[8 - count]);
    } else if (command == UL_TERMSTR_ERASE_LINE) {
        erase_line(view, start, end, parameter);
    }
}

uint32_t ul_termview_trim(ul_termview *view, const char *visible) {
    int pitch = lv_font_get_line_height(view->font) + view->line_space;
    uint32_t limit = (LV_COORD_MAX + view->line_space) / pitch;
    uint32_t lines = 1, cut = 0, pos = 0;

    /* Count soft wraps and the empty line after a trailing newline. */
    while (visible[pos] && cut < view->length) {
        pos += next_line(view, visible + pos);
        if (!visible[pos] && visible[pos - 1] != '\n')
            break;
        if (++lines > limit)
            cut += next_line(view, visible + cut);
    }
    return cut ? drop_prefix(view, LV_MIN(cut, view->length)) : 0;
}

static uint32_t next_line(const ul_termview *view, const char *text) {
    return _lv_txt_get_next_line(text, view->font, view->letter_space, view->width, NULL, LV_TEXT_FLAG_NONE);
}

static uint32_t drop_prefix(ul_termview *view, uint32_t cut) {
    while (!_lv_txt_encoded_size(view->text + cut))
        cut++;
    memmove(view->text, view->text + cut, view->length - cut + 1);
    view->length -= cut;
    view->cursor = view->cursor > cut ? view->cursor - cut : 0;
    return cut;
}

static void write_text(ul_termview *view, const char *text) {
    /* Overwrite one character at a time, then append the remainder in bulk. */
    while (*text && view->cursor < view->length) {
        char *dest = view->text + view->cursor;
        uint32_t size = _lv_txt_encoded_size(text);
        if (!size)
            return;
        uint32_t old = _lv_txt_encoded_size(dest);
        if (size != old) {
            memmove(dest + size, dest + old, view->length - view->cursor - old + 1);
            view->length = view->length - old + size;
        }
        memcpy(dest, text, size);
        text += size;
        view->cursor += size;
        if (view->length > UL_TERMVIEW_CAPACITY)
            drop_prefix(view, view->length - UL_TERMVIEW_CAPACITY);
    }
    if (!*text)
        return;

    size_t size = strlen(text);
    if (size > UL_TERMVIEW_CAPACITY) {
        /* Keep the tail and skip any partial character at its start. */
        memcpy(view->text, text + size - UL_TERMVIEW_CAPACITY, UL_TERMVIEW_CAPACITY + 1);
        view->cursor = view->length = UL_TERMVIEW_CAPACITY;
        drop_prefix(view, 0);
        return;
    }
    if (view->length + size > UL_TERMVIEW_CAPACITY)
        drop_prefix(view, view->length + size - UL_TERMVIEW_CAPACITY);
    memcpy(view->text + view->length, text, size + 1);
    view->length += size;
    view->cursor = view->length;
}

static void erase_line(ul_termview *view, uint32_t start, uint32_t end, unsigned int mode) {
    if (mode == 0)
        start = view->cursor;
    else if (mode == 1 && view->cursor < end)
        end = view->cursor + _lv_txt_encoded_size(view->text + view->cursor);
    else if (mode > 2)
        return;

    uint32_t count = _lv_txt_encoded_get_char_id(view->text + start, end - start);
    uint32_t cursor = _lv_txt_encoded_get_char_id(view->text + start, view->cursor - start);
    memset(view->text + start, ' ', count);
    memmove(view->text + start + count, view->text + end, view->length - end + 1);
    view->length -= end - start - count;
    view->cursor = start + cursor;
}
