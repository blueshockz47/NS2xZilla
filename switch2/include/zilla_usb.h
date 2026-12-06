// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef NS2XZILLA_USB_H
#define NS2XZILLA_USB_H
#include <stdint.h>
#include <stdbool.h>
enum { ZUS_STARTING, ZUS_WAITING, ZUS_LINK, ZUS_READY, ZUS_TRANSFER, ZUS_ERROR, ZUS_EJECTING, ZUS_EJECTED, ZUS_OFF };
enum { ZUD_NONE,ZUD_TO_PC,ZUD_TO_SWITCH,ZUD_COPY };
typedef struct {
    int state,direction;
    unsigned max_packet;
    uint64_t done,total,elapsed_ms,eta_seconds;
    double mib_s;
    char name[96];
} ZillaUsbView;
bool zillaUsbStart(void);
void zillaUsbStop(void);
bool zillaUsbRequestEject(void);
bool zillaUsbTryLocal(void);
void zillaUsbEndLocal(void);
unsigned zillaUsbRevision(void);
ZillaUsbView zillaUsbView(void);
#endif
