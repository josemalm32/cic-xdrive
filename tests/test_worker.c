/* The real worker against a simulated E84: disable, torque before/after and the live page. */
#include "module.c"
#include <assert.h>

static char text[65536];
static pthread_mutex_t text_lock=PTHREAD_MUTEX_INITIALIZER;
static int passive,writes,torque=0x0a00;

static void capture(void *ctx,const char *s)
{
    (void)ctx;
    pthread_mutex_lock(&text_lock);
    if(strlen(text)+strlen(s)+2<sizeof text) { strcat(text,s); strcat(text,"\n"); }
    pthread_mutex_unlock(&text_lock);
}
static int has(const char *s)
{
    int found;
    pthread_mutex_lock(&text_lock);
    found=strstr(text,s)!=NULL;
    pthread_mutex_unlock(&text_lock);
    return found;
}
static int begin(void *ctx,int clear){(void)ctx;(void)clear;return 0;}
static void end(void *ctx){(void)ctx;}
static int query(void *ctx,unsigned addr,const unsigned char *q,unsigned len,
 unsigned char *r,unsigned *n,unsigned *nrc,unsigned ms)
{
    int value;
    (void)ctx;(void)len;(void)nrc;(void)ms;
    memset(r,0,512);
    if(q[0]==0x1a) {
        r[0]=0x5a;r[1]=0x80;
        r[10]=addr==0x29?0x0b:0x12;r[11]=addr==0x29?0xca:0x30;
        *n=31;
        return 0;
    }
    if(q[0]==0x18) { memcpy(r,"\x58\0",2);*n=2;return 0; }
    if(q[0]==0x31) {
        assert(addr==0x29 && q[1]==0x20);
        writes++;
        passive=q[2];
        r[0]=0x71;r[1]=0x20;r[2]=q[2];*n=3;
        return 0;
    }
    assert(addr==0x19 && q[0]==0x22 && q[1]==0x40 && q[2]>=2 && q[2]<=4);
    memcpy(r,q,3);r[0]=0x62;*n=5;
    value=q[2]==4?0x0200:passive?0:torque;
    r[3]=value>>8;r[4]=value&255;
    return 0;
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
/* Speed keeps arriving once per tick, as in the car. */
static int wait_for(const char *s,int kmh)
{
    unsigned char parcel[8]={0,0,0,0xe7,0,0,0,(unsigned char)kmh};
    struct timespec tick={0,100000000};
    int i;
    for(i=0;i<100;i++) {
        event(NULL,CICFW_MOD_EV_DATA_UPDATE,231,parcel);
        if(has(s)) return 1;
        nanosleep(&tick,NULL);
    }
    return 0;
}
static void forget(void)
{
    pthread_mutex_lock(&text_lock);
    text[0]=0;
    pthread_mutex_unlock(&text_lock);
}
int main(void)
{
    CicFwHostV1 h={0};
    void *self;
    char list[32][CICFW_ROW_MAX];
    struct timespec pause={4,0};
    h.abi_major=CICFW_MODULE_ABI_MAJOR;
    h.log=capture;
    h.parcel_bytes=sample;
    assert(!start(&h,&self));
    assert(wait_for("ECU=29 req=1802FFFF",0));
    choose(NULL,TOGGLE);
    assert(wait_for("Torque after: VTG=1230 xDrive=off target=0 actual=0 clutch=02 speed=0",0));
    assert(has("Torque before: VTG=1230 xDrive=unknown target=100 actual=100 clutch=02 speed=0"));
    assert(writes==1 && passive==1);
    choose(NULL,VTG);
    assert(wait_for("Torque live: VTG=1230 xDrive=off target=0 actual=0 clutch=02 speed=60",60));
    assert(writes==1);
    assert(rows(NULL,list,32)>6);
    assert(!strcmp(list[2],"VTG: LMV_84 1230") && !strcmp(list[7],"Par real: 0 Nm"));
    event(NULL,CICFW_MOD_EV_VISIBILITY,0,NULL);
    nanosleep(&(struct timespec){0,300000000},NULL);
    forget();
    nanosleep(&pause,NULL);
    assert(!has("Torque live"));
    event(NULL,CICFW_MOD_EV_VISIBILITY,1,NULL);
    assert(wait_for("Torque live",60));
    stop(self);
    return 0;
}
