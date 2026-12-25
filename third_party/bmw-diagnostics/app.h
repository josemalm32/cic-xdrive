/* BMW Diagnostics core: native-HMI page model + background worker.
 * No CFW or LVGL types here: module.c adapts it to the CFW module ABI and
 * tests drive it with a fake transport. HMI-thread entry points are
 * bd_rows / bd_select / bd_language; the worker never touches the HMI. */
#ifndef BD_APP_H
#define BD_APP_H
#include "catalog.h"
#include "proto.h"

#define BD_MAX_ECU 48u
#define BD_ROW_MAX 64u
#define BD_ROWS_MAX 32u

/* Transport result: 0 positive, 1 negative (nrc set), 2 timeout, -1 error. */
typedef struct BdTransport {
    int (*open)(void *ctx, int allow_clear);   /* 0 ok, -1 connection, -2 network off, -3 not ready */
    int (*query)(void *ctx, unsigned target, const unsigned char *req, unsigned n,
                 unsigned char *resp, unsigned *rn, unsigned *nrc, unsigned timeout_ms);
    void (*close)(void *ctx);
    void *ctx;
    /* Mark physical sources of valid functional identification replies. */
    int (*discover)(void *ctx, char proto, unsigned char seen[256]);
    /* Optional: detail of the last open, or of a query that failed (empty otherwise). */
    const char *(*status)(void *ctx);
} BdTransport;

typedef struct {
    const BdEcuDef *def;       /* NULL = answered but not in the catalog */
    unsigned addr; char proto;
    int state;                 /* 0 not read, 1 read, 2 read failed */
    unsigned count, total;     /* stored / reported */
    int cut;                   /* the reply did not fit: there may be more than total */
    BdDtc dtc[BD_MAX_DTC];
} BdEcu;

typedef struct BdApp BdApp;
typedef struct {
    BdTransport transport;
    void (*refresh)(void *ctx);   /* any thread; ctx below */
    void (*sleep_ms)(unsigned ms);
    void *ctx;
    const char *data_dir;         /* reports; NULL = none */
    const char *catalog_dir;      /* contains catalog/ */
    void (*log)(void *ctx, const char *line);
} BdConfig;

BdApp *bd_create(const BdConfig *cfg);   /* starts the worker */
void bd_destroy(BdApp *a);               /* joins the worker */
void bd_language(BdApp *a, int spanish);
int bd_rows(BdApp *a, char rows[][BD_ROW_MAX], int max);
/* Returns 1 when the module should leave (never now: BACK handled by CFW). */
int bd_has_back(BdApp *a);
int bd_select(BdApp *a, int row);
/* Test hooks. */
int bd_idle(BdApp *a);
unsigned bd_ecu_count(BdApp *a);
#endif
