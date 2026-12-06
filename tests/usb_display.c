// SPDX-License-Identifier: GPL-3.0-or-later
#include "zilla_usb_display.h"
#include "zilla_usb_lease.h"
#include "../switch2/third_party/usbdirect/eject_gate.h"
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
static ZillaSdLease lease;
static atomic_int counter;
static void *contend(void *arg){
    unsigned owner=*(unsigned*)arg;
    for(int i=0;i<20000;i++){
        while(!zilla_sd_acquire(&lease,owner)){}
        assert(atomic_fetch_add(&counter,1)==0);
        assert(atomic_fetch_sub(&counter,1)==1);
        zilla_sd_release(&lease,owner);
    }
    return NULL;
}
int main(void){
    assert(!zilla_usb_ftp_warning(false));
    assert(!strcmp(zilla_usb_ftp_warning(true),"Turn off FTP to use USBDirect"));
    assert(!zilla_usb_ftp_warning(false));
    for(int state=ZUS_STARTING;state<=ZUS_OFF;state++)
        assert(zilla_usb_header_visible(state)==(state==ZUS_READY||state==ZUS_TRANSFER||state==ZUS_EJECTED));
    MtpEjectGate gate={0};
    assert(mtp_gate_begin(&gate));
    assert(!mtp_gate_eject(&gate));
    mtp_gate_end(&gate,true);
    assert(!mtp_gate_eject(&gate));
    mtp_gate_clear_reservation(&gate);
    assert(mtp_gate_eject(&gate));
    mtp_gate_clear_reservation(&gate);
    assert(!mtp_gate_begin(&gate));
    assert(!strcmp(zilla_usb_label(ZUS_EJECTING),"Bottom USB Ejecting"));
    assert(!strcmp(zilla_usb_label(ZUS_EJECTED),"Safe to unplug USB"));
    assert(!strcmp(zilla_usb_label(ZUS_WAITING),"Bottom USB Disconnected"));
    assert(!strcmp(zilla_usb_label(ZUS_LINK),"Bottom USB Connecting"));
    assert(!strcmp(zilla_usb_label(ZUS_READY),"Bottom USB Connected"));
    ZillaUsbView v={.total=UINT64_MAX,.eta_seconds=UINT64_MAX};
    ZillaUsbProgress p=zilla_usb_progress(v);
    assert(p.percent==-1&&!strstr(p.right,"ETA"));
    v.total=8ull<<30;v.done=3ull<<30;v.mib_s=107.2;v.eta_seconds=40;
    p=zilla_usb_progress(v);
    assert(p.percent==37&&strstr(p.right,"107.2 MiB/s")&&strstr(p.right,"0:40"));
    v.done=v.total;p=zilla_usb_progress(v);
    assert(p.percent==100&&strstr(p.right,"Finishing")&&!strstr(p.right,"ETA"));
    unsigned a=ZILLA_SD_LOCAL,b=ZILLA_SD_USB;
    pthread_t t1,t2;
    assert(!pthread_create(&t1,NULL,contend,&a)&&!pthread_create(&t2,NULL,contend,&b));
    assert(!pthread_join(t1,NULL)&&!pthread_join(t2,NULL));
    assert(atomic_load(&lease.owner)==ZILLA_SD_IDLE&&atomic_load(&lease.revision)==20000);
    puts("USB state, unknown ETA, completion, and 40,000 exclusive SD handoffs PASS");
}
