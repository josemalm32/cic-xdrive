#include "scan.h"
#include <assert.h>
static int mode,closed,logged;
static void record(const char *line){ if(strstr(line,"DTC=1234")) logged++; }
static int begin(void *ctx,int clear){(void)ctx;assert(!clear);return mode==4;}
static void end(void *ctx){(void)ctx;closed++;}
static int query(void *ctx,unsigned addr,const unsigned char *q,unsigned len,
 unsigned char *r,unsigned *n,unsigned *nrc,unsigned ms){
    (void)ctx;(void)len;(void)nrc;(void)ms;
    memset(r,0,512);
    if(mode==3) return 2;
    switch(q[0]){
    case 0x1a:
        if(mode) return 2;
        r[0]=0x5a;r[1]=0x80;r[10]=addr==0x29?11:9;r[11]=addr==0x29?0xc1:0x50;*n=14;break;
    case 0x21:
        if(q[1]!=1){r[0]=0x61;r[1]=q[1];r[2]=0x12;r[3]=0x34;*n=4;break;}
        memcpy(r,"\x61\x01\x12",3);*n=3;break;
    case 0x18: memcpy(r,"\x58\x01\x12\x34\x08",5);*n=5;break;
    case 0x22:
        if(q[1]==0x40) {
            unsigned sizes[]={4,0,4,3,2};
            r[0]=0x62;r[1]=0x40;r[2]=q[2];r[3]=0x12;r[4]=0x34;
            r[5]=q[2]==2?0x20:1;r[6]=1;*n=3+sizes[q[2]];
        } else if(addr==0x19 && q[1]==0xf1){memcpy(r,"\x62\xf1\x50\x0f\x14\x80",6);*n=6;}
        else if(q[1]==0xf1){memcpy(r,"\x62\xf1\x50\x0f\x18\x60",6);*n=6;}
        else {memcpy(r,"\x62\xdb\xe1\x01",4);*n=mode==2?3:4;}
        break;
    case 0x19: memcpy(r,"\x59\x02\xff",3);*n=3;break;
    default:assert(0);
    }
    return 0;
}
int main(void){
    BdTransport t={begin,query,end,NULL,NULL,NULL};
    Snapshot s;
    for(mode=0;mode<=4;mode++){
        scan(&t,record,&s,0);
        if(!mode) assert(s.clutch==0x12 && logged==1);
        if(mode==1) assert(s.lmv==1);
        if(mode>=2) assert(s.lmv<0 && s.clutch<0);
    }
    assert(closed==4);
    mode=0;
    scan(&t,record,&s,1);
    assert(s.vtg.valid==0xfff && s.vtg.faults==1 && s.vtg.codes[0].code==0x1234);
    assert(s.vtg.value[ANGLE]==291.25 && s.vtg.value[TARGET]==182);
    assert(s.vtg.value[SPEED]==72.8125 && s.vtg.value[RPM]==1165);
    assert(s.vtg.value[VOLT_A]==2.25 && s.vtg.value[VOLT_B]==6.5);
    assert(s.vtg.value[OIL_TEMP]==-22 && s.vtg.value[CLUTCH_LOAD]==18);
    decode_e(&s.vtg,2,(const unsigned char *)"\xfe\xf1",2);
    assert(s.vtg.value[CURRENT]==-27.1);
    mode=1;
    scan(&t,record,&s,1);
    assert(s.transfer_id==0xf1480 && s.vtg.faults==0);
    assert(s.vtg.value[TARGET]==2160 && s.vtg.value[ACTUAL]==2160);
    assert(s.vtg.value[PROTECTION]==1 && s.vtg.value[MOTOR_STAGE]==1);
    assert(!(s.vtg.valid&(1u<<ANGLE)));
    memset(&s.vtg,0,sizeof s.vtg);
    decode_f(&s.vtg,3,(const unsigned char *)"\x01\x02\x03",3);
    decode_e(&s.vtg,3,(const unsigned char *)"\x01",1);
    assert(s.vtg.valid==(1u<<ACTUAL_Q));
    return 0;
}
