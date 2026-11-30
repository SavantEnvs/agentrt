/* airy_cli gateway client over a real socket: the HTTP response reader (status line, headers,
 * Content-Length / chunked body) in src/cmd/cli_gw.c, the JSON-RPC result / error handling in
 * src/net/cli_gw_rpc.c, and the SSE stream open + event reader in src/net/cli_gw_sse.c.
 * A loopback server thread (the pattern upstream's tests/test_cli_gw.c uses) answers every
 * connection with the fuzz input as the raw HTTP response, then closes the connection.
 * byte0 selects the client entry point; the rest is the response. The server reads the
 * client's whole request before answering, so each answer depends only on the input. */
#include "fuzz_common.h"
#include "cli_gw.h"
#include "cli_sse.h"
#include "airy_memory.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static const uint8_t *g_resp;
static size_t g_resp_len;
static int g_srv = -1;

/* Read the request: headers up to CRLFCRLF, then Content-Length bytes of body. */
static void read_request(int fd)
{
    char buf[65536];
    size_t len = 0;
    long body = -1;
    for (;;) {
        ssize_t n = recv(fd, buf + len, sizeof buf - 1 - len, 0);
        if (n <= 0)
            return;
        len += (size_t)n;
        buf[len] = '\0';
        char *end = strstr(buf, "\r\n\r\n");
        if (end) {
            if (body < 0) {
                char *cl = strcasestr(buf, "\r\nContent-Length:");
                body = cl ? strtol(cl + 17, NULL, 10) : 0;
            }
            if ((long)(len - (size_t)(end + 4 - buf)) >= body)
                return;
        }
        if (len >= sizeof buf - 1)
            return;
    }
}

static void *server(void *arg)
{
    (void)arg;
    for (;;) {
        int fd = accept(g_srv, NULL, NULL);
        if (fd < 0)
            continue;
        read_request(fd);
        pthread_mutex_lock(&g_mu);
        size_t off = 0;
        while (g_resp && off < g_resp_len) {
            ssize_t n = send(fd, g_resp + off, g_resp_len - off, MSG_NOSIGNAL);
            if (n <= 0)
                break;
            off += (size_t)n;
        }
        pthread_mutex_unlock(&g_mu);
        shutdown(fd, SHUT_WR);
        close(fd);
    }
    return NULL;
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc; (void)argv;
    signal(SIGPIPE, SIG_IGN);
    const char *tmp = getenv("TMPDIR");
    char dir[512];
    snprintf(dir, sizeof dir, "%s/agentrt-gw-XXXXXX", tmp && *tmp ? tmp : "/tmp");
    if (!mkdtemp(dir))
        abort();
    setenv("AIRY_HOME", dir, 1);

    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t alen = sizeof a;
    g_srv = socket(AF_INET, SOCK_STREAM, 0);
    if (g_srv < 0 || bind(g_srv, (struct sockaddr *)&a, sizeof a) != 0 ||
        getsockname(g_srv, (struct sockaddr *)&a, &alen) != 0 || listen(g_srv, 16) != 0)
        abort();
    char url[64];
    snprintf(url, sizeof url, "http://127.0.0.1:%u", (unsigned)ntohs(a.sin_port));
    setenv("AIRY_GATEWAY_URL", url, 1);
    pthread_t t;
    if (pthread_create(&t, NULL, server, NULL) != 0)
        abort();
    pthread_detach(t);
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 1)
        return -1;
    pthread_mutex_lock(&g_mu);
    g_resp = data + 1;
    g_resp_len = size - 1;
    pthread_mutex_unlock(&g_mu);

    switch (data[0] % 3) {
    case 0: {
        char *out = NULL;
        (void)cli_gw_call("agent.status", "{\"verbose\":true}", 2000, &out);
        if (out)
            AIRY_FREE(out);
        (void)cli_gw_err_take();
        break;
    }
    case 1: {
        unsigned long long epoch = 0;
        (void)cli_gw_probe(2000, &epoch);
        (void)cli_gw_health(2000);
        break;
    }
    default: {
        cli_sse_t *s = cli_sse_open("/v1/agent/run_stream", "{\"goal\":\"x\"}", 2000);
        if (s) {
            static char ev[CLI_SSE_EVMAX];
            for (int i = 0; i < 1024; i++)
                if (cli_sse_next(s, ev, sizeof ev, 50) < 0)
                    break;
            cli_sse_close(s);
        }
        break;
    }
    }

    pthread_mutex_lock(&g_mu);
    g_resp = NULL;
    g_resp_len = 0;
    pthread_mutex_unlock(&g_mu);
    return 0;
}
