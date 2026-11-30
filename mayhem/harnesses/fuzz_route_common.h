/* Input format for the protocol-router harnesses: one request per line,
 * "<method>\t<params_json>", all routed through ONE fresh context so that
 * a register/create request can be followed by requests that use it. */
#ifndef AGENTRT_FUZZ_ROUTE_COMMON_H
#define AGENTRT_FUZZ_ROUTE_COMMON_H
#include "fuzz_common.h"

typedef int (*fz_route_fn)(void *ctx, const char *method, const char *params, char **resp);
typedef void (*fz_free_fn)(char *resp);

static void fz_route_lines(char *s, void *ctx, fz_route_fn route, fz_free_fn rfree)
{
    int n = 0;
    char *line = s;
    while (line && n++ < 64) {
        char *next = strchr(line, '\n');
        if (next)
            *next++ = '\0';
        char *params = strchr(line, '\t');
        if (params)
            *params++ = '\0';
        char *resp = NULL;
        (void)route(ctx, line, params ? params : "{}", &resp);
        if (resp)
            rfree(resp);
        line = next;
    }
}
#endif
