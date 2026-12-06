// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef ZILLA_USB_LEASE_H
#define ZILLA_USB_LEASE_H
#include <stdatomic.h>
#include <stdbool.h>
enum { ZILLA_SD_IDLE, ZILLA_SD_LOCAL, ZILLA_SD_USB };
typedef struct { atomic_uint owner; atomic_uint revision; } ZillaSdLease;

static inline bool zilla_sd_acquire(ZillaSdLease *lease,unsigned owner) {
    unsigned idle=ZILLA_SD_IDLE;
    return atomic_compare_exchange_strong_explicit(&lease->owner,&idle,owner,memory_order_acq_rel,memory_order_acquire);
}
static inline void zilla_sd_release(ZillaSdLease *lease,unsigned owner) {
    if (atomic_load_explicit(&lease->owner,memory_order_acquire)!=owner) return;
    if (owner==ZILLA_SD_USB) atomic_fetch_add_explicit(&lease->revision,1,memory_order_relaxed);
    atomic_store_explicit(&lease->owner,ZILLA_SD_IDLE,memory_order_release);
}
#endif
