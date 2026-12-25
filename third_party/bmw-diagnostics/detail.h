/* Extended KWP fault data (FS_LESEN_DETAIL): layout + environment values.
 * Layouts come from catalog/detail/<SGBD>.txt, written only for SGBDs whose
 * decoding was verified against the EdiabasLib oracle (tools/bmw_detail.py). */
#ifndef BD_DETAIL_H
#define BD_DETAIL_H
#define BD_DETAIL_UW 24u

typedef struct {
    unsigned width;           /* bytes */
    int kind;                 /* 0 unsigned, 1 signed, 2 hex */
    double mul, div, add;
    char unit[12], name[48];
} BdUw;

typedef struct {
    int hfk, lz, km, uw;      /* body offsets (body[0] follows the status byte), -1 none */
    unsigned n;
    BdUw u[BD_DETAIL_UW];
} BdDetail;

typedef struct {
    int has_hfk, has_lz, has_km;
    unsigned hfk, lz;
    unsigned long km;
    unsigned n;
    char text[BD_DETAIL_UW][48];   /* formatted value per environment entry */
} BdDetailOut;

/* r = 57 01 code16 status body... Returns 0, or -1 (wrong shape / length). */
int bd_detail_decode(const unsigned char *r, unsigned n, const BdDetail *d, BdDetailOut *out);
#endif
