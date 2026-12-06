/* SPDX-License-Identifier: ISC */
#pragma once

#ifndef NS2USB_ASYNC_WRITER
#define NS2USB_ASYNC_WRITER 0
#endif
#ifndef NS2USB_COALESCE_MIB
#define NS2USB_COALESCE_MIB 0
#endif
#if NS2USB_ASYNC_WRITER && NS2USB_COALESCE_MIB
#error Select exactly one experimental writer
#endif

#if NS2USB_ASYNC_WRITER
#include <stdbool.h>
#include <stdint.h>
#ifdef __SWITCH__
#include <switch.h>
typedef Mutex up_mutex_t;
typedef CondVar up_cond_t;
typedef Thread up_thread_t;
#else
#include <pthread.h>
typedef pthread_mutex_t up_mutex_t;
typedef pthread_cond_t up_cond_t;
typedef pthread_t up_thread_t;
#endif
enum { UP_SLOTS = 4 };
typedef int (*up_sink_t)(void *, const uint8_t *, uint32_t);
typedef struct {
    up_mutex_t lock;
    up_cond_t changed;
    up_thread_t worker;
    up_sink_t sink;
    void *ctx;
    struct { unsigned slot; const uint8_t *data; uint32_t len; } tasks[UP_SLOTS];
    unsigned rd, wr, count;
    bool busy[UP_SLOTS], closing, failed;
} upload_pipe_t;
bool upload_pipe_start(upload_pipe_t *, up_sink_t, void *);
void upload_pipe_wait_slot(upload_pipe_t *, unsigned);
void upload_pipe_push(upload_pipe_t *, unsigned, const uint8_t *, uint32_t);
bool upload_pipe_finish(upload_pipe_t *);
#endif
