/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef UL_TERMVIEW_H
#define UL_TERMVIEW_H

#include "lvgl/lvgl.h"
#include "termstr.h"

#define UL_TERMVIEW_CAPACITY 9314

/* A bounded output transcript, not an addressable terminal screen. Positions
 * are UTF-8 byte offsets. LF starts the next displayed line at column zero. */
typedef struct {
    char text[UL_TERMVIEW_CAPACITY + 5];
    uint32_t length;
    uint32_t cursor;
    const lv_font_t *font;
    lv_coord_t letter_space;
    lv_coord_t line_space;
    lv_coord_t width;
} ul_termview;

void ul_termview_apply(ul_termview *view, ul_termstr_command command, const char *text, unsigned int parameter);

/* Fit the transcript plus draft in an LVGL label. Return the number of
 * leading bytes removed from the transcript, never from the draft. */
uint32_t ul_termview_trim(ul_termview *view, const char *visible);

#endif