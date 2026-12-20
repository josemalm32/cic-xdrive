#include "cicfw/module.h"
#include "scan.h"
#include <pthread.h>
#include <time.h>
#include <errno.h>
#include <stddef.h>
#include <sys/stat.h>

static const CicFwHostV1 *host;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake=PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static int initialized,closing,busy,monitoring,automatic,dirty,save_error;
static char preference[512];

static int save_auto(int value)
{
    char tmp[520];
    FILE *f;
    int ok;
    if(!preference[0]) return -1;
#ifdef _WIN32
    if(mkdir(host->data_dir) && errno!=EEXIST) return -1;
#else
    if(mkdir(host->data_dir,0755) && errno!=EEXIST) return -1;
#endif
    snprintf(tmp,sizeof tmp,"%s.tmp",preference);
    f=fopen(tmp,"wb");
    if(!f) return -1;
    ok=fputc(value?'1':'0',f)!=EOF;
    if(fclose(f) || !ok || rename(tmp,preference)) { remove(tmp); return -1; }
    return 0;
}

static int load_auto(void)
{
    FILE *f=preference[0]?fopen(preference,"rb"):NULL;
    int enabled=f && fgetc(f)=='1' && fgetc(f)==EOF && !ferror(f);
    if(f) fclose(f);
    return enabled;
}
static Snapshot current;
static int details,queued,spanish=1;
static int speed=-1;
static time_t speed_time;

static int speed_value(const unsigned char *buf,int n)
{
    if(n!=4 && n!=6) return -1;
    buf+=n-4;
    if(buf[0] || buf[1] || buf[2]>1) return -1;
    return (buf[2]*256+buf[3]<=400)?buf[2]*256+buf[3]:-1;
}
static const char *names[]={"Velocidad","Freno estacion.","Speedlock"};
static unsigned samples[3];

static int32_t event(void *self,uint32_t kind,uint32_t id,const void *parcel)
{
    unsigned char buf[12];
    unsigned index;
    int n,i,pos,first;
    char line[64];
    (void)self;
    if(kind==CICFW_MOD_EV_BACK_POLICY) return details?CICFW_BACK_PROVIDED:0;
    if(kind!=CICFW_MOD_EV_DATA_UPDATE) return 0;
    if(id==238) {
        unsigned lang=0;
        n=parcel && host->parcel_bytes ? host->parcel_bytes(host->ctx,parcel,buf,sizeof buf) : -1;
        if(n<4 || n>12 || n%2) return 0;
        if((n==4 || n==6) && !buf[n-4] && !buf[n-3] && !buf[n-2] && buf[n-1]<48)
            lang=buf[n-1];
        else for(i=2;i<n;i+=2) {
            if(!buf[i] && !buf[i+1]) continue;
            if(buf[i] || buf[i+1]<'0' || buf[i+1]>'9') return 0;
            lang=lang*10+buf[i+1]-'0';
        }
        if(!lang || lang>=48) return 0;
        pthread_mutex_lock(&lock);
        spanish=lang==4;
        pthread_mutex_unlock(&lock);
        return 1;
    }
    if(id<231 || id>233) return 0;
    index=id-231;
    n=parcel && host->parcel_bytes ? host->parcel_bytes(host->ctx,parcel,buf,sizeof buf) : -1;
    pos=snprintf(line,sizeof line,"%s HMI: ",names[index]);
    if(n<=0 || n>(int)sizeof buf) snprintf(line+pos,sizeof line-pos,"sin formato valido (%d)",n);
    else for(i=0;i<n;i++) pos+=sprintf(line+pos,"%02X",buf[i]);
    pthread_mutex_lock(&lock);
    first=samples[index]==0;
    if(samples[index]<4) ++samples[index];
    i=samples[index];
    if(index==0) {
        int value=speed_value(buf,n);
        time_t now=time(NULL);
        first=first || now!=speed_time || (value<0)!=(speed<0);
        if(speed<0 && value>=0) pthread_cond_signal(&wake);
        speed=value;
        speed_time=now;
    }
    pthread_mutex_unlock(&lock);
    if(i<=3) host->log(host->ctx,line);
    if(first && host->refresh) host->refresh(host->ctx);
    return 1;
}

