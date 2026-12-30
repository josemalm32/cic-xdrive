/* The three switches through the real MOIP transport (test_wire.py plays the car). */
#include "scan.h"
#include "service.h"
#include "transport_moip.h"
#include "cicfw/diag.h"

static int stationary(void){return 1;}
static void record(const char *msg){puts(msg);}

int main(int argc,char **argv){
    BdTransport t;
    Snapshot s;
    int now=-1,want;
    enum LmvResult r;
    (void)scan;(void)service_clear;(void)switchable;(void)auto_allowed;
    if(argc!=3) return 2;
    memset(&t,0,sizeof t);
    bd_moip_transport(&t);
    want=argv[2][0]=='1';
    memset(&s,0,sizeof s);
    s.lmv=!want;
    if(argv[1][0]=='f') { s.uds=1; s.dsc_id=0xf1060; s.transfer_id=0xf1480; r=lmv_write(&t,record,&s,want,stationary,&now); }
    else if(argv[1][0]=='d') { s.dsc_id=0xbca; s.transfer_id=0xbd0; r=dxc_write(&t,record,&s,want,stationary,&now); }
    else if(argv[1][0]=='b') { s.dsc_id=0xbca; s.transfer_id=0x1230; r=bench_write(&t,record,&s,want,stationary,&now); }
    else {
        /* Everything next to the allowed commands stays in the CIC. */
        static const struct {unsigned ecu,n;unsigned char q[8];} no[]={
            {0x29,4,{0x2e,0xdb,0xe1,2}},{0x29,4,{0x2e,0xdb,0xe2,0}},{0x19,4,{0x2e,0xdb,0xe1,0}},{0x29,3,{0x31,0x20,2}},
            {0x29,3,{0x31,0x21,0}},{0x12,3,{0x31,0x20,1}},{0x29,8,{0x2e,0xf0,0x16,1,0xff,1,0x4e,0x10}},
            {0x19,8,{0x2e,0xf0,0x16,1,0xff,1,0x4e,0x30}},{0x19,7,{0x2e,0xf0,0x16,1,0xff,1,0x4e}},{0x29,2,{0x11,1}},{0x29,2,{0x10,3}}};
        unsigned i,size,nrc;
        unsigned char reply[512];
        for(i=0;i<sizeof no/sizeof *no;i++) {
            if(t.open(t.ctx,0)) return 3;
            if(t.query(t.ctx,no[i].ecu,no[i].q,no[i].n,reply,&size,&nrc,300)!=-1) return 4;
        }
        t.close(t.ctx);
        puts("refused");
        return 0;
    }
    printf("result=%d now=%d\n",r,now);
    return r==LMV_OK && now==want?0:1;
}
