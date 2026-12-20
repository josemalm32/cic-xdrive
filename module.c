#include "cicfw/module.h"
#include "scan.h"
#include "service.h"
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
static int fault_page,confirm_clear,clear_job,check_off,check_on;
static int fault_offset,waiting_for_zero;
static enum ClearResult result;
static enum LmvResult lmv_result;
static int e_state=-1;
enum { ENABLE=2, DISABLE, AUTO, FOLLOW, FAULTS, VTG };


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

static int stopped(time_t now)
{
    return speed==0 && now>=speed_time && now-speed_time<=3;
}

static int at_rest(void)
{
    int ready;
    pthread_mutex_lock(&lock);
    ready=!closing && stopped(time(NULL));
    pthread_mutex_unlock(&lock);
    return ready;
}

static int service_ready(void)
{
    int ready;
    pthread_mutex_lock(&lock);
    ready=!closing && !monitoring && !check_off && stopped(time(NULL));
    pthread_mutex_unlock(&lock);
    return ready;
}

static int report(const Snapshot *s)
{
    FILE *f;
    char path[580];
    int i,ok;
    if(!preference[0]) return 0;
#ifdef _WIN32
    if(mkdir(host->data_dir) && errno!=EEXIST) return 0;
#else
    if(mkdir(host->data_dir,0755) && errno!=EEXIST) return 0;
#endif
    snprintf(path,sizeof path,"%s/dsc-before-%lu.txt",host->data_dir,(unsigned long)time(NULL));
    f=fopen(path,"wb");
    if(!f) return 0;
    ok=fprintf(f,"DSC %s %04lX DTCs %d\n",s->uds?"UDS":"KWP",s->dsc_id,s->fault_count)>0;
    for(i=0;i<s->fault_count && ok;i++) {
        char line[64];
        snprintf(line,sizeof line,"DTC %06lX status %02X",s->faults[i].code,s->faults[i].status);
        host->log(host->ctx,line);
        ok=fprintf(f,"%s\n",line)>0;
    }
    return fclose(f)==0 && ok;
}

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
    if(kind==CICFW_MOD_EV_VISIBILITY && !id) {
        pthread_mutex_lock(&lock);
        confirm_clear=0;
        pthread_mutex_unlock(&lock);
        return 0;
    }
    if(kind==CICFW_MOD_EV_BACK_POLICY) return (details || fault_page)?CICFW_BACK_PROVIDED:0;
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
        if(value!=0 && confirm_clear) { confirm_clear=0; first=1; }
        if(value==0 && waiting_for_zero && check_off) {
            waiting_for_zero=0;
            busy=1;
            pthread_cond_signal(&wake);
        }
        speed=value;
        speed_time=now;
    }
    pthread_mutex_unlock(&lock);
    if(i<=3) host->log(host->ctx,line);
    if(first && host->refresh) host->refresh(host->ctx);
    return 1;
}

static void record(const char *text) { host->log(host->ctx,text); }

/* After a verified xDrive change: re-read the DSC fault list and clear it
 * (zero speed required, no confirmation, no report file; DTCs go to the log). */
static int log_faults(const Snapshot *s)
{
    int i;
    char line[64];
    for(i=0;i<s->fault_count;i++) {
        snprintf(line,sizeof line,"DTC %06lX status %02X",s->faults[i].code,s->faults[i].status);
        host->log(host->ctx,line);
    }
    return 1;
}

