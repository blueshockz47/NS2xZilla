// Tests the real USB/UI worker lifecycle with fake USB and Switch thread APIs.
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <time.h>
#include <switch.h>
#include "zilla_usb.h"
#include "../../switch2/third_party/usbdirect/mtp.h"
#include "../../switch2/third_party/usbdirect/transport.h"
#include "../../switch2/third_party/usbdirect/status.h"

static mtp_config_t config;
static atomic_uint attaches,detaches;
static atomic_bool busy,playback,fault;
static void *entry(void *arg){Thread *t=arg;t->entry(t->arg);return NULL;}
Result threadCreate(Thread *t,void (*fn)(void*),void *arg,void *stack,unsigned size,int prio,int core){
    (void)stack;(void)size;(void)prio;(void)core;t->entry=fn;t->arg=arg;return 0;
}
Result threadStart(Thread *t){return pthread_create(&t->id,NULL,entry,t);}
void threadWaitForExit(Thread *t){assert(!pthread_join(t->id,NULL));}
void threadClose(Thread *t){(void)t;}
void svcSleepThread(uint64_t ns){struct timespec t={ns/1000000000,ns%1000000000};nanosleep(&t,NULL);}
Result appletSetMediaPlaybackState(bool on){atomic_store(&playback,on);return 0;}
int tp_init(void){if(atomic_exchange(&fault,false))return TP_ERROR;atomic_fetch_add(&attaches,1);return TP_OK;}
void tp_exit(void){atomic_fetch_add(&detaches,1);}
void tp_set_serial(const char *s){assert(s&&*s);}
void tp_set_stop_flag(volatile int *p){assert(p);}
const char *tp_last_step(void){return "simulated USB setup";}
uint32_t tp_last_result(void){return 1;}
bool mtp_init(const mtp_config_t *c){config=*c;return true;}
void mtp_exit(void){}
void mtp_run(void){
    if(config.acquire_storage()){
        status_set_state(ST_SESSION);
        while(!__atomic_load_n(config.stop,__ATOMIC_ACQUIRE)){
            if(atomic_load(&busy)&&mtp_gate_begin(config.eject_gate)){
                status_set_state(ST_TRANSFER);
                while(atomic_load(&busy))svcSleepThread(1000000);
                status_set_state(ST_SESSION);
                mtp_gate_end(config.eject_gate,false);
            }
            svcSleepThread(1000000);
        }
        config.release_storage();
    }
}

static void wait_state(int state){
    for(int n=0;n<2000;n++){
        if(zillaUsbView().state==state)return;
        svcSleepThread(1000000);
    }
    assert(!"timed out waiting for expected USB mode");
}
int main(void){
    assert(zillaUsbView().state==ZUS_OFF);
    assert(!atomic_load(&attaches)&&!zillaUsbRequestEject());
    for(unsigned n=1;n<=3;n++){
        assert(zillaUsbStart());wait_state(ZUS_READY);
        assert(!zillaUsbTryLocal()&&!zillaUsbStart()&&atomic_load(&playback));
        atomic_store(&busy,true);wait_state(ZUS_TRANSFER);
        assert(!zillaUsbRequestEject());
        atomic_store(&busy,false);wait_state(ZUS_READY);
        // UI status can publish before the final dispatch is retired.
        for(int tries=0;!zillaUsbRequestEject();tries++){
            assert(tries<100);svcSleepThread(1000000);
        }
        wait_state(ZUS_EJECTED);
        assert(atomic_load(&attaches)==n&&atomic_load(&detaches)==n);
        assert(!atomic_load(&playback)&&zillaUsbTryLocal());zillaUsbEndLocal();
    }
    atomic_store(&fault,true);
    assert(zillaUsbStart());wait_state(ZUS_ERROR);
    for(int tries=0;!zillaUsbStart();tries++){
        assert(tries<100);svcSleepThread(1000000);
    }
    wait_state(ZUS_READY);
    zillaUsbStop();
    assert(zillaUsbView().state==ZUS_OFF&&atomic_load(&detaches)==4);
    puts("USBDirect defaults off; three busy/eject/in-app reconnect cycles, setup failure retry, and SD/power cleanup PASS");
}
