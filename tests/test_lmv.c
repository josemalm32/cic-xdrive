#include "scan.h"
#include "service.h"
#include <assert.h>

static int writes,fail,st,kwp;
static int stationary(void){ return fail!=1 || ++st==1; }
static int begin(void *ctx,int clear){(void)ctx;(void)clear;return 0;}
static void end(void *ctx){(void)ctx;}
static void record(const char *msg){assert(msg && *msg);}
static int value;
static int query(void *ctx,unsigned addr,const unsigned char *q,unsigned len,
 unsigned char *r,unsigned *n,unsigned *nrc,unsigned ms){
    (void)ctx;(void)ms;(void)nrc;
    assert(addr==0x29);
    memset(r,0,512);
    if(q[0]==0x1a){r[0]=0x5a;r[1]=0x80;r[10]=11;r[11]=0xc1;*n=14;return 0;}
    if(q[0]==0x31){
        assert(len==3 && q[1]==0x20 && q[2]<=1 && kwp);
        writes++;
        if(fail==2) return 1;
        memcpy(r,"\x71\x20",2);r[2]=fail==4?(q[2]^1):q[2];*n=3;return 0;
    }
    if(q[0]==0x22 && q[1]==0xf1){memcpy(r,"\x62\xf1\x50\x0f\x18\x60",6);*n=6;return 0;}
    if(q[0]==0x2e){
        assert(len==4 && q[1]==0xdb && q[2]==0xe1 && q[3]<=1);
        writes++;
        if(fail==2) return 1;
        if(fail==3) return 2;
        if(fail!=5) value=q[3];
        memcpy(r,"\x6e\xdb\xe1",3);*n=3;return 0;
    }
    assert(q[0]==0x22 && q[1]==0xdb && q[2]==0xe1);
    if(fail==4) return 2;
    memcpy(r,"\x62\xdb\xe1",3);r[3]=value;*n=4;return 0;
}
int main(void){
    (void)scan;(void)service_clear;
    BdTransport t={begin,query,end,NULL,NULL,NULL};
    Snapshot s={0};
    enum LmvResult expected[]={LMV_OK,LMV_STOPPED,LMV_REJECTED,LMV_FAILED,LMV_UNVERIFIED,LMV_UNVERIFIED};
    int now;
    assert(lmv_dsc(0xf1620) && lmv_dsc(0xf2850) && !lmv_dsc(0xf1480) && !lmv_dsc(0xbca));
    s.uds=1;s.dsc_id=0xf1860;
    for(fail=0;fail<6;fail++){
        writes=st=0;value=s.lmv=1;
        assert(lmv_write(&t,record,&s,0,stationary,&now)==expected[fail]);
        assert(writes==(fail!=1));
        assert(now==(fail==0?0:1));
    }
    fail=0;writes=0;s.lmv=0;value=0;
    assert(lmv_write(&t,record,&s,0,stationary,&now)==LMV_SAME && !writes);
    assert(lmv_write(&t,record,&s,1,stationary,&now)==LMV_OK && writes==1 && now==1);
    s.lmv=-1;
    assert(lmv_write(&t,record,&s,0,stationary,&now)==LMV_UNSUPPORTED);
    s.lmv=1;s.uds=0;
    assert(lmv_write(&t,record,&s,0,stationary,&now)==LMV_UNSUPPORTED);
    s.uds=1;s.dsc_id=0xbc1;
    assert(lmv_write(&t,record,&s,0,stationary,&now)==LMV_UNSUPPORTED && writes==1);
    memset(&s,0,sizeof s);
    s.dsc_id=0xbc1;s.transfer_id=0x950;kwp=1;
    assert(dxc_supported(&s));
    for(fail=0;fail<5;fail++){
        enum LmvResult ex[]={LMV_OK,LMV_STOPPED,LMV_REJECTED,LMV_OK,LMV_UNVERIFIED};
        writes=st=0;
        assert(dxc_write(&t,record,&s,0,stationary,&now)==ex[fail]);
        assert(writes==(fail!=1));
    }
    fail=0;writes=0;
    assert(dxc_write(&t,record,&s,1,stationary,&now)==LMV_OK && now==1 && writes==1);
    s.transfer_id=0;
    assert(dxc_write(&t,record,&s,0,stationary,&now)==LMV_UNSUPPORTED);
    s.transfer_id=0x950;s.dsc_id=0xbc6;
    assert(dxc_write(&t,record,&s,0,stationary,&now)==LMV_UNSUPPORTED && writes==1);
    return 0;
}
