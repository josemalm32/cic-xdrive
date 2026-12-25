/* Pure diagnostic protocol helpers (no I/O): ident, fault list, clear.
 * KWP2000 (E series, K/PT-CAN) and UDS (F series). Car-evidence and oracle
 * (EdiabasLib IDENT_FUNKTIONAL) notes live in docs/protocol.md. */
#ifndef BD_PROTO_H
#define BD_PROTO_H
#include "detail.h"
#define BD_MAX_DTC 64u

typedef struct { unsigned long code; unsigned status; } BdDtc;

/* KWP: 1A 80 -> 5A 80 <8 bytes> <diag16> <var 2 ASCII> ... (DDE car 2026-12-20).
 * Returns 0 and fills diag and the uppercase hex of the 2 variant bytes. */
int bd_ident_kwp(const unsigned char *r, unsigned n, unsigned *diag, char var[5]);
/* UDS: 22 F1 50 -> 62 F1 50 <3 bytes> (oracle F01 IDENT_FUNKTIONAL). */
int bd_ident_uds(const unsigned char *r, unsigned n, unsigned long *index);
/* KWP: 18 02 FF FF -> 58 NN {code16 status}*NN. Returns count or -1.
 * UDS: 19 02 0C -> 59 02 mask {code24 status}*. Returns count or -1. Only faults are counted:
 * a unit that ignores the mask also lists every code whose self-test has not finished.
 * Entries beyond max are counted in *total but not stored. */
int bd_dtc_kwp(const unsigned char *r, unsigned n, BdDtc *out, unsigned max, unsigned *total);
int bd_dtc_uds(const unsigned char *r, unsigned n, BdDtc *out, unsigned max, unsigned *total);

extern const unsigned char BD_REQ_KWP_IDENT[2], BD_REQ_KWP_DTC[4], BD_REQ_KWP_CLEAR[3];
extern const unsigned char BD_REQ_UDS_IDENT[3], BD_REQ_UDS_DTC[3], BD_REQ_UDS_CLEAR[4];

/* A reply that fills the 512 byte transport buffer was cut. */
#define BD_CUT 512u

/* UDS status byte (ISO 14229): bit0 testFailed, bit2 pending, bit3 confirmed, bit7 warning lamp. */
#define BD_UDS_FAULT(s) ((s) & 0x0du)
#define BD_UDS_FAILED(s) ((s) & 1u)
#define BD_UDS_CONFIRMED(s) (((s) >> 3) & 1u)
#define BD_UDS_LAMP(s) (((s) >> 7) & 1u)
#endif
