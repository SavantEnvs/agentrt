/* protocols MCP v1 adapter (tools/resources/prompts/initialize) via mcp_v1_route_request,
 * plus the MCP client's tool-result text extraction on the same bytes. */
#include "fuzz_route_common.h"
#include "mcp_v1_adapter.h"
#include "mcp_client.h"
#include "airy_memory.h"

static int route(void *ctx, const char *m, const char *p, char **r)
{
    return mcp_v1_route_request((mcp_v1_context_t *)ctx, m, p, r);
}
static void rfree(char *r) { AIRY_FREE(r); }

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char *s = fz_strdup(data, size);
    if (!s)
        return 0;
    char *text = NULL;
    if (mcp_client_extract_text(s, &text) == 0 && text)
        AIRY_FREE(text);
    mcp_v1_config_t cfg = mcp_v1_config_default();
    mcp_v1_context_t *ctx = mcp_v1_context_create(&cfg);
    if (ctx) {
        fz_route_lines(s, ctx, route, rfree);
        mcp_v1_context_destroy(ctx);
    }
    free(s);
    return 0;
}
