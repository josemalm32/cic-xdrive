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
    case 0x21: memcpy(r,"\x61\x01\x12",3);*n=3;break;
    case 0x18: memcpy(r,"\x58\x01\x12\x34\x08",5);*n=5;break;
    case 0x22:
        if(q[1]==0xf1){memcpy(r,"\x62\xf1\x50\x0f\x18\x60",6);*n=6;}
        else {memcpy(r,"\x62\xdb\xe1\x01",4);*n=mode==2?3:4;}
        break;
    case 0x19: memcpy(r,"\x59\x02\xff",3);*n=3;break;
    default:assert(0);
    }
    return 0;
}
int main(void){
    BdTransport t={begin,query,end,NULL,NULL};
    Snapshot s;
    clutch_status(s.state,0x32);
    assert(strstr(s.state,"Lista / Desactivada total"));
    clutch_status(s.state,0xff);
    assert(strstr(s.state,"Desconocido / Desconocido"));
    for(mode=0;mode<=4;mode++){
        scan(&t,record,&s);
        if(!mode) assert(strstr(s.state,"0x12") && logged==1);
        if(mode==1) assert(strstr(s.state,"LMV activa"));
        if(mode>=2) assert(strstr(s.state,"desconocido"));
    }
    assert(closed==4);
    return 0;
}
