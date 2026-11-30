/* daemons providers: remote LLM chat-completion response -> llm_response_t, text-embedded
 * tool-call extraction, and the tools / tool_calls walkers. */
#include "fuzz_common.h"
#include "airy_prov/provider_envelope.h"
#include "airy_prov/provider_texttool.h"
#include "llm_service_types.h"

static void on_tool(void *ud, const char *n, const char *d, const cJSON *p)
{
    (void)ud; (void)n; (void)d; (void)p;
}
static void on_call(void *ud, const char *id, const char *n, const char *a)
{
    (void)ud; (void)id; (void)n; (void)a;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char *s = fz_strdup(data, size);
    if (!s)
        return 0;
    llm_response_t *resp = NULL;
    if (prov_parse_chat(s, &resp) == 0 && resp)
        (void)prov_text_tool(resp);
    if (resp)
        llm_response_free(resp);
    prov_tools_each(s, on_tool, NULL);
    prov_tool_each(s, on_call, NULL);
    free(s);
    return 0;
}
