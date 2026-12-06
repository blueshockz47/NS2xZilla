/*
 * Host test driver: serves MTP for `root` over stdin and stdout.
 *   host_mtp <root-dir>
 * SPDX-License-Identifier: ISC
 */
#include "../../switch2/third_party/usbdirect/mtp.h"
#include "../../switch2/third_party/usbdirect/status.h"
#include "../../switch2/third_party/usbdirect/transport.h"

#include "zilla_usb_lease.h"
#include <stdlib.h>
#include <signal.h>
#include <errno.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
static ZillaSdLease sd;
static MtpEjectGate eject_gate;
volatile int host_stop;
static void ask_eject(int sig){
    (void)sig;
    int saved=errno;
    if(mtp_gate_eject(&eject_gate)){
        __atomic_store_n(&host_stop,1,__ATOMIC_RELEASE);
        (void)write(STDERR_FILENO,"EJECT: accepted\n",16);
    }else{
        (void)write(STDERR_FILENO,"EJECT: busy\n",12);
    }
    errno=saved;
}
static const char *busy_file;
static bool claim(void){
    if(busy_file&&access(busy_file,F_OK)==0)return false;
    bool ok=zilla_sd_acquire(&sd,ZILLA_SD_USB);
    if(ok)fprintf(stderr,"LEASE: claim\n");
    return ok;
}
static void release(void){
    zilla_sd_release(&sd,ZILLA_SD_USB);
    fprintf(stderr,"LEASE: release\n");
}
int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: %s root\n", argv[0]); return 2; }

    const bool test_eject = getenv("ZILLA_USB_TEST_EJECT") != NULL;
    if (test_eject) {
        struct sigaction action={.sa_handler=ask_eject};
        sigemptyset(&action.sa_mask);
        if(sigaction(SIGUSR1,&action,NULL)!=0)return 2;
    }
    mtp_config_t cfg = {
        .root_path = argv[1], .storage_desc = "SD Card", .manufacturer = "Nintendo",
        .model = "Switch 2", .friendly_name = "Nintendo Switch 2", .version = "test",
        .serial = "TEST0001", .stop = &host_stop, .eject_gate=test_eject?&eject_gate:NULL,
    };
    busy_file=getenv("ZILLA_USB_BUSY");
    if(busy_file||test_eject){cfg.acquire_storage=claim;cfg.release_storage=release;}
    status_init();
    tp_init();
    if (!mtp_init(&cfg)) { fprintf(stderr, "mtp_init failed\n"); return 1; }
    mtp_run();

    /* Dump the UI log so the test can check status reporting too. */
    app_status_t st;
    status_snapshot(&st);
    uint32_t first = st.log_head > STATUS_LOG_LINES ? st.log_head - STATUS_LOG_LINES : 0;
    for (uint32_t i = first; i < st.log_head; i++) fprintf(stderr, "LOG: %s\n", st.log[i % STATUS_LOG_LINES]);
    fprintf(stderr, "TOTALS: to_pc=%llu/%u to_switch=%llu/%u\n",
            (unsigned long long)st.bytes_to_pc, st.files_to_pc,
            (unsigned long long)st.bytes_to_switch, st.files_to_switch);
    mtp_exit();
    tp_exit();
    if(test_eject)fprintf(stderr,"EJECT: shutdown complete\n");
    return 0;
}
