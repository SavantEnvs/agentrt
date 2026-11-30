/* airy_time_ns()/airy_time_ms() are declared in commons/platform/include/platform_misc.h and
 * defined in the PRIVATE atoms submodule (corekern clock), which cannot be checked out.
 * Both are monotonic, as the declarations document. */
#include <stdint.h>
#include <time.h>

uint64_t airy_time_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

uint64_t airy_time_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}
