/* SPDX-License-Identifier: ISC */
#ifndef NS2USB_EJECT_GATE_H
#define NS2USB_EJECT_GATE_H
#include <stdatomic.h>
#include <stdbool.h>

/* One responder owns the transaction from its first command through SD
 * cleanup and the final reply. An upload reservation spans two commands. */
typedef struct { atomic_uint state; } MtpEjectGate;
enum { MTP_IDLE, MTP_DISPATCH, MTP_RESERVED, MTP_EJECT };

static inline bool mtp_gate_begin(MtpEjectGate *gate)
{
    if (!gate) return true;
    unsigned s = atomic_load_explicit(&gate->state, memory_order_acquire);
    while (s == MTP_IDLE || s == MTP_RESERVED)
        if (atomic_compare_exchange_weak(&gate->state, &s, MTP_DISPATCH)) return true;
    return false;
}

static inline void mtp_gate_end(MtpEjectGate *gate, bool reserved)
{
    if (gate) atomic_store_explicit(&gate->state, reserved ? MTP_RESERVED : MTP_IDLE, memory_order_release);
}

static inline bool mtp_gate_eject(MtpEjectGate *gate)
{
    unsigned idle = MTP_IDLE;
    return atomic_compare_exchange_strong(&gate->state, &idle, MTP_EJECT);
}

/* Disconnect can clear only a reservation, never an accepted eject. */
static inline void mtp_gate_clear_reservation(MtpEjectGate *gate)
{
    unsigned reserved = MTP_RESERVED;
    if (gate) (void)atomic_compare_exchange_strong(&gate->state, &reserved, MTP_IDLE);
}
#endif
