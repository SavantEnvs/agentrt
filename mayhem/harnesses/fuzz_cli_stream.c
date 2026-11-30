/* airy_cli gateway stream: the HTTP chunked decoder and SSE line parser
 * (src/net/cli_gw_sse.c) feeding the gateway-frame -> event bridge
 * (src/core/cli_ev_bridge.c, cli_ev_frame.c), as cli_sse_next does on a live
 * gateway response. byte0: bit0 = chunked transfer, bits1-7 seed the split sizes.
 * Kept across inputs on purpose: cli_ev's frame sequence counter (only numbers
 * the emitted frames); cli_ev_begin/cli_ev_init reset every other piece of state. */
#include "fuzz_common.h"
#include "cli_sse.h"
#include "cli_ev.h"

static int sink(const void *buf, size_t len, void *ud)
{
    (void)buf; (void)ud;
    return (int)len;
}

static void on_event(const char *ev, size_t n)
{
    char out[256];
    unsigned long v = 0;
    (void)cli_ev_typeof(ev, n, out, sizeof out);
    (void)cli_ev_str(ev, n, "text", out, sizeof out);
    (void)cli_ev_obj(ev, n, "data", out, sizeof out);
    (void)cli_ev_num(ev, n, "seq", &v);
    (void)cli_ev_status(ev, n);
    (void)cli_ev_bridge(ev, n);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 1)
        return -1;
    int chunked = data[0] & 1;
    unsigned step = ((data[0] >> 1) & 0x3f) + 1;
    const char *in = (const char *)data + 1;
    size_t n = size - 1;

    cli_ev_io_set(sink, NULL);
    cli_ev_init();
    cli_ev_begin();

    static char ev[CLI_SSE_EVMAX];
    cli_dc_t dc;
    cli_dc_init(&dc, chunked);
    size_t off = 0;
    int ok = 1;
    while (off < n && ok) {
        size_t k = n - off < step ? n - off : step;
        if (cli_dc_feed(&dc, in + off, k) != 0)
            ok = 0;
        off += k;
        size_t len = 0;
        const char *p;
        while ((p = cli_dc_plain(&dc, &len)) != NULL && len > 0) {
            const char *nl = memchr(p, '\n', len);
            if (!nl)
                break;
            size_t l = (size_t)(nl - p);
            /* same line handling as sse_take() in cli_gw_sse.c */
            int r = cli_sse_line(p, l, ev, sizeof ev);
            cli_dc_take(&dc, l + 1);
            if (r < 0) {
                ok = 0;
                break;
            }
            if (r == 1)
                on_event(ev, strlen(ev));
        }
    }
    cli_dc_free(&dc);
    cli_ev_fini();
    return 0;
}
