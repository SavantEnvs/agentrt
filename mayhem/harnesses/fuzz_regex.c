/* commons airy_regex: compiler + matcher for patterns from config/policy rules.
 * Input: byte0 = cflags/eflags selector, then "pattern\0subject". */
#include "fuzz_common.h"
#include "airy_regex.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 1)
        return -1;
    int cflags = data[0] & 0x0f;
    int eflags = (data[0] >> 4) & 0x03;
    char *s = fz_strdup(data + 1, size - 1);
    if (!s)
        return 0;
    const char *pat = s;
    const char *subj = s + strlen(s);
    if ((size_t)(subj - s) < size - 1)
        subj++; /* skip the separating NUL */
    airy_regex_t re;
    memset(&re, 0, sizeof re);
    if (airy_re_regcomp(&re, pat, cflags) == 0) {
        airy_regmatch_t m[8];
        (void)airy_re_regexec(&re, subj, 8, m, eflags);
        (void)airy_re_regexec(&re, subj, 0, NULL, eflags);
        airy_re_regfree(&re);
    }
    free(s);
    return 0;
}
