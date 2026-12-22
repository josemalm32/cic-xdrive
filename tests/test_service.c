#include "scan.h"
#include "service.h"
#include <assert.h>

static int uds,reads,clears,checks,fail,backups;
static int stationary(void){ return ++checks==1 || fail!=1; }
static int backup(const Snapshot *s){ assert(s->fault_count==1); backups++; return fail!=2; }
static int begin(void *ctx,int clear){(void)ctx;assert(clear);return 0;}
static void end(void *ctx){(void)ctx;}
static void record(const char *msg){assert(msg && *msg);}
static int query(void *ctx,unsigned addr,const unsigned char *q,unsigned len,
 unsigned char *r,unsigned *n,unsigned *nrc,unsigned ms){
    (void)ctx;(void)nrc;
    assert(addr==0x29);
    memset(r,0,512);
    if(q[0]==0x1a || q[0]==0x22){
        if(uds){memcpy(r,"\x62\xf1\x50\x0f\x18\x60",6);*n=6;}
        else{r[0]=0x5a;r[1]=0x80;r[10]=11;r[11]=0xc1;*n=14;}
        return 0;
    }
    if(q[0]==0x14){
        assert(!clears && reads==1 && backups==1 && checks==2 && ms==5000);
        assert(len==(uds?4u:3u));
        assert(!memcmp(q,uds?BD_REQ_UDS_CLEAR:BD_REQ_KWP_CLEAR,len));
        clears++;
        r[0]=0x54;*n=1;
        return fail==3?1:0;
    }
    assert(q[0]==(uds?0x19:0x18));
    reads++;
    if(reads>1 && fail==4) return 2;
    if(uds){memcpy(r,"\x59\x02\xff\x00\x12\x34\x08",7);*n=7;}
    else{memcpy(r,"\x58\x01\x12\x34\x08",5);*n=5;}
    if(fail==5) r[*n-1]=9;
    if(reads>1 && fail!=6){*n=uds?3:2;if(!uds)r[1]=0;}
    return 0;
}
int main(void){
    BdTransport t={begin,query,end,NULL,NULL,NULL};
    Snapshot s={0},fresh;
    enum ClearResult expected[]={CLEAR_DONE,CLEAR_STOPPED,CLEAR_NO_REPORT,
        CLEAR_FAILED,CLEAR_UNVERIFIED,CLEAR_CHANGED,CLEAR_REMAINING};
    (void)scan;(void)lmv_write;(void)dxc_write; s.fault_count=1;s.faults[0].code=0x1234;s.faults[0].status=8;
    for(uds=0;uds<2;uds++){
        s.uds=uds;s.dsc_id=uds?0xf1860:0xbc1;
        for(fail=0;fail<7;fail++){
            reads=clears=checks=backups=0;
            assert(service_clear(&t,record,&s,&fresh,stationary,backup)==expected[fail]);
            assert(clears==(fail!=1 && fail!=2 && fail!=5));
            assert(reads==1+clears);
        }
    }
    return 0;
}
