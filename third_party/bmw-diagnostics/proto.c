#include "proto.h"
#include "detail.h"
#include <stdio.h>
#include <string.h>

const unsigned char BD_REQ_KWP_IDENT[2] = {0x1a, 0x80};
const unsigned char BD_REQ_KWP_DTC[4] = {0x18, 0x02, 0xff, 0xff};
const unsigned char BD_REQ_KWP_CLEAR[3] = {0x14, 0xff, 0x00};
const unsigned char BD_REQ_UDS_IDENT[3] = {0x22, 0xf1, 0x50};
const unsigned char BD_REQ_UDS_DTC[3] = {0x19, 0x02, 0x0c};   /* pending or confirmed */
const unsigned char BD_REQ_UDS_CLEAR[4] = {0x14, 0xff, 0xff, 0xff};

int bd_ident_kwp(const unsigned char *r, unsigned n, unsigned *diag, char var[5])
{
    static const char hex[] = "0123456789ABCDEF";
    if (!r || n < 14u || r[0] != 0x5a || r[1] != 0x80) return -1;
    *diag = (unsigned)r[10] << 8 | r[11];
    var[0] = hex[r[12] >> 4]; var[1] = hex[r[12] & 15u];
    var[2] = hex[r[13] >> 4]; var[3] = hex[r[13] & 15u]; var[4] = 0;
    return 0;
}

int bd_ident_uds(const unsigned char *r, unsigned n, unsigned long *index)
{
    if (!r || n != 6u || r[0] != 0x62 || r[1] != 0xf1 || r[2] != 0x50) return -1;
    *index = (unsigned long)r[3] << 16 | (unsigned long)r[4] << 8 | r[5];
    return 0;
}

/* Of a cut reply (BD_CUT) the whole records are kept. */

int bd_dtc_kwp(const unsigned char *r, unsigned n, BdDtc *out, unsigned max, unsigned *total)
{
    unsigned i, count;
    if (!r || n < 2u || r[0] != 0x58 || (n != 2u + 3u * r[1] && !(n == BD_CUT && 2u + 3u * r[1] > n))) return -1;
    count = r[1];
    if (total) *total = count;
    if (count > (n - 2u) / 3u) count = (n - 2u) / 3u;
    for (i = 0; i < count && i < max; i++) {
        out[i].code = (unsigned long)r[2 + 3 * i] << 8 | r[3 + 3 * i];
        out[i].status = r[4 + 3 * i];
    }
    return (int)(count < max ? count : max);
}

int bd_dtc_uds(const unsigned char *r, unsigned n, BdDtc *out, unsigned max, unsigned *total)
{
    unsigned i, count, faults = 0;
    if (!r || n < 3u || r[0] != 0x59 || r[1] != 0x02 || ((n - 3u) % 4u && n != BD_CUT)) return -1;
    count = (n - 3u) / 4u;
    for (i = 0; i < count; i++) {
        const unsigned char *p = r + 3 + 4 * i;
        if (!BD_UDS_FAULT(p[3])) continue;
        if (faults < max) {
            out[faults].code = (unsigned long)p[0] << 16 | (unsigned long)p[1] << 8 | p[2];
            out[faults].status = p[3];
        }
        faults++;
    }
    if (total) *total = faults;
    return (int)(faults < max ? faults : max);
}

int bd_detail_decode(const unsigned char *r, unsigned n, const BdDetail *d, BdDetailOut *out)
{
    const unsigned char *b;
    unsigned body, i, p, need;
    memset(out, 0, sizeof *out);
    if (!r || n < 6u || r[0] != 0x57 || r[1] != 0x01 || !d) return -1;
    b = r + 5; body = n - 5u;
    need = (unsigned)d->uw;
    for (i = 0; i < d->n; i++) need += d->u[i].width;
    if (d->uw < 0 || body != need) return -1;
    if (d->hfk >= 0) { out->has_hfk = 1; out->hfk = b[d->hfk]; }
    if (d->lz >= 0) { out->has_lz = 1; out->lz = b[d->lz]; }
    if (d->km >= 0) { out->has_km = 1; out->km = ((unsigned long)b[d->km] << 8 | b[d->km + 1]) * 8UL; }
    p = (unsigned)d->uw;
    for (i = 0; i < d->n; i++) {
        const BdUw *u = &d->u[i];
        unsigned long raw = 0;
        unsigned k;
        for (k = 0; k < u->width; k++) raw = raw << 8 | b[p + k];
        if (u->kind == 2) {
            char *t = out->text[i];
            for (k = 0; k < u->width; k++) t += sprintf(t, "%02X", b[p + k]);
        } else {
            double v = u->kind == 1 ? (u->width == 1 ? (double)(signed char)raw : u->width == 2 ? (double)(short)raw : (double)(long)raw)
                                    : (double)raw;
            v = v * u->mul / u->div + u->add;
            if (v > 99999.0 || v < -99999.0) sprintf(out->text[i], "%.0f", v);
            else sprintf(out->text[i], "%.2f", v);
        }
        p += u->width;
    }
    out->n = d->n;
    return 0;
}
