/* Frames second by second: counted only while the collector runs, a second
 * without frames is a 0, and a long wait shows as the worst frame. */
#include "../source/performance.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
static void sleep_ms(long ms)
{
    struct timespec t = { ms / 1000, (ms % 1000) * 1000000 };
    nanosleep(&t, NULL);
}
int main(void)
{
    char out[4096];
    unsigned i;
    wine_nx_perf_frame(); /* not running: nothing kept */
    wine_nx_perf_start(NX_PERF_CONTINUOUS);
    assert(!wine_nx_perf_read(out, sizeof(out)));
    assert(!strstr(out, "[PERF-FPS]")); /* no second has ended */
    for (i = 0; i < 5; i++) { wine_nx_perf_frame(); sleep_ms(20); }
    sleep_ms(2200); /* the rest of the first second, then a whole one without frames */
    wine_nx_perf_frame();
    assert(!wine_nx_perf_read(out, sizeof(out)));
    printf("%s", out);
    assert(strstr(out, "[PERF-FPS] v=1 second=2 seconds=2 frames=5 fps=5,0 worst_ms="));
    assert(strstr(out, "ge33ms=0 ge50ms=0 ge100ms=0"));
    sleep_ms(1050);
    wine_nx_perf_frame(); /* the wait of over two seconds lands in the third second */
    assert(!wine_nx_perf_read(out, sizeof(out)));
    printf("%s", out);
    assert(strstr(out, "seconds=3 frames=6 fps=5,0,1 worst_ms="));
    assert(strstr(out, "ge33ms=1 ge50ms=1 ge100ms=1"));
    wine_nx_perf_start(NX_PERF_CONTINUOUS); /* a new run starts empty */
    assert(!wine_nx_perf_read(out, sizeof(out)));
    assert(!strstr(out, "[PERF-FPS]"));
    puts("performance fps: ok");
    return 0;
}
