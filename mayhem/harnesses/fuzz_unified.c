/* protocols unified message: wire-format detection, unified_decode and the JSON re-encode. */
#include "fuzz_common.h"
#include "unified_protocol.h"
#include "protocol_detect.h"
#include "airy_memory.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 1)
        return -1;
    protocol_type_t def = (protocol_type_t)(data[0] % 4); /* JSON-RPC, MCP, A2A, LLM */
    char *s = fz_strdup(data + 1, size - 1);
    if (!s)
        return 0;
    (void)proto_detect_body(s, size - 1);
    unified_message_t m;
    memset(&m, 0, sizeof m);
    if (unified_decode(s, size - 1, &m, def) == 0) {
        void *out = NULL;
        size_t outlen = 0;
        if (umsg_to_json(&m, &out, &outlen) == 0 && out)
            AIRY_FREE(out);
        unified_message_destroy(&m);
    }
    free(s);
    return 0;
}
