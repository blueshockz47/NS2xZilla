// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef NS2XZILLA_USB_DISPLAY_H
#define NS2XZILLA_USB_DISPLAY_H
#include "zilla_usb.h"
#include <stdio.h>
typedef struct {int percent;const char *state;char left[80],right[80];} ZillaUsbProgress;
static inline const char *zilla_usb_ftp_warning(bool ftp_owns_sd){
    return ftp_owns_sd?"Turn off FTP to use USBDirect":NULL;
}
static inline bool zilla_usb_header_visible(int state){return state==ZUS_READY||state==ZUS_TRANSFER||state==ZUS_EJECTED;}
static inline const char *zilla_usb_label(int state){
    switch(state){
        case ZUS_OFF: return "Bottom USB Off";
        case ZUS_STARTING: return "Bottom USB Starting";
        case ZUS_LINK: return "Bottom USB Connecting";
        case ZUS_READY: case ZUS_TRANSFER: return "Bottom USB Connected";
        case ZUS_EJECTING: return "Bottom USB Ejecting";
        case ZUS_EJECTED: return "Safe to unplug USB";
        case ZUS_ERROR: return "Bottom USB Unavailable";
        default: return "Bottom USB Disconnected";
    }
}
static inline ZillaUsbProgress zilla_usb_progress(ZillaUsbView v){
    ZillaUsbProgress p={.percent=-1,.state=v.done?"Transferring":"Preparing transfer"};
    const double m=1048576.0;
    if(v.total!=UINT64_MAX&&v.total>0){
        p.percent=v.done>=v.total?100:(int)((double)v.done*100.0/(double)v.total);
        if(v.total>=(1ull<<30))
            snprintf(p.left,sizeof(p.left),"%.2f / %.2f GiB  •  %d%%",(double)v.done/(m*1024),(double)v.total/(m*1024),p.percent);
        else snprintf(p.left,sizeof(p.left),"%.1f / %.1f MiB  •  %d%%",(double)v.done/m,(double)v.total/m,p.percent);
        if(p.percent==100)p.state="Finishing transfer";
    }else if(v.done) snprintf(p.left,sizeof(p.left),"%.1f MiB transferred",(double)v.done/m);
    else snprintf(p.left,sizeof(p.left),"Waiting for data");
    if(v.mib_s>0){
        if(p.percent==100) snprintf(p.right,sizeof(p.right),"%.1f MiB/s  •  Finishing…",v.mib_s);
        else if(v.eta_seconds!=UINT64_MAX){
            if(v.eta_seconds>=3600)snprintf(p.right,sizeof(p.right),"%.1f MiB/s  •  ETA %lluh %02llum",v.mib_s,
                (unsigned long long)(v.eta_seconds/3600),(unsigned long long)((v.eta_seconds/60)%60));
            else snprintf(p.right,sizeof(p.right),"%.1f MiB/s  •  ETA %llu:%02llu",v.mib_s,
                (unsigned long long)(v.eta_seconds/60),(unsigned long long)(v.eta_seconds%60));
        }else snprintf(p.right,sizeof(p.right),"%.1f MiB/s  •  ETA unknown",v.mib_s);
    }else snprintf(p.right,sizeof(p.right),"Measuring speed…");
    return p;
}
#endif
