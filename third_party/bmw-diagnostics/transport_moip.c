#include "transport_moip.h"
#include "cicfw/diag.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

static CicFwMoip g_moip;
static int g_open;
static unsigned g_route;            /* tester that reached an ECU, 0 = not found yet */
static int g_reopen;                /* reopen attempts failed in a row */
static char g_status[400];

static int open_route(void)
{
    /* Found once per HmiMain run, then reused. */
    int rc = cicfw_moip_open_auto(&g_moip, 0, &g_route, 8000u, g_status, sizeof g_status);
    g_open = !rc;
    return rc;
}

static int t_open(void *ctx, int allow_clear)
{
    int rc;
    (void)ctx; (void)allow_clear;   /* CFW always allows clear-all; app.c gates it */
    if (g_open) { cicfw_moip_close(&g_moip); g_open = 0; }
    g_reopen = 0;
    rc = open_route();
    return rc == -1 ? open_route() : rc;       /* a broken connection is worth a second try */
}

static const char *t_status(void *ctx) { (void)ctx; return g_status; }

/* Reads can be repeated. Anything that changes the car is sent once, and never on a
 * session opened after the caller's own checks. */
static int is_read(const unsigned char *req)
{
    return req[0] == 0x1a || req[0] == 0x21 || req[0] == 0x22 || req[0] == 0x17 || req[0] == 0x18 || req[0] == 0x19;
}

/* Like cicfw_diag_query but a timeout keeps the session open: a scan probes many
 * absent addresses and a reopen costs about 2 s each. *lost: the session ended. */
static int exchange(unsigned target, const unsigned char *req, unsigned n,
                    unsigned char *resp, unsigned *rn, unsigned *nrc, unsigned timeout_ms, int *lost)
{
    static CicFwDiagFrame f;                   /* one worker, keep off the SH4 stack */
    cicfw_u32 deadline;
    unsigned guard;
    *lost = 0;
    if (cicfw_moip_send(&g_moip, target, g_moip.tester, req, n, cicfw_clock_ms() + 1000u)) goto fail;
    deadline = cicfw_clock_ms() + timeout_ms;
    for (guard = 0; guard < 256u; guard++) {
        int r = cicfw_moip_receive(&g_moip, &f, deadline);
        if (r == 0) return 2;
        if (r < 0 && g_moip.most_error) {      /* this unit only: keep the session */
            snprintf(g_status, sizeof g_status, "ecu=%02X service=%02X MOST error %02X/%02X",
                     target, req[0], g_moip.most_error, g_moip.most_info);
            return -1;
        }
        if (r < 0) goto fail;
        if (f.source != target || f.target != g_moip.tester || !f.size) continue;
        if (f.size == 3 && f.bytes[0] == 0x7f && f.bytes[1] == req[0]) {
            if (f.bytes[2] == 0x78) { deadline = cicfw_clock_ms() + 5000u; continue; }
            *nrc = f.bytes[2];
            *rn = f.size; memcpy(resp, f.bytes, f.size);
            return 1;
        }
        if (f.bytes[0] == (unsigned char)(req[0] + 0x40)) {
            *rn = f.size > 512u ? 512u : f.size;
            memcpy(resp, f.bytes, *rn);
            return 0;
        }
    }
    return 2;
fail:
    snprintf(g_status, sizeof g_status, "ecu=%02X service=%02X connection lost net=%d errno=%d",
             target, req[0], g_moip.network, errno);
    cicfw_moip_close(&g_moip);
    g_open = 0;
    *lost = 1;
    return -1;
}

static int t_query(void *ctx, unsigned target, const unsigned char *req, unsigned n,
                   unsigned char *resp, unsigned *rn, unsigned *nrc, unsigned timeout_ms)
{
    int attempt, lost, r = -1;
    (void)ctx;
    *nrc = 0;
    g_status[0] = 0;
    if (!is_read(req)) return g_open ? exchange(target, req, n, resp, rn, nrc, timeout_ms, &lost) : -1;
    for (attempt = 0; attempt < 2; attempt++) {
        if (!g_open) {
            /* A service that is really gone must not stall every remaining address. */
            if (g_reopen >= 3 || open_route()) { g_reopen++; return -1; }
        }
        r = exchange(target, req, n, resp, rn, nrc, timeout_ms, &lost);
        if (!lost) { g_reopen = 0; return r; }
    }
    return r;
}

static void t_close(void *ctx)
{
    (void)ctx;
    if (g_open) cicfw_moip_close(&g_moip);
    g_open = 0;
}

static int discover(void *ctx, char proto, unsigned char seen[256])
{
    static CicFwDiagFrame frames[128]; /* single worker, keep off SH4 stack */
    int i, count;
    unsigned diag;
    unsigned long index;
    char var[5];
    (void)ctx;
    if (!g_open) return -1;
    count = proto == 'K'
        ? cicfw_diag_collect(&g_moip, 0xef, BD_REQ_KWP_IDENT, 2, frames, 128, 800, 400)
        : cicfw_diag_collect(&g_moip, 0xdf, BD_REQ_UDS_IDENT, 3, frames, 128, 800, 400);
    if (count < 0 || count == 128) return -1;
    for (i = 0; i < count; ++i) {
        CicFwDiagFrame *f = &frames[i];
        if (f->source >= 256) continue;
        if (proto == 'K' ? !bd_ident_kwp(f->bytes, f->size, &diag, var)
                         : !bd_ident_uds(f->bytes, f->size, &index))
            seen[f->source] = 1;
    }
    return 0;
}

void bd_moip_transport(BdTransport *t)
{
    t->discover = discover; t->open = t_open; t->query = t_query; t->close = t_close; t->ctx = NULL;
    t->status = t_status;
}
