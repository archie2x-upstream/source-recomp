// Chemin rapide du code généré : invariants dont dépendent RT_FAST_MEMORY et
// les appels directs (tools/lift.py).
#include "checks.h"
#include "host.h"
#include <sys/mman.h>

RT_CHECK(fastpath_guard_after_4g) {
    uintptr_t probe = (uintptr_t)(M + (UINT64_C(1) << 32)), end;
    int protection;
    assert(!rt_host_region((void *)probe, &end, &protection));
    assert(probe + 16 <= end && protection == PROT_NONE);
}