static void record(const char *text) { host->log(host->ctx,text); }
static void *worker(void *unused)
{
    BdTransport t;
    Snapshot next;
    struct timespec deadline={0,0};
    int saved,rc,full;
    int initial=load_auto();
    (void)unused;
    bd_moip_transport(&t);
    pthread_mutex_lock(&lock);
    monitoring=automatic=initial;
    busy=busy || initial;
    initialized=1;
    pthread_mutex_unlock(&lock);
    if(host->refresh) host->refresh(host->ctx);
    pthread_mutex_lock(&lock);
    for(;;) {
        if(dirty) {
            saved=automatic;
            dirty=0;
            pthread_mutex_unlock(&lock);
            rc=save_auto(saved);
            pthread_mutex_lock(&lock);
            save_error=rc!=0;
            if(dirty) continue;
        }
        if(!closing && !busy) {
            if(speed>=0 && (!monitoring || speed_time+4<deadline.tv_sec)) {
                struct timespec expiry;
                expiry.tv_sec=speed_time+4;
                expiry.tv_nsec=0;
                if(pthread_cond_timedwait(&wake,&lock,&expiry)==ETIMEDOUT &&
                   speed>=0 && time(NULL)>=speed_time+4) {
                    speed=-1;
                    pthread_mutex_unlock(&lock);
                    if(host->refresh) host->refresh(host->ctx);
                    pthread_mutex_lock(&lock);
                }
            } else if(!monitoring) pthread_cond_wait(&wake,&lock);
            else if(pthread_cond_timedwait(&wake,&lock,&deadline)==ETIMEDOUT && monitoring) busy=1;
            continue;
        }
        if(closing) break;
        full=details;
        pthread_mutex_unlock(&lock);
        scan(&t,record,&next,full);
        pthread_mutex_lock(&lock);
        clock_gettime(CLOCK_REALTIME,&deadline);
        deadline.tv_sec+=60;
        current=next;
        busy=queued && details;
        queued=0;
        if(closing) continue;
        pthread_mutex_unlock(&lock);
        if(host->refresh) host->refresh(host->ctx);
        pthread_mutex_lock(&lock);
    }
    pthread_mutex_unlock(&lock);
    return NULL;
}
static int start(const CicFwHostV1 *h,void **self)
{
    if(!h || h->abi_major!=CICFW_MODULE_ABI_MAJOR || !h->log) return -1;
    host=h;
    memset(samples,0,sizeof samples);
    details=queued=0;
    speed=-1;
    *self=&current;
    closing=monitoring=automatic=dirty=save_error=0;
    preference[0]=0;
    if(h->struct_size>=offsetof(CicFwHostV1,data_dir)+sizeof h->data_dir &&
       h->data_dir && *h->data_dir && strlen(h->data_dir)+16<sizeof preference)
        snprintf(preference,sizeof preference,"%s/monitor.cfg",h->data_dir);
    initialized=busy=0;
    memset(&current,0,sizeof current);
    current.lmv=current.clutch=current.fault_count=current.vtg.faults=-1;
    record("xDrive Diagnosis 0.6.0 read-only");
    return pthread_create(&thread,NULL,worker,NULL)?-1:0;
}
static void stop(void *p)
{
    (void)p;
    pthread_mutex_lock(&lock);
    closing=1;
    pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
    pthread_join(thread,NULL);
}
#include "screen.h"

static int choose(void *p,int row)
{
    (void)p;
    pthread_mutex_lock(&lock);
    if(details) {
        if(row==0) { details=0; queued=0; }
        else if(row==1 && !busy) { busy=1; pthread_cond_signal(&wake); }
    } else if(row==5 && !closing) {
        details=1;
        queued=busy;
        busy=1;
        pthread_cond_signal(&wake);
    } else if(initialized && !closing && (row==2 || row==3)) {
        if(row==3) {
            automatic=!automatic;
            dirty=1;
            monitoring=automatic;
        } else monitoring=!monitoring;
        if(monitoring) busy=1;
        pthread_cond_signal(&wake);
    }
    pthread_mutex_unlock(&lock);
    return CICFW_SEL_STAY;
}
static const CicFwDataModuleV1 api={
    {CICFW_MODULE_ABI_MAJOR,sizeof(CicFwDataModuleV1),start,stop,rows,choose,event},
    CICFW_DATA_SPEED|CICFW_DATA_PARKINGBRAKE|CICFW_DATA_SPEEDLOCK|CICFW_DATA_LANGUAGE
};
const CicFwModuleV1 *cicfw_module_query(void) { return &api.base; }
