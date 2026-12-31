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
static int e_state=-1;
static int again;                   /* a button was pressed while the worker was busy */
static int from_auto;               /* the pending disable comes from the preference */
static int forced;                  /* E series: a disable was sent without a confirmation */
static int confirm_bench,bench_ok;  /* LMV_84 question, and its answer for one write */
static int attempts;
static enum LmvResult notice;
#define MAX_ATTEMPTS 3
enum { TOGGLE=2, AUTO, FAULTS, VTG };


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
static int details,queued,hidden,spanish=1;
static time_t torque_due;
static int speed=-1;                /* tenths of km/h, -1 = unknown */
static int speedlock=-1,moving_logged;
static time_t speed_time;

/* Speedlock is a veto only: with it set, a zero speed is not trusted. */
static int stopped(time_t now)
{
    return speed==0 && speedlock!=1 && now>=speed_time && now-speed_time<=3;
}

static int at_rest(void)
{
    int ready;
    pthread_mutex_lock(&lock);
    ready=!closing && stopped(time(NULL));
    pthread_mutex_unlock(&lock);
    return ready;
}

/* The 60 s scan runs only while xDrive is disabled or a change is wanted. */
static void refresh_monitoring(void)
{
    monitoring=check_off || check_on || automatic || current.lmv==0;
}

