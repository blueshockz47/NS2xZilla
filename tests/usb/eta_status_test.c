#include <assert.h>
#include "status.h"
int main(void) {
    app_status_t s = {.start_ms=1000, .done=1ULL<<30, .total=8ULL<<30};
    assert(status_eta_seconds(&s, 2000) == UINT64_MAX);
    assert(status_eta_seconds(&s, 3000) == 14);
    s.done=s.total;
    assert(status_eta_seconds(&s, 3100) == 0);
    s.total=UINT64_MAX;
    assert(status_eta_seconds(&s, 4100) == UINT64_MAX);
    status_init();
    status_xfer_begin(DIR_TO_SWITCH, "fixture", UINT64_MAX);
    status_xfer_set_total(8ULL<<30);
    status_snapshot(&s);
    assert(s.total==(8ULL<<30));
}
