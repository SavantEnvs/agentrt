/* airy_cli `--events` mode stdin: the NDJSON input frames (hello / input / control_response /
 * query) that cli_ev_in.c reads from fd 0, through the hand-rolled JSON scanners in cli_ev_frame.c
 * and the event ring in cli_ev.c. The input is served on fd 0 from a regular file, exactly as when
 * the CLI's stdin is redirected from a file: the reader sees the bytes, then EOF.
 *
 * cli_ev_in.c keeps its reader state in a file-static struct (g_in) with no reset API, so this
 * harness compiles that file into itself and clears g_in (freeing its buffers) before every input;
 * nothing else is changed. `query` / `control_response` frames call the gateway client:
 * AIRY_GATEWAY_URL points at a closed local port and AIRY_HOME at an empty scratch dir, so those
 * calls fail fast the same way on every input. Kept across inputs on purpose: cli_ev's frame
 * sequence counter, which only numbers emitted frames. */
#include "../../tools/airy_cli/src/core/cli_ev_in.c"

#include <stdint.h>
#include <stdlib.h>

static int g_fd = -1;
static char g_prompt[IN_PR_MAX + 1];
static char g_opts[65536];

static int sink(const void *buf, size_t len, void *ud)
{
    (void)buf; (void)ud;
    return (int)len;
}

static void in_reset(void)
{
    if (g_in.buf)
        AIRY_FREE(g_in.buf);
    if (g_in.pr)
        AIRY_FREE(g_in.pr);
    if (g_in.opts)
        AIRY_FREE(g_in.opts);
    memset(&g_in, 0, sizeof g_in);
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc; (void)argv;
    const char *tmp = getenv("TMPDIR");
    char dir[512], path[600];
    snprintf(dir, sizeof dir, "%s/agentrt-ev-XXXXXX", tmp && *tmp ? tmp : "/tmp");
    if (!mkdtemp(dir))
        abort();
    setenv("AIRY_HOME", dir, 1);
    setenv("AIRY_GATEWAY_URL", "http://127.0.0.1:1", 1);
    snprintf(path, sizeof path, "%s/stdin", dir);
    g_fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (g_fd < 0)
        abort();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (ftruncate(g_fd, 0) != 0 || pwrite(g_fd, data, size, 0) != (ssize_t)size)
        abort();
    if (dup2(g_fd, 0) < 0 || lseek(0, 0, SEEK_SET) != 0)
        abort();

    in_reset();
    cli_ev_io_set(sink, NULL);
    cli_ev_init();
    cli_ev_begin();
    int guard = 0;
    while (cli_ev_in_prompt(g_prompt, sizeof g_prompt) == 1 && guard++ < 4096)
        (void)cli_ev_in_opts(g_opts, sizeof g_opts);
    (void)cli_ev_in_poll();
    (void)cli_ev_in_cancel();
    cli_ev_fini();
    in_reset();
    return 0;
}
