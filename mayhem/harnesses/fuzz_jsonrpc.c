/* commons IPC: JSON-RPC request validation used by every daemon endpoint,
 * plus the hall event-name / header parsers. */
#include "fuzz_common.h"
#include <cjson/cJSON.h>
#include "jsonrpc_helpers.h"
#include "hall_event.h"
#include "airy_memory.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char *s = fz_strdup(data, size);
    if (!s)
        return 0;
    cJSON *req = cJSON_Parse(s);
    if (req) {
        (void)jsonrpc_validate_request(req);
        (void)jsonrpc_check_strict(req);
        char *method = NULL;
        cJSON *params = NULL;
        int id = 0;
        if (jsonrpc_parse_request_ptr(req, &method, &params, &id) == 0) {
            if (method)
                AIRY_FREE(method);
            cJSON_Delete(params);
        }
        cJSON_Delete(req);
    }
    hall_evt_parts_t parts;
    (void)hall_evt_parse(s, &parts);
    (void)hall_evt_gseq_of(s);
    free(s);
    return 0;
}
