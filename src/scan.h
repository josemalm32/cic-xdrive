#include "transport_moip.h"
#include <stdio.h>
#include <string.h>

#include "vtg.h"

typedef struct {
    Vtg vtg;
    int fault_count,uds;
    BdDtc faults[128];
    unsigned long dsc_id;
    int lmv,clutch;
    int bench_refused;          /* this LMV_84 has no test bench mode (7F 22 31) */
    unsigned long transfer_id;
} Snapshot;
typedef void (*Logger)(const char *);

static void log_reply(Logger log,unsigned addr,const unsigned char *q,unsigned len,
                      int rc,unsigned nrc,const unsigned char *r,unsigned n)
{
    char line[160];
    unsigned i;
    int pos=snprintf(line,sizeof line,"ECU=%02X req=",addr);
    for(i=0;i<len;i++) pos+=sprintf(line+pos,"%02X",q[i]);
    pos+=sprintf(line+pos," rc=%d nrc=%02X len=%u data=",rc,nrc,n);
    for(i=0;i<n && i<32;i++) pos+=sprintf(line+pos,"%02X",r[i]);
    log(line);
}

static int request(BdTransport *t, Logger log, unsigned addr,
                   const unsigned char *q, unsigned len, unsigned char *r)
{
    unsigned n=0, nrc=0;
    int rc=t->query(t->ctx,addr,q,len,r,&n,&nrc,1600);
    log_reply(log,addr,q,len,rc,nrc,r,n);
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

static int torque_known(unsigned long id)
{
    return id==0x950 || id==0xd60 || id==0x1230 || id==0xf1480;
}

/* LMV_84 (E84): 22 40 02/03 use the scale of the KWP readings, 22 40 04 is state + fault. */
static int read_clutch_84(BdTransport *t,Logger log)
{
    static const unsigned char q[]={0x22,0x40,4};
    unsigned char r[512];
    int n=request(t,log,0x19,q,sizeof q,r);
    if(n!=5 || memcmp(r,"\x62\x40\x04",3) || r[3]>7 || r[4]>7) return -1;
    return r[4]*16+r[3];
}

/* Torque request of the LMV_84 test bench mode, 1/8 Nm with 2500 Nm as zero: 0 and -2 (clutch open). */
#define BENCH_ZERO 0x4e20u
#define BENCH_OPEN 0x4e10u

/* STATUS_PRUEFSTAND: 1 = normal control, 0 = bench mode with the clutch open, -1 = unknown. */
static int read_bench_84(BdTransport *t,Logger log,int *refused)
{
    static const unsigned char q[]={0x22,0x40,0x12};
    unsigned char r[512];
    unsigned n=0,nrc=0;
    int rc=t->query(t->ctx,0x19,q,sizeof q,r,&n,&nrc,1600);
    log_reply(log,0x19,q,sizeof q,rc,nrc,r,n);
    *refused=rc==1 && nrc==0x31;
    if(rc) return -1;
    if(n!=10 || memcmp(r,"\x62\x40\x12",3)) return -1;
    if(r[3]==0) return 1;
    return r[3]==1 && word(r+6)==BENCH_OPEN ? 0 : -1;
}

/* Requested and actual front axle torque; a value without an answer is left invalid. */
static void read_torque(BdTransport *t,Logger log,Snapshot *s)
{
    unsigned char q[3],r[512];
    unsigned long id=s->transfer_id;
    int i,n;
    s->vtg.valid&=~((1u<<TARGET)|(1u<<ACTUAL)|(1u<<TARGET_Q)|(1u<<ACTUAL_Q));
    if(!torque_known(id)) return;
    for(i=0;i<2;i++) {
        if(id==0x950 || id==0xd60) {
            q[0]=0x21;q[1]=8+i;
            n=request(t,log,0x19,q,2,r);
            if(n>=2 && r[0]==0x61 && r[1]==q[1]) decode_e(&s->vtg,q[1],r+2,n-2);
            continue;
        }
        q[0]=0x22;q[1]=0x40;q[2]=2+i;
        n=request(t,log,0x19,q,3,r);
        if(n<3 || r[0]!=0x62 || r[1]!=0x40 || r[2]!=q[2]) continue;
        if(id==0xf1480) decode_f(&s->vtg,q[2],r+3,n-3);
        else if(n==5) decode_e(&s->vtg,8+i,r+3,2);
    }
    if(id==0x1230) s->clutch=read_clutch_84(t,log);
}

static void read_vtg(BdTransport *t, Logger log, Snapshot *s,int uds)
{
    static const unsigned char kwp[]={8,9,6,4,7,5,2,3,13,11,12};
    static const unsigned char did[]={2,3,4,0};
    unsigned char r[512],q[3];
    unsigned i,total=0;
    int n,misses=0,count;
    Vtg *v=&s->vtg;
    if(!s->transfer_id) return;
    n=request(t,log,0x19,uds?BD_REQ_UDS_DTC:BD_REQ_KWP_DTC,uds?3:4,r);
    count=uds?bd_dtc_uds(r,n,v->codes,6,&total):bd_dtc_kwp(r,n,v->codes,6,&total);
    if(count>=0) {
        v->faults=(int)total;
        v->stored=count>6?6:count;
    }
    if(!uds && s->transfer_id==0x1230) { read_torque(t,log,s); return; }
    if(uds ? s->transfer_id!=0xf1480 :
       (s->transfer_id!=0x950 && s->transfer_id!=0xd60)) return;
    for(i=0;i<(uds?sizeof did:sizeof kwp) && misses<2;i++) {
        q[0]=uds?0x22:0x21;
        q[1]=uds?0x40:kwp[i];
        q[2]=uds?did[i]:0;
        n=request(t,log,0x19,q,uds?3:2,r);
        if(!n) { ++misses; continue; }
        misses=0;
        if(uds && n>=3 && r[0]==0x62 && r[1]==0x40 && r[2]==q[2])
            decode_f(v,q[2],r+3,n-3);
        if(!uds && n>=2 && r[0]==0x61 && r[1]==q[1])
            decode_e(v,q[1],r+2,n-2);
    }
}

static void scan(BdTransport *t, Logger log, Snapshot *s,int details)
{
    static const unsigned char lmv[]={0x22,0xdb,0xe1}, clutch[]={0x21,1};
    unsigned char r[512];
    unsigned long id,vg;
    int uds=0,n,count,i;
    unsigned total;
    char line[80];
    memset(s,0,sizeof *s);
    s->fault_count=s->vtg.faults=-1;
    s->lmv=s->clutch=-1;
    s->transfer_id=0;
    n=t->open(t->ctx,0);
    if(t->status && t->status(t->ctx)[0]) log(t->status(t->ctx));
    if(n) {
        log("MOIP unavailable");
        return;
    }
    id=identify(t,log,0x29,0);
    if(!id) { uds=1; id=identify(t,log,0x29,1); }
    s->dsc_id=id;
    s->uds=uds;
    if(!id && !details) goto done;
    vg=identify(t,log,0x19,uds);
    if(!id && !vg) { uds=0; vg=identify(t,log,0x19,0); }
    s->transfer_id=vg;
    if(uds && id) {        /* any DSC may have the function: its answer decides */
        n=request(t,log,0x29,lmv,sizeof lmv,r);
        if(n==4 && !memcmp(r,"\x62\xdb\xe1",3) && r[3]<=1) {
            s->lmv=r[3];
        }
    } else if(!uds && (vg==0x0950 || vg==0x0d60)) {
        n=request(t,log,0x19,clutch,sizeof clutch,r);
        if(n>=3 && r[0]==0x61 && r[1]==1) {
            s->clutch=r[2];
        }
    } else if(!uds && vg==0x1230) {
        if(!details) s->clutch=read_clutch_84(t,log);
        s->lmv=read_bench_84(t,log,&s->bench_refused);
    }
    if(details) read_vtg(t,log,s,uds);
    if(!id) goto done;
    n=request(t,log,0x29,uds?BD_REQ_UDS_DTC:BD_REQ_KWP_DTC,uds?3:4,r);
    count=uds?bd_dtc_uds(r,n,s->faults,128,&total):bd_dtc_kwp(r,n,s->faults,128,&total);
    if(count>=0) {
        s->fault_count=(int)total;
        for(i=0;i<count && i<128;i++) {
            snprintf(line,sizeof line,"DSC DTC=%04lX status=%02X",s->faults[i].code,s->faults[i].status);
            log(line);
        }
    }
done:
    t->close(t->ctx);
}