static int service_ready(void)
{
    int ready;
    pthread_mutex_lock(&lock);
    ready=!closing && stopped(time(NULL));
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

/* The CIC sends the model id (4 bytes) followed by the value (4 bytes) in tenths
 * of km/h: vehicle.speed is the raw CCarSpeed, which HmiMain compares with km/h * 10. */
static int speed_value(const unsigned char *buf,int n)
{
    if(n!=4 && n!=6 && n!=8) return -1;
    if(n==8 && (buf[0] || buf[1] || buf[2] || buf[3]!=231)) return -1;
    buf+=n-4;
    if(buf[0] || buf[1]) return -1;
    return (buf[2]*256+buf[3]<=4000)?buf[2]*256+buf[3]:-1;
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
    if(kind==CICFW_MOD_EV_VISIBILITY) {
        pthread_mutex_lock(&lock);
        hidden=!id;
        if(hidden) confirm_clear=confirm_bench=0;
        pthread_cond_signal(&wake);
        pthread_mutex_unlock(&lock);
        return 0;
    }
    if(kind==CICFW_MOD_EV_BACK_POLICY) return (details || fault_page || confirm_bench)?CICFW_BACK_PROVIDED:0;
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
        if(value!=0 && (confirm_clear || confirm_bench)) { confirm_clear=confirm_bench=0; first=1; }
        if(value!=0 && !moving_logged) { moving_logged=1; i=1; }
        if(value==0 && speedlock!=1 && waiting_for_zero && (check_off || check_on)) {
            waiting_for_zero=0;
            busy=1;
            pthread_cond_signal(&wake);
        }
        speed=value;
        speed_time=now;
    } else if(index==2 && n==5 && !buf[0] && !buf[1] && !buf[2] && buf[3]==233 && buf[4]<=1) {
        first=first || speedlock!=buf[4];
        speedlock=buf[4];
        if(speedlock==1) confirm_clear=confirm_bench=0;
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

static const char *speed_text(char *out,size_t size,int tenths)
{
    if(tenths<=0) snprintf(out,size,"%d",tenths);
    else snprintf(out,size,"%d.%d",tenths/10,tenths%10);
    return out;
}

/* One torque reading in its own session, with a summary line in the log.
 * The raw replies are logged as well. Returns 0 if the car was not reached. */
static int torque_sample(BdTransport *t,Snapshot *s,const char *when)
{
    char line[160],target[16]="-",actual[16]="-",at[24];
    int tenths;
    if(!torque_known(s->transfer_id)) return 0;
    if(t->open(t->ctx,0)) return 0;
    read_torque(t,record,s);
    t->close(t->ctx);
    if(s->vtg.valid&(1u<<TARGET)) snprintf(target,sizeof target,"%.0f",s->vtg.value[TARGET]);
    if(s->vtg.valid&(1u<<ACTUAL)) snprintf(actual,sizeof actual,"%.0f",s->vtg.value[ACTUAL]);
    pthread_mutex_lock(&lock);
    tenths=speed;
    pthread_mutex_unlock(&lock);
    snprintf(line,sizeof line,"Torque %s: VTG=%lX xDrive=%s target=%s actual=%s clutch=%02X speed=%s",
             when,s->transfer_id,s->lmv==0?"off":s->lmv==1?"on":"unknown",target,actual,
             s->clutch<0?0xff:(unsigned)s->clutch,speed_text(at,sizeof at,tenths));
    record(line);
    return 1;
}

/* Called with the lock after an attempt. A request ends when the controller has
 * answered it; without an answer it is tried again, MAX_ATTEMPTS times in all. */
static void settle(int want,enum LmvResult r,const Snapshot *s,int allowed)
{
    int done=r==LMV_OK || r==LMV_SAME;
    if(!s->uds && !want && (r==LMV_UNVERIFIED || r==LMV_FAILED)) forced=1;
    if(want && r!=LMV_STOPPED) forced=0;
    if(want?!check_on:!check_off) return;       /* cancelled meanwhile */
    if(r==LMV_STOPPED) {
        /* A confirmed change is for now, not for the next traffic light. */
        if(needs_confirmation(s) && !want) { check_off=0; notice=r; }
        return;
    }
    if(needs_confirmation(s) && switchable(s) && !want && !allowed) {
        check_off=0;
        confirm_bench=!from_auto && !hidden && !details && !fault_page && stopped(time(NULL));
        return;
    }
    notice=done?LMV_NONE:r;
    if(done) {
        attempts=0;
        if(want) check_on=0;
        else if(needs_confirmation(s)) check_off=0;
        return;                                 /* otherwise the disable is kept up */
    }
    ++attempts;
    if(r==LMV_UNSUPPORTED || attempts>=MAX_ATTEMPTS ||
       ((want || !from_auto) && r!=LMV_FAILED)) {
        check_on=check_off=attempts=0;
    }
}

static void ask(int on,int preference_set)
{
    check_on=on;
    check_off=!on;
    from_auto=preference_set;
    attempts=0;
    notice=LMV_NONE;
    waiting_for_zero=!stopped(time(NULL));
    again=busy;
    busy=1;
}

static void *worker(void *unused)
{
    BdTransport t;
    Snapshot next;
    struct timespec deadline={0,0};
    int saved,rc,full,service,want,now,allowed;
    enum LmvResult lmv;
    enum ClearResult outcome;
    Snapshot review;
    int initial=load_auto(),no_bench=0;
    (void)unused;
    bd_moip_transport(&t);
    pthread_mutex_lock(&lock);
    check_off=automatic=from_auto=initial;
    refresh_monitoring();
    waiting_for_zero=initial && !stopped(time(NULL));
    busy=1;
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
        if(!closing && !busy && details && !hidden && torque_known(current.transfer_id)) {
            /* The open VTG page follows the torque, also while driving. */
            time_t clock=time(NULL);
            struct timespec due;
            if(monitoring && clock>=deadline.tv_sec) {
                if(!(check_off || check_on) || stopped(clock)) { busy=1; continue; }
                deadline.tv_sec=clock+60;
            }
            if(torque_due>clock+30) torque_due=clock;
            if(clock<torque_due) {
                due.tv_sec=torque_due;
                due.tv_nsec=0;
                pthread_cond_timedwait(&wake,&lock,&due);
                continue;
            }
            next=current;
            pthread_mutex_unlock(&lock);
            full=torque_sample(&t,&next,"live");
            pthread_mutex_lock(&lock);
            if(full) current=next;
            torque_due=time(NULL)+(full?3:30);
            if(!closing) {
                pthread_mutex_unlock(&lock);
                if(host->refresh) host->refresh(host->ctx);
                pthread_mutex_lock(&lock);
            }
            continue;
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
                if(!(check_off || check_on) || stopped(time(NULL))) busy=1;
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
        allowed=bench_ok;
        bench_ok=again=0;
        pthread_mutex_unlock(&lock);
        outcome=CLEAR_NONE;
        lmv=LMV_NONE;
        now=-1;
        if(service) outcome=service_clear(&t,record,&review,&next,service_ready,report);
        else {
            scan(&t,record,&next,full);
            /* A later scan without an answer does not bring the bench mode back. */
            if(next.bench_refused) no_bench=1;
            else if(next.transfer_id==0x1230) {
                if(next.lmv>=0) no_bench=0;
                next.bench_refused=no_bench;
            }
            if(dxc_supported(&next) && e_state>=0) next.lmv=e_state;
            if(want>=0 && next.lmv!=want && at_rest() && switchable(&next) &&
               (want==1 || allowed || !needs_confirmation(&next)))
                torque_sample(&t,&next,"before");
            if(want>=0 && lmv_supported(&next)) {
                if(next.lmv==want) lmv=LMV_SAME;
                else if(next.lmv==!want) lmv=lmv_write(&t,record,&next,want,at_rest,&now);
                else lmv=LMV_FAILED;
                if(lmv==LMV_OK || lmv==LMV_UNVERIFIED) next.lmv=now;
            } else if(want>=0 && bench_supported(&next)) {
                if(want==1 || allowed) {
                    lmv=bench_write(&t,record,&next,want,at_rest,&now);
                    next.lmv=now;
                }
            } else if(want>=0 && dxc_supported(&next)) {
                if(e_state==want) lmv=LMV_SAME;
                else if(want==1 || allowed || !needs_confirmation(&next)) {
                    lmv=dxc_write(&t,record,&next,want,at_rest,&now);
                    if(lmv==LMV_OK || now>=0) { e_state=now; next.lmv=now; }
                }
            } else if(want>=0) lmv=next.dsc_id?LMV_UNSUPPORTED:LMV_FAILED;
            if(lmv==LMV_STOPPED) record("xDrive write deferred: no recent zero speed");
            if(lmv==LMV_OK && !needs_confirmation(&next)) { int keep=next.lmv; outcome=auto_clear(&t,&next); next.lmv=keep; }
            if(lmv==LMV_OK || lmv==LMV_UNVERIFIED) torque_sample(&t,&next,"after");
        }
        pthread_mutex_lock(&lock);
        if(want>=0) settle(want,lmv,&next,allowed);
        clock_gettime(CLOCK_REALTIME,&deadline);
        deadline.tv_sec+=60;
        current=next;
        refresh_monitoring();
        if(service || outcome!=CLEAR_NONE) result=outcome;
        if(fault_offset>=current.fault_count) fault_offset=0;
        busy=(queued && details) || again;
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
    details=queued=hidden=0;
    torque_due=0;
    check_on=check_off=fault_page=confirm_clear=clear_job=fault_offset=0;
    result=CLEAR_NONE;
    again=from_auto=forced=confirm_bench=bench_ok=attempts=0;
    notice=LMV_NONE;
    e_state=-1;
    speed=speedlock=-1;
    moving_logged=0;
    *self=&current;
    closing=monitoring=automatic=dirty=save_error=0;
    preference[0]=0;
    if(h->struct_size>=offsetof(CicFwHostV1,data_dir)+sizeof h->data_dir &&
       h->data_dir && *h->data_dir && strlen(h->data_dir)+16<sizeof preference)
        snprintf(preference,sizeof preference,"%s/request.cfg",h->data_dir);
    initialized=busy=0;
    memset(&current,0,sizeof current);
    current.lmv=current.clutch=current.fault_count=current.vtg.faults=-1;
    record("xDrive Diagnosis 0.8.7 LMV write + manual DSC service");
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
    if(confirm_bench) {
        if(row==0) confirm_bench=0;
        else if(row==4 && stopped(time(NULL))) {
            confirm_bench=0;
            bench_ok=1;
            ask(0,0);
        }
    } else if(fault_page) {
        if(confirm_clear) {
            if(row==0 || row==4) confirm_clear=0;
            if(row==4 && !busy && stopped(time(NULL))) {
                clear_job=busy=1;
                result=CLEAR_WORKING;
            }
        } else if(row==0) {
            fault_page=0;
            result=CLEAR_NONE;
        } else if(row==1 && !busy) {
            busy=1;
            result=CLEAR_NONE;
        } else if(row==2 && !busy && current.fault_count>0 &&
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
        case TOGGLE:
            switch(toggle_action()) {
            case DO_CANCEL: check_on=check_off=bench_ok=attempts=0; break;
            case DO_ENABLE: ask(1,0); break;
            case DO_DISABLE:
                if(!needs_confirmation(&current)) ask(0,0);
                else if(stopped(time(NULL))) { confirm_bench=1; notice=LMV_NONE; }
                else notice=LMV_STOPPED;
                break;
            case DO_NOTHING: break;
            }
            break;
        case AUTO:
            if(!automatic && !auto_allowed(&current)) break;
            automatic=!automatic;
            dirty=1;
            if(automatic) ask(0,1);
            break;
        }
    }
    refresh_monitoring();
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
