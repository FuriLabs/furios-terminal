/**
 * Copyright 2021 Johannes Marbach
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


#ifndef UL_TERMINAL_H
#define UL_TERMINAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "lvgl/lvgl.h"
#include "lv_drv_conf.h"
#include "squeek2lvgl/sq2lv.h"

#define BUFFER_SIZE 4096

/**
 * Prepare the current TTY for graphics output.
 */
bool ul_terminal_prepare_current_terminal(int term_width, int term_height);

/**
 * Queue a copy of the input, optionally followed by a newline or tab.
 * Pass '\0' as the terminator to forward keys directly to the PTY.
 * Return false if the caller should keep the draft and retry later.
 */
bool ul_terminal_submit_input(const char *text, char terminator);

/**
 * Cancel pending input and request SIGINT or SIGTSTP for the shell.
 */
void ul_terminal_interrupt(int signo);

/**
 * Copy and consume pending PTY output. The result is a byte count, not a
 * NUL-terminated string. Parsing and widget updates belong to the UI thread.
 */
size_t ul_terminal_read_output(char *buffer, size_t capacity);

#endif /* UL_TERMINAL_H */
