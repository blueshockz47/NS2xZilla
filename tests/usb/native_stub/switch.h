#ifndef TEST_SWITCH_H
#define TEST_SWITCH_H
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
typedef unsigned Result;
typedef struct { pthread_t id; void (*entry)(void *); void *arg; } Thread;
#define R_SUCCEEDED(x) ((x)==0)
Result threadCreate(Thread *, void (*)(void *), void *, void *, unsigned, int, int);
Result threadStart(Thread *);
void threadWaitForExit(Thread *);
void threadClose(Thread *);
void svcSleepThread(uint64_t);
Result appletSetMediaPlaybackState(bool);
#endif
void tp_set_stop_flag(volatile int *);
void tp_set_serial(const char *);
uint32_t tp_last_result(void);
const char *tp_last_step(void);
