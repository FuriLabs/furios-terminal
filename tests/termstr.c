/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../termview.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <string.h>

static ul_termview view;

/* The headless test has no clock or display backend. */
uint32_t ul_get_tick(void) { return 0; }

static void collect(ul_termstr_command command, const char *text, unsigned int parameter) {
    ul_termview_apply(&view, command, text, parameter);
}

static void reset_view(unsigned int columns) {
    view = (ul_termview){.font = &lv_font_unscii_16, .width = columns * 16};
}

static void check(const char *input, size_t length, const char *expected, uint32_t cursor, unsigned int columns) {
    /* Hold the byte stream and initial state fixed; vary only read boundaries. */
    for (size_t split = 0; split <= length; split++) {
        ul_termstr_parser parser = {0};
        reset_view(columns);
        ul_termstr_process(&parser, input, split, collect);
        ul_termstr_process(&parser, input + split, length - split, collect);
        if (strcmp(view.text, expected) != 0 || view.cursor != cursor)
            fprintf(stderr, "split=%zu: expected <%s> @%u; got <%s> @%u\n", split, expected, cursor, view.text, view.cursor);
        assert(strcmp(view.text, expected) == 0);
        assert(view.cursor == cursor);
        assert(view.length == strlen(expected));
    }
    ul_termstr_parser parser = {0};
    reset_view(columns);
    for (size_t i = 0; i < length; i++)
        ul_termstr_process(&parser, input + i, 1, collect);
    assert(strcmp(view.text, expected) == 0 && view.cursor == cursor);
}

int main(void) {
    lv_init();
    static const struct { const char *input; const char *expected; uint32_t cursor; } cases[] = {
        {"first\r\nsecond\nthird", "first\nsecond\nthird", 18},
        {"abcdef\rXY\033[K", "XY    ", 2},
        {"a\xc3\xa9z\r\xe2\x82\xacX", "\xe2\x82\xacXz", 4},
        {"abc\bX", "abX", 3},
        {"abc\r\033[1KZ", "Zbc", 1},
        {"abc\r\033[2KZ", "Z  ", 1},
        {"a\tb", "a       b", 9},
        {"abcdefghi\r\tX", "abcdefghX", 9},
        {"\xc3\xa9\r\tX", "\xc3\xa9       X", 10},
        {"old\033[H\033[2J\033[3Jafter", "after", 5},
        {"old\033cafter", "after", 5},
        {"old\033[2Jnew", "new", 3},
        {"old\033[2J", "", 0},
        {"old\033[J\033[1J\033[3Jnew", "oldnew", 6},
        {"a\033[31mred\033[0mz", "aredz", 5},
        {"a\033[1;38;5;196mred\033[0mz", "aredz", 5},
        {"a\033[?25lb\033[?25h", "ab", 2},
        {"a\033]0;title\ab", "ab", 2},
        {"a\033]8;;https://example.com\033\\link\033]8;;\033\\b", "alinkb", 6},
        {"a\033Ppayload\astill payload\033\\b", "ab", 2},
        {"a\033(Bb", "ab", 2},
        {"a\033[999999999999K\033[9Cb", "ab", 2},
        {"a\033[31\030b\033[0\032c", "abc", 3},
        {"literal ^@ text", "literal ^@ text", 15},
        {"caf\xc3\xa9 \xe2\x82\xac \xf0\x9f\x98\x80", "caf\xc3\xa9 \xe2\x82\xac \xf0\x9f\x98\x80", 14},
        {"\xc0\xafX\xe2Y\xed\xa0\x80Z", "XYZ", 3},
        {"abc\033[", "abc", 3},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
        check(cases[i].input, strlen(cases[i].input), cases[i].expected, cases[i].cursor, 80);
    const char binary[] = {'a', '\0', 'b', '\r', '\n', 'c'};
    check(binary, sizeof(binary), "ab\nc", 4, 80);
    check("old\nabcdefgh\rX", 14, "old\nXbcdefgh", 5, 8);
    check("abcdefghij\rX\033[K", 15, "abcdefghX ", 9, 8);
    check("abcdefghij\r\bX", 13, "abcdefghXj", 9, 8);

    char boundary[140];
    memset(boundary, 'x', 127);
    strcpy(boundary + 127, "\xe2\x82\xac");
    check(boundary, strlen(boundary), boundary, 130, 80);

    ul_termstr_parser parser = {0};
    reset_view(80);
    for (size_t i = 0; i < UL_TERMVIEW_CAPACITY; i++)
        ul_termstr_process(&parser, "\xc3\xa9", 2, collect);
    assert(view.length == UL_TERMVIEW_CAPACITY);
    assert(view.cursor == view.length);
    assert(_lv_txt_get_encoded_length(view.text) == UL_TERMVIEW_CAPACITY / 2);
    ul_termstr_process(&parser, "abc", 3, collect);
    assert(view.length == UL_TERMVIEW_CAPACITY - 1 && view.cursor == view.length);
    assert(strncmp(view.text, "\xc3\xa9", 2) == 0);
    /* Identical consecutive chunks must all be retained, up to the byte cap. */
    ul_termstr_process(&parser, "\r\nrepeat\r\nrepeat\r\n", 18, collect);
    assert(strstr(view.text, "\nrepeat\nrepeat\n") != NULL);

    reset_view(8);
    view.line_space = 4;
    unsigned int rows = (LV_COORD_MAX + view.line_space) / (lv_font_get_line_height(view.font) + view.line_space);
    for (unsigned int i = 0; i < rows; i++)
        ul_termstr_process(&parser, "x\r\n", 3, collect);
    assert(ul_termview_trim(&view, view.text) == 2);
    char visible[UL_TERMVIEW_CAPACITY + 16];
    snprintf(visible, sizeof(visible), "%s123456789", view.text);
    assert(ul_termview_trim(&view, visible) == 2);
    assert(view.length == (rows - 2) * 2 && view.cursor == view.length);
    puts("termstr: split streams, transcript controls and bounded history passed");
    return 0;
}
