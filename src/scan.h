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
    unsigned long transfer_id;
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
    if(uds && (id==0xf1860 || id==0xf1bd0 || id==0xf2510 || id==0xf2850)) {
        n=request(t,log,0x29,lmv,sizeof lmv,r);
        if(n==4 && !memcmp(r,"\x62\xdb\xe1",3) && r[3]<=1) {
            s->lmv=r[3];
        }
    } else if(!uds && (vg==0x0950 || vg==0x0d60)) {
        n=request(t,log,0x19,clutch,sizeof clutch,r);
        if(n>=3 && r[0]==0x61 && r[1]==1) {
            s->clutch=r[2];
        }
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
