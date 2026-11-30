/* protocols A2A v0.3 adapter: agent cards, tasks, messages via a2a_v03_route_request. */
#include "fuzz_route_common.h"
#include "a2a_v03_adapter.h"
#include "airy_memory.h"

static int route(void *ctx, const char *m, const char *p, char **r)
{
    return a2a_v03_route_request((a2a_v03_context_t *)ctx, m, p, r);
}
static void rfree(char *r) { AIRY_FREE(r); }

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char *s = fz_strdup(data, size);
    if (!s)
        return 0;
    a2a_v03_config_t cfg = a2a_v03_config_default();
    a2a_v03_context_t *ctx = a2a_v03_context_create(&cfg);
    if (ctx) {
        fz_route_lines(s, ctx, route, rfree);
        a2a_v03_context_destroy(ctx);
    }
    free(s);
    return 0;
}
