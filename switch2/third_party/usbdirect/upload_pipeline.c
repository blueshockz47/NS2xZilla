/* SPDX-License-Identifier: ISC */
#include "upload_pipeline.h"
#if NS2USB_ASYNC_WRITER
#include <assert.h>
#include <string.h>
#ifdef __SWITCH__
#define LOCK(p) mutexLock(&(p)->lock)
#define UNLOCK(p) mutexUnlock(&(p)->lock)
#define WAIT(p) condvarWait(&(p)->changed, &(p)->lock)
#define SIGNAL(p) condvarWakeAll(&(p)->changed)
#else
#define LOCK(p) pthread_mutex_lock(&(p)->lock)
#define UNLOCK(p) pthread_mutex_unlock(&(p)->lock)
#define WAIT(p) pthread_cond_wait(&(p)->changed, &(p)->lock)
#define SIGNAL(p) pthread_cond_broadcast(&(p)->changed)
#endif

#ifdef __SWITCH__
static void writer(void *ctx)
#else
static void *writer(void *ctx)
#endif
{
    upload_pipe_t *p = ctx;
    LOCK(p);
    for (;;) {
        while (!p->count && !p->closing) WAIT(p);
        if (!p->count) break;
        unsigned i = p->rd;
        unsigned slot = p->tasks[i].slot;
        const uint8_t *data = p->tasks[i].data;
        uint32_t len = p->tasks[i].len;
        bool skip = p->failed;
        p->rd = (i + 1) % UP_SLOTS;
        --p->count;
        UNLOCK(p);
        bool failed = !skip && p->sink(p->ctx, data, len) < 0;
        LOCK(p);
        p->failed |= failed;
        p->busy[slot] = false;
        SIGNAL(p);
    }
    UNLOCK(p);
#ifndef __SWITCH__
    return NULL;
#endif
}

bool upload_pipe_start(upload_pipe_t *p, up_sink_t sink, void *ctx)
{
    memset(p, 0, sizeof(*p));
    p->sink = sink; p->ctx = ctx;
#ifdef __SWITCH__
    mutexInit(&p->lock);
    condvarInit(&p->changed);
    if (R_FAILED(threadCreate(&p->worker, writer, p, NULL, 0x20000, 0x2B, -2))) return false;
    if (R_FAILED(threadStart(&p->worker))) { threadClose(&p->worker); return false; }
#else
    if (pthread_mutex_init(&p->lock, NULL)) return false;
    if (pthread_cond_init(&p->changed, NULL)) { pthread_mutex_destroy(&p->lock); return false; }
    if (pthread_create(&p->worker, NULL, writer, p)) {
        pthread_cond_destroy(&p->changed);
        pthread_mutex_destroy(&p->lock);
        return false;
    }
#endif
    return true;
}

void upload_pipe_wait_slot(upload_pipe_t *p, unsigned slot)
{
    LOCK(p);
    while (p->busy[slot]) WAIT(p);
    UNLOCK(p);
}

void upload_pipe_push(upload_pipe_t *p, unsigned slot, const uint8_t *data, uint32_t len)
{
    LOCK(p);
    if (!p->failed) {
        assert(!p->busy[slot] && p->count < UP_SLOTS);
        unsigned i = p->wr;
        p->busy[slot] = true;
        p->tasks[i].slot = slot; p->tasks[i].data = data; p->tasks[i].len = len;
        p->wr = (i + 1) % UP_SLOTS;
        ++p->count;
        SIGNAL(p);
    }
    UNLOCK(p);
}

bool upload_pipe_finish(upload_pipe_t *p)
{
    LOCK(p);
    p->closing = true;
    SIGNAL(p);
    UNLOCK(p);
#ifdef __SWITCH__
    threadWaitForExit(&p->worker);
    threadClose(&p->worker);
#else
    pthread_join(p->worker, NULL);
    pthread_cond_destroy(&p->changed);
    pthread_mutex_destroy(&p->lock);
#endif
    return !p->failed;
}
#endif
