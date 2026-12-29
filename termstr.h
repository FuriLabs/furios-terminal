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

#ifndef UL_TERMSTR_H
#define UL_TERMSTR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
	UL_TERMSTR_TEXT,
	UL_TERMSTR_NEWLINE,
	UL_TERMSTR_CARRIAGE_RETURN,
	UL_TERMSTR_TAB,
	UL_TERMSTR_BACKSPACE,
	UL_TERMSTR_CLEAR,
	UL_TERMSTR_ERASE_LINE
} ul_termstr_command;

typedef void (*ul_termstr_output_cb)(ul_termstr_command command, const char *text, unsigned int parameter);

typedef struct {
	unsigned int state;
	unsigned int parameter;
	bool ignore_csi;
	bool osc;
	char text[129];
	size_t text_length;
	char utf8[5];
	unsigned int utf8_length;
	unsigned int utf8_remaining;
	uint32_t codepoint;
	uint32_t minimum_codepoint;
} ul_termstr_parser;

/**
 * Process one output chunk. Zero-initialise the parser once per PTY stream.
 * Formatting and unsupported screen operations are discarded. Supported text
 * controls are emitted separately. ESC c and CSI 2 J reset the transcript.
 * Incomplete escape sequences and UTF-8 characters survive reads.
 */
void ul_termstr_process(ul_termstr_parser *parser, const char *buffer, size_t length, ul_termstr_output_cb output);

#endif /* UL_TERMSTR_H */
