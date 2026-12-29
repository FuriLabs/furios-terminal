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


#include "terminal.h"

#include "log.h"

#include <fcntl.h>
#include <stdbool.h>
#include <unistd.h>

#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <poll.h>
#include <pthread.h>
#include <pty.h>
#include <signal.h>

/**
 * Static variables
 */

static char terminal_buffer[BUFFER_SIZE];
static size_t terminal_buffer_length = 0;

/* NUL-separated input records, including any Enter or Tab byte. Keep room
 * for another full line while the first write is still in progress. */
static char pending_input[2 * (BUFFER_SIZE + 1)];
static size_t pending_length;
static size_t written;
static bool interrupt_pending;
static bool suspend_pending;

static int pid = 0;
static int sig_int_pid = -1;
static int tty_fd = 0;

static pthread_mutex_t tty_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t output_consumed = PTHREAD_COND_INITIALIZER;

/**
 * Static prototypes
 */

static void* tty_thread(void* arg);

static void run_kill_child_pids(int signal);

static void clean_command_buffer();

typedef struct term_dimen
{
    int width;
    int height;
} term_dimen;

/**
 * Static functions
 */

static void run_kill_child_pids(int signal) {
    char number_buffer[20];
    sprintf(number_buffer, "%d", sig_int_pid);
    char *command_to_send = (char*)malloc(strlen("pgrep -P ") + strlen(number_buffer) + 1);
    strcpy(command_to_send, "pgrep -P ");
    strcat(command_to_send, number_buffer);
    FILE *fp = popen(command_to_send, "r");
    free(command_to_send);
    if (fp == NULL)
        return;
    while (fgets(number_buffer, 20, fp) != NULL)
        kill(atoi(number_buffer), signal);
    pclose(fp);
}

/* Called with tty_mutex held. The keyboard draft belongs to the UI. */
static void clean_command_buffer(void) {
    memset(pending_input, 0, pending_length);
    pending_length = written = 0;
}

static void* tty_thread(void* arg)
{
    struct winsize ws = {0};
    struct term_dimen *tty_dimen = (struct term_dimen*)arg;

    ws.ws_col = tty_dimen->width / 8; //max width of font_32
    ws.ws_row = tty_dimen->height / 16; //max height of font_32
    pid = forkpty(&tty_fd, NULL, NULL, &ws);
    if (pid < 0) {
        ul_log(UL_LOG_LEVEL_ERROR, "Could not create PTY");
        return NULL;
    }
    if (sig_int_pid < 0)
        sig_int_pid = pid;

    if (pid == 0) {
        putenv("TERM=xterm");
        char* shell = getenv("SHELL");
        if (shell == NULL) {
            shell = "/bin/sh";
        }
        char* args[] = { shell, "-l", "-i", NULL };
        execvp(args[0], args);
        _exit(127);
    } else {
        int flags = fcntl(tty_fd, F_GETFL);
        if (flags < 0 || fcntl(tty_fd, F_SETFL, flags | O_NONBLOCK) < 0) {
            ul_log(UL_LOG_LEVEL_ERROR, "Could not configure PTY");
            close(tty_fd);
            return NULL;
        }

        struct pollfd p = { tty_fd, 0, 0 };
        while (1) {
            pthread_mutex_lock(&tty_mutex);
            p.events = terminal_buffer_length == 0 ? POLLIN : 0;
            if (pending_length > 0)
                p.events |= POLLOUT;
            pthread_mutex_unlock(&tty_mutex);
            if (poll(&p, 1, 10) < 0) {
                if (errno == EINTR)
                    continue;
                break;
            }
            if (p.revents & POLLNVAL)
                break;

            pthread_mutex_lock(&tty_mutex);
            /* A hangup is reported even if POLLIN was disabled while the UI
             * owned the previous chunk. Drain the PTY before closing it. */
            bool hung_up = p.revents & (POLLHUP | POLLERR);
            if (hung_up) {
                while (terminal_buffer_length > 0)
                    pthread_cond_wait(&output_consumed, &tty_mutex);
            }

            if (!hung_up && (interrupt_pending || suspend_pending)) {
                int signo = interrupt_pending ? SIGINT : SIGTSTP;
                if (interrupt_pending) {
                    interrupt_pending = false;
                } else {
                    suspend_pending = false;
                }
                pthread_mutex_unlock(&tty_mutex);
                run_kill_child_pids(signo);
                kill(pid, signo);
                continue;
            }

            if ((p.revents & POLLIN) || hung_up) {
                ssize_t length = read(tty_fd, terminal_buffer, sizeof(terminal_buffer));
                if (length == 0 || (length < 0 && errno != EINTR && (hung_up || errno != EAGAIN))) {
                    pthread_mutex_unlock(&tty_mutex);
                    break;
                }
                if (length > 0)
                    terminal_buffer_length = (size_t)length;
            }
            if (!hung_up && (p.revents & POLLOUT) && pending_length > 0) {
                size_t length = strlen(pending_input);
                char first_word[5] = {0};
                if (pending_input[length - 1] == '\n')
                    sscanf(pending_input, "%4s", first_word);
                if (strcmp(first_word, "exit") == 0) {
                    run_kill_child_pids(SIGTERM);
                    kill(pid, SIGTERM);
                    close(tty_fd);
                    pthread_mutex_unlock(&tty_mutex);
                    exit(0);
                }

                ssize_t count = write(tty_fd, pending_input + written, length - written);
                if (count > 0)
                    written += (size_t)count;
                else if (count < 0 && errno != EINTR && errno != EAGAIN) {
                    ul_log(UL_LOG_LEVEL_ERROR, "Could not write PTY input");
                    pthread_mutex_unlock(&tty_mutex);
                    break;
                }
                if (written == length) {
                    if (pending_length == length + 1) {
                        clean_command_buffer();
                    } else {
                        pending_length -= length + 1;
                        memmove(pending_input, pending_input + length + 1, pending_length);
                        written = 0;
                    }
                }
            }
            pthread_mutex_unlock(&tty_mutex);
        }
        close(tty_fd);
    }

    return NULL;
}


