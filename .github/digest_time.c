/* Replaces time() in digest_implot, so that the demos that plot "now" (Config, Time Scale) draw the same frame on every run.
 * Defined in the executable, so the linker picks it over the C library's for the whole program. */
#include <time.h>

time_t time(time_t* out)
{
    const time_t fixed = 1700000000; /* 2023-11-14 22:13:20 UTC */
    if (out != 0)
        *out = fixed;
    return fixed;
}
