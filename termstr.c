/**
 * Copyright 2024 David Badiei
 *
 * This file is part of furios-terminal, hereafter referred to as the program.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include "termstr.h"

#include <string.h>

enum {
    TEXT,
    ESCAPE,
    ESCAPE_INTERMEDIATE,
    CSI,
    CONTROL_STRING,
    CONTROL_STRING_ESCAPE
};

static void flush_text(ul_termstr_parser *parser, ul_termstr_output_cb output);
static void append_text(ul_termstr_parser *parser, const char *text, size_t length, ul_termstr_output_cb output);
static void process_csi(ul_termstr_parser *parser, unsigned char final, ul_termstr_output_cb output);

void ul_termstr_process(ul_termstr_parser *parser, const char *buffer, size_t length, ul_termstr_output_cb output) {
    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)buffer[i];

        /* ESC restarts a sequence; CAN and SUB cancel an incomplete sequence. */
        if (c == 0x1b && parser->state != CONTROL_STRING && parser->state != CONTROL_STRING_ESCAPE) {
            flush_text(parser, output);
            parser->utf8_length = 0;
            parser->utf8_remaining = 0;
            parser->state = ESCAPE;
            continue;
        }
        if (c == 0x18 || c == 0x1a) {
            parser->state = TEXT;
            parser->utf8_length = 0;
            parser->utf8_remaining = 0;
            continue;
        }
        if (c < 0x20 && parser->state != CONTROL_STRING && parser->state != CONTROL_STRING_ESCAPE) {
            flush_text(parser, output);
            parser->utf8_length = 0;
            parser->utf8_remaining = 0;
            switch (c) {
            case '\n': output(UL_TERMSTR_NEWLINE, NULL, 0); break;
            case '\r': output(UL_TERMSTR_CARRIAGE_RETURN, NULL, 0); break;
            case '\t': output(UL_TERMSTR_TAB, NULL, 0); break;
            case '\b': output(UL_TERMSTR_BACKSPACE, NULL, 0); break;
            default: break;
            }
            continue;
        }

        switch (parser->state) {
        case TEXT:
            if (parser->utf8_remaining != 0) {
                if ((c & 0xc0) == 0x80) {
                    parser->utf8[parser->utf8_length++] = (char)c;
                    parser->codepoint = (parser->codepoint << 6) | (c & 0x3f);
                    if (--parser->utf8_remaining == 0) {
                        uint32_t codepoint = parser->codepoint;
                        if (codepoint >= parser->minimum_codepoint && codepoint <= 0x10ffff &&
                            !(codepoint >= 0xd800 && codepoint <= 0xdfff)) {
                            append_text(parser, parser->utf8, parser->utf8_length, output);
                        }
                        parser->utf8_length = 0;
                    }
                    break;
                }
                parser->utf8_length = 0;
                parser->utf8_remaining = 0;
            }

            if (c >= 0x20 && c < 0x7f) {
                append_text(parser, (const char *)&buffer[i], 1, output);
            } else if (c >= 0xc2 && c <= 0xf4) {
                parser->utf8[0] = (char)c;
                parser->utf8_length = 1;
                parser->utf8_remaining = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
                parser->codepoint = c & (c < 0xe0 ? 0x1f : c < 0xf0 ? 0x0f : 0x07);
                parser->minimum_codepoint = c < 0xe0 ? 0x80 : c < 0xf0 ? 0x800 : 0x10000;
            }
            break;

        case ESCAPE:
            parser->state = TEXT;
            if (c == '[') {
                parser->parameter = 0;
                parser->ignore_csi = false;
                parser->state = CSI;
            } else if (c == ']' || c == 'P' || c == 'X' || c == '^' || c == '_') {
                parser->osc = c == ']';
                parser->state = CONTROL_STRING;
            } else if (c >= 0x20 && c <= 0x2f) {
                parser->state = ESCAPE_INTERMEDIATE;
            } else if (c == 'c') {
                output(UL_TERMSTR_CLEAR, NULL, 0);
            }
            break;

        case ESCAPE_INTERMEDIATE:
            if (c >= 0x30 && c <= 0x7e)
                parser->state = TEXT;
            break;

        case CSI:
            if (c >= 0x40 && c <= 0x7e) {
                if (!parser->ignore_csi)
                    process_csi(parser, c, output);
                parser->state = TEXT;
            } else if (c >= '0' && c <= '9' && !parser->ignore_csi) {
                if (parser->parameter > (65535U - (c - '0')) / 10U)
                    parser->ignore_csi = true;
                else
                    parser->parameter = parser->parameter * 10U + c - '0';
            } else if (c >= 0x20) {
                /* Private modes, intermediate bytes and multi-parameter
                 * formatting are consumed without exposing their payload. */
                parser->ignore_csi = true;
            }
            break;

        case CONTROL_STRING:
            if (c == 0x1b)
                parser->state = CONTROL_STRING_ESCAPE;
            else if (parser->osc && c == '\a')
                parser->state = TEXT;
            break;

        case CONTROL_STRING_ESCAPE:
            if (c == '\\' || (parser->osc && c == '\a'))
                parser->state = TEXT;
            else if (c != 0x1b)
                parser->state = CONTROL_STRING;
            break;
        }
    }
    flush_text(parser, output);
}

static void flush_text(ul_termstr_parser *parser, ul_termstr_output_cb output) {
    if (parser->text_length == 0)
        return;
    parser->text[parser->text_length] = '\0';
    output(UL_TERMSTR_TEXT, parser->text, 0);
    parser->text_length = 0;
}

static void append_text(ul_termstr_parser *parser, const char *text, size_t length, ul_termstr_output_cb output) {
    if (parser->text_length + length >= sizeof(parser->text))
        flush_text(parser, output);
    memcpy(parser->text + parser->text_length, text, length);
    parser->text_length += length;
}

static void process_csi(ul_termstr_parser *parser, unsigned char final, ul_termstr_output_cb output) {
    unsigned int parameter = parser->parameter;
    if (final == 'J' && parameter == 2)
        output(UL_TERMSTR_CLEAR, NULL, 0);
    else if (final == 'K' && parameter <= 2)
        output(UL_TERMSTR_ERASE_LINE, NULL, parameter);
}