/**
 * Public functions
 */

bool ul_terminal_prepare_current_terminal(int term_width, int term_height) {

    pthread_t tty_id;

    struct term_dimen dimen;

    dimen.width = term_width;
    dimen.height = term_height;

    if (pthread_create(&tty_id, NULL, tty_thread, (void*)&dimen) != 0) {
        ul_log(UL_LOG_LEVEL_WARNING, "Could not start TTY thread");
        return false;
    }

    return true;
}

bool ul_terminal_submit_input(const char *text, char terminator) {
    size_t length = strlen(text);
    if (length >= BUFFER_SIZE || (terminator && terminator != '\n' && terminator != '\t')) {
        return false;
    }
    if (!length && !terminator)
        return true;

    pthread_mutex_lock(&tty_mutex);
    if (length + (terminator ? 2 : 1) > sizeof(pending_input) - pending_length) {
        pthread_mutex_unlock(&tty_mutex);
        return false;
    }
    memcpy(pending_input + pending_length, text, length);
    pending_length += length;
    if (terminator)
        pending_input[pending_length++] = terminator;
    pending_input[pending_length++] = '\0';
    pthread_mutex_unlock(&tty_mutex);
    return true;
}

void ul_terminal_interrupt(int signo) {
    pthread_mutex_lock(&tty_mutex);
    clean_command_buffer();
    if (signo == SIGINT) {
        interrupt_pending = true;
    } else if (signo == SIGTSTP) {
        suspend_pending = true;
    }
    pthread_mutex_unlock(&tty_mutex);
}

size_t ul_terminal_read_output(char *buffer, size_t capacity) {
    pthread_mutex_lock(&tty_mutex);
    size_t length = terminal_buffer_length < capacity ? terminal_buffer_length : capacity;
    memcpy(buffer, terminal_buffer, length);
    terminal_buffer_length -= length;
    memmove(terminal_buffer, terminal_buffer + length, terminal_buffer_length);
    if (length && terminal_buffer_length == 0)
        pthread_cond_signal(&output_consumed);
    pthread_mutex_unlock(&tty_mutex);
    return length;
}