static enum ClearResult auto_clear(BdTransport *t,Snapshot *s)
{
    static Snapshot review;
    struct timespec pause={2,0};
    int ok;
    nanosleep(&pause,NULL);
    review=*s;
    if(t->open(t->ctx,1)) return CLEAR_FAILED;
    ok=read_faults(t,record,&review);
    t->close(t->ctx);
    if(!ok) return CLEAR_FAILED;
    if(review.fault_count<=0) { *s=review; return CLEAR_DONE; }
    return service_clear(t,record,&review,s,at_rest,log_faults);
}
static void *worker(void *unused)
{
    BdTransport t;
    Snapshot next;
    struct timespec deadline={0,0};
    int saved,rc,full,service,want,now;
    enum LmvResult lmv;
    enum ClearResult outcome;
    Snapshot review;
    int initial=load_auto();
    (void)unused;
    bd_moip_transport(&t);
    pthread_mutex_lock(&lock);
    check_off=monitoring=automatic=initial;
    waiting_for_zero=initial && !stopped(time(NULL));
    busy=busy || (initial && !waiting_for_zero);
    clock_gettime(CLOCK_REALTIME,&deadline);
    deadline.tv_sec+=60;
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
            if(!closing) {
                pthread_mutex_unlock(&lock);
                if(host->refresh) host->refresh(host->ctx);
                pthread_mutex_lock(&lock);
            }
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
                    confirm_clear=0;
                    pthread_mutex_unlock(&lock);
                    if(host->refresh) host->refresh(host->ctx);
                    pthread_mutex_lock(&lock);
                }
            } else if(!monitoring) pthread_cond_wait(&wake,&lock);
            else if(pthread_cond_timedwait(&wake,&lock,&deadline)==ETIMEDOUT && monitoring) {
                if(!check_off || stopped(time(NULL))) busy=1;
                else {
                    clock_gettime(CLOCK_REALTIME,&deadline);
                    deadline.tv_sec+=60;
                }
            }
            continue;
        }
        if(closing) break;
        full=details;
        service=clear_job;
        clear_job=0;
        if(service) review=current;
        want=service?-1:check_off?0:check_on?1:-1;
        pthread_mutex_unlock(&lock);
        outcome=CLEAR_NONE;
        lmv=LMV_NONE;
        now=-1;
        if(service) outcome=service_clear(&t,record,&review,&next,service_ready,report);
        else {
            scan(&t,record,&next,full);
            if(!next.uds && e_state>=0) next.lmv=e_state;
            if(want>=0 && lmv_supported(&next)) {
                if(next.lmv==want) lmv=LMV_SAME;
                else if(next.lmv==!want) lmv=lmv_write(&t,record,&next,want,at_rest,&now);
                if(lmv==LMV_OK || lmv==LMV_UNVERIFIED) next.lmv=now;
            } else if(want>=0 && dxc_supported(&next)) {
                if(e_state==want) lmv=LMV_SAME;
                else {
                    lmv=dxc_write(&t,record,&next,want,at_rest,&now);
                    if(lmv==LMV_OK) { e_state=now; next.lmv=now; }
                }
            } else if(want>=0) lmv=LMV_UNSUPPORTED;
            if(lmv==LMV_OK) { int keep=next.lmv; outcome=auto_clear(&t,&next); next.lmv=keep; }
        }
        pthread_mutex_lock(&lock);
        if(want>=0 && !service) {
            lmv_result=lmv;
            if(want==1) check_on=0;
        }
        clock_gettime(CLOCK_REALTIME,&deadline);
        deadline.tv_sec+=60;
        current=next;
        if(service || outcome!=CLEAR_NONE) result=outcome;
        if(fault_offset>=current.fault_count) fault_offset=0;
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
    check_on=check_off=fault_page=confirm_clear=clear_job=fault_offset=0;
    result=CLEAR_NONE;
    lmv_result=LMV_NONE;
    e_state=-1;
    speed=-1;
    *self=&current;
    closing=monitoring=automatic=dirty=save_error=0;
    preference[0]=0;
    if(h->struct_size>=offsetof(CicFwHostV1,data_dir)+sizeof h->data_dir &&
       h->data_dir && *h->data_dir && strlen(h->data_dir)+16<sizeof preference)
        snprintf(preference,sizeof preference,"%s/request.cfg",h->data_dir);
    initialized=busy=0;
    memset(&current,0,sizeof current);
    current.lmv=current.clutch=current.fault_count=current.vtg.faults=-1;
    record("xDrive Diagnosis 0.8.0 LMV write + manual DSC service");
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
    if(closing || result==CLEAR_WORKING) goto done;
    if(fault_page) {
        if(confirm_clear) {
            if(row==0 || row==4) confirm_clear=0;
            if(row==4 && !busy && stopped(time(NULL)) && !monitoring) {
                clear_job=busy=1;
                result=CLEAR_WORKING;
            }
        } else if(row==0) {
            fault_page=0;
            result=CLEAR_NONE;
        } else if(row==1 && !busy) {
            busy=1;
            result=CLEAR_NONE;
        } else if(row==2 && !busy && !monitoring && current.fault_count>0 &&
                  current.fault_count<=128 && stopped(time(NULL))) {
            confirm_clear=1;
        } else if(row==4 && current.fault_count>12) {
            fault_offset+=12;
            if(fault_offset>=current.fault_count) fault_offset=0;
        }
    } else if(details) {
        if(row==0) { details=0; queued=0; }
        else if(row==1 && !busy) busy=1;
    } else if(row==VTG) {
        details=1;
        queued=busy;
        busy=1;
    } else if(row==FAULTS) {
        fault_page=1;
        fault_offset=0;
        result=CLEAR_NONE;
        busy=1;
    } else if(initialized) {
        switch(row) {
        case ENABLE:
            lmv_result=LMV_NONE;
            check_on=1;
            check_off=monitoring=0;
            busy=1;
            break;
        case AUTO:
            automatic=!automatic;
            dirty=1;
            if(!automatic) { check_on=check_off=monitoring=0; break; }
            /* fall through */
        case DISABLE:
            lmv_result=LMV_NONE;
            check_on=0;
            check_off=monitoring=1;
            waiting_for_zero=!stopped(time(NULL));
            if(!waiting_for_zero) busy=1;
            break;
        case FOLLOW:
            check_on=check_off=0;
            monitoring=!monitoring;
            if(monitoring) busy=1;
            break;
        }
    }
    pthread_cond_signal(&wake);
done:
    pthread_mutex_unlock(&lock);
    return CICFW_SEL_STAY;
}
static const CicFwDataModuleV1 api={
    {CICFW_MODULE_ABI_MAJOR,sizeof(CicFwDataModuleV1),start,stop,rows,choose,event},
    CICFW_DATA_SPEED|CICFW_DATA_PARKINGBRAKE|CICFW_DATA_SPEEDLOCK|CICFW_DATA_LANGUAGE
};
const CicFwModuleV1 *cicfw_module_query(void) { return &api.base; }
