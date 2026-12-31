/* The real worker against an E70 whose LMV_84 has no test bench mode: the DSC opens the clutch. */
#include "module.c"
#include <assert.h>

static pthread_mutex_t car=PTHREAD_MUTEX_INITIALIZER;
static struct { int dsc,open,offs,ons,clears,scans,deny,mute; } c={.dsc=0xc5};
#define CAR(field) car_value(&c.field)
static int car_value(const int *v){int r;pthread_mutex_lock(&car);r=*v;pthread_mutex_unlock(&car);return r;}
static void car_set(int *v,int to){pthread_mutex_lock(&car);*v=to;pthread_mutex_unlock(&car);}

static void quiet(void *ctx,const char *s){(void)ctx;(void)s;}
static int begin(void *ctx,int clear){(void)ctx;(void)clear;return 0;}
static void end(void *ctx){(void)ctx;}
static int query(void *ctx,unsigned addr,const unsigned char *q,unsigned len,
 unsigned char *r,unsigned *n,unsigned *nrc,unsigned ms)
{
    int rc=0;
    (void)ctx;(void)ms;
    memset(r,0,512);
    pthread_mutex_lock(&car);
    switch(q[0]) {
    case 0x1a:
        r[0]=0x5a;r[1]=0x80;*n=31;
        r[10]=addr==0x29?0x0b:0x12;r[11]=addr==0x29?c.dsc:0x30;
        break;
    case 0x18:
        memcpy(r,"\x58\1\x5d\xe8\xa0",5);*n=5;
        if(addr==0x29) c.scans++;
        break;
    case 0x31:
        assert(addr==0x29 && len==3 && q[1]==0x20 && q[2]<=1);
        c.open=q[2];
        if(q[2]) c.offs++; else c.ons++;
        if(q[2] && c.deny) { rc=2; break; }     /* done, but its reply is lost */
        r[0]=0x71;r[1]=0x20;r[2]=q[2];*n=3;
        break;
    case 0x14: c.clears++;r[0]=0x54;*n=1;break;
    case 0x22:
        assert(addr==0x19);
        if(q[2]!=0x12) { memcpy(r,q,3);r[0]=0x62;r[3]=q[2]==4?2:0;*n=5; }
        else if(c.mute) rc=2;
        else { *nrc=0x31;rc=1; }
        break;
    default: assert(!"the bench mode must not be written");
    }
    pthread_mutex_unlock(&car);
    return rc;
}
void bd_moip_transport(BdTransport *t)
{
    memset(t,0,sizeof *t);
    t->open=begin;t->query=query;t->close=end;
}
static int sample(void *ctx,const void *parcel,unsigned char *buf,unsigned cap)
{
    (void)ctx;
    assert(cap>=8);
    memcpy(buf,parcel,8);
    return 8;
}
/* Standing still until the worker has nothing left to do and the car has got that many commands. */
static int rest(int offs,int ons)
{
    static const unsigned char zero[8]={0,0,0,0xe7};
    struct timespec tick={0,50000000};
    int i,idle;
    for(i=0;i<160;i++) {
        event(NULL,CICFW_MOD_EV_DATA_UPDATE,231,zero);
        nanosleep(&tick,NULL);
        pthread_mutex_lock(&lock);
        idle=initialized && !busy && !again;
        pthread_mutex_unlock(&lock);
        if(idle && CAR(scans) && CAR(offs)==offs && CAR(ons)==ons) return 1;
    }
    return 0;
}
static int shows(int row,const char *want)
{
    char list[32][CICFW_ROW_MAX];
    return rows(NULL,list,32)>row && strstr(list[row],want)!=NULL;
}
int main(void)
{
    CicFwHostV1 h={0};
    void *self;
    h.abi_major=CICFW_MODULE_ABI_MAJOR;
    h.log=quiet;
    h.parcel_bytes=sample;
    assert(!start(&h,&self));
    assert(rest(0,0));
    choose(NULL,AUTO);
    assert(!automatic && shows(AUTO,"no disponible"));
    choose(NULL,TOGGLE);                        /* asks and warns before anything is sent */
    assert(confirm_bench && shows(1,"DSC") && shows(2,"ABS"));
    choose(NULL,0);
    assert(rest(0,0));
    choose(NULL,TOGGLE);
    choose(NULL,4);
    assert(rest(1,0) && CAR(open) && shows(0,"Desactivado"));
    assert(!check_off && !CAR(clears) && current.fault_count==1);
    car_set(&c.mute,1);                         /* a scan without the refusal keeps the way back */
    choose(NULL,TOGGLE);
    assert(rest(1,1) && !CAR(open) && shows(0,"Activado") && !CAR(clears));
    car_set(&c.mute,0);
    car_set(&c.deny,1);                         /* opened without a reply: closed again */
    choose(NULL,TOGGLE);
    choose(NULL,4);
    assert(rest(2,2) && !CAR(open) && shows(0,"Activado"));
    stop(self);
    pthread_mutex_lock(&car);
    memset(&c,0,sizeof c);
    c.dsc=0xca;                                 /* an E84 that refuses the mode: nothing to offer */
    pthread_mutex_unlock(&car);
    assert(!start(&h,&self));
    assert(rest(0,0));
    choose(NULL,TOGGLE);
    assert(!confirm_bench && rest(0,0) && shows(TOGGLE,"no disponible"));
    stop(self);
    return 0;
}
