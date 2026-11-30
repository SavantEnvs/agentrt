/* Shared helpers for the agentrt fuzz harnesses. */
#ifndef AGENTRT_FUZZ_COMMON_H
#define AGENTRT_FUZZ_COMMON_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* The parsers below take C strings: hand them a NUL-terminated copy. */
static char *fz_strdup(const uint8_t *data, size_t size)
{
    char *s = (char *)malloc(size + 1);
    if (!s)
        return NULL;
    memcpy(s, data, size);
    s[size] = '\0';
    return s;
}
#endif
