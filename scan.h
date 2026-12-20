#include "transport_moip.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    int lmv,clutch;
    unsigned long transfer_id;
    char dsc[64], transfer[64], state[64], faults[64];
} Snapshot;
typedef void (*Logger)(const char *);

static int request(BdTransport *t, Logger log, unsigned addr,
                   const unsigned char *q, unsigned len, unsigned char *r)
{
    char line[160];
    unsigned n=0, nrc=0, i;
    int rc=t->query(t->ctx,addr,q,len,r,&n,&nrc,1600);
    int pos=snprintf(line,sizeof line,"ECU=%02X req=",addr);
    for(i=0;i<len;i++) pos+=sprintf(line+pos,"%02X",q[i]);
    pos+=sprintf(line+pos," rc=%d nrc=%02X len=%u data=",rc,nrc,n);
    for(i=0;i<n && i<32;i++) pos+=sprintf(line+pos,"%02X",r[i]);
    log(line);
    return rc ? 0 : (int)n;
}

static unsigned long identify(BdTransport *t, Logger log, unsigned addr, int uds)
{
    unsigned char r[512];
    char var[5];
    unsigned id;
    unsigned long index;
    int n=request(t,log,addr,uds?BD_REQ_UDS_IDENT:BD_REQ_KWP_IDENT,uds?3:2,r);
    if(uds) return bd_ident_uds(r,n,&index)?0:index;
    return bd_ident_kwp(r,n,&id,var)?0:id;
}

static void clutch_status(char out[64], unsigned value)
{
    static const char *state[]={"Sin estado","Iniciando","Lista","Calibrando",
                                "Fallo pos. conocida","Fallo pos. incierta","Desconocido","Invalido"};
    static const char *fault[]={"Sin error","Desactivada temporal","Emergencia","Desactivada total",
                                "Control autonomo","Error de precision","Desconocido","Invalido"};
    unsigned lo=value&15, hi=value>>4;
    snprintf(out,64,"0x%02X %s / %s",value,state[lo<8?lo:6],fault[hi<8?hi:6]);
}

static void scan(BdTransport *t, Logger log, Snapshot *s)
{
    static const unsigned char lmv[]={0x22,0xdb,0xe1}, clutch[]={0x21,1};
    unsigned char r[512];
    BdDtc codes[128];
    unsigned long id,vg;
    int uds=0,n,count,i;
    unsigned total;
    char line[80];
    strcpy(s->dsc,"DSC sin respuesta");
    s->lmv=s->clutch=-1;
    s->transfer_id=0;
    strcpy(s->transfer,"Transfer sin identificar");
    strcpy(s->state,"Estado desconocido");
    strcpy(s->faults,"Averias DSC sin leer");
    if(t->open(t->ctx,0)) {
        strcpy(s->dsc,"MOIP no disponible");
        log(s->dsc);
        return;
    }
    id=identify(t,log,0x29,0);
    if(!id) { uds=1; id=identify(t,log,0x29,1); }
    if(!id) goto done;
    snprintf(s->dsc,64,"DSC %s %04lX",uds?"UDS":"KWP",id);
    vg=identify(t,log,0x19,uds);
    s->transfer_id=vg;
    if(vg) snprintf(s->transfer,64,"Transfer %04lX",vg);
    if(uds && (id==0xf1860 || id==0xf1bd0 || id==0xf2510 || id==0xf2850)) {
        n=request(t,log,0x29,lmv,sizeof lmv,r);
        if(n==4 && !memcmp(r,"\x62\xdb\xe1",3) && r[3]<=1) {
            s->lmv=r[3];
            strcpy(s->state,r[3]?"Funcion LMV activa":"Funcion LMV inactiva");
        }
    } else if(!uds && (vg==0x0950 || vg==0x0d60)) {
        n=request(t,log,0x19,clutch,sizeof clutch,r);
        if(n>=3 && r[0]==0x61 && r[1]==1) {
            s->clutch=r[2];
            clutch_status(s->state,r[2]);
        }
    }
    n=request(t,log,0x29,uds?BD_REQ_UDS_DTC:BD_REQ_KWP_DTC,uds?3:4,r);
    count=uds?bd_dtc_uds(r,n,codes,128,&total):bd_dtc_kwp(r,n,codes,128,&total);
    if(count>=0) {
        snprintf(s->faults,64,"Averias DSC: %u",total);
        for(i=0;i<count && i<128;i++) {
            snprintf(line,sizeof line,"DSC DTC=%04lX status=%02X",codes[i].code,codes[i].status);
            log(line);
        }
    }
done:
    t->close(t->ctx);
}
