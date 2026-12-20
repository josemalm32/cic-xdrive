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
static char signals[3][64];
static const char *names[]={"Velocidad","Freno estacion.","Speedlock"};
static unsigned samples[3];

static int32_t event(void *self,uint32_t kind,uint32_t id,const void *parcel)
{
    unsigned char buf[12];
    unsigned index;
    int n,i,pos,first;
    char line[64];
    (void)self;
    if(kind!=CICFW_MOD_EV_DATA_UPDATE || id<231 || id>233) return 0;
    index=id-231;
    n=parcel && host->parcel_bytes ? host->parcel_bytes(host->ctx,parcel,buf,sizeof buf) : -1;
    pos=snprintf(line,sizeof line,"%s HMI: ",names[index]);
    if(n<=0 || n>(int)sizeof buf) snprintf(line+pos,sizeof line-pos,"sin formato valido (%d)",n);
    else for(i=0;i<n;i++) pos+=sprintf(line+pos,"%02X",buf[i]);
    pthread_mutex_lock(&lock);
    first=samples[index]==0;
    if(samples[index]<4) ++samples[index];
    i=samples[index];
    strcpy(signals[index],line);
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
    int saved,rc;
    int initial=load_auto();
    (void)unused;
    bd_moip_transport(&t);
    pthread_mutex_lock(&lock);
    monitoring=automatic=busy=initial;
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
            if(!monitoring) pthread_cond_wait(&wake,&lock);
            else if(pthread_cond_timedwait(&wake,&lock,&deadline)==ETIMEDOUT && monitoring) busy=1;
            continue;
        }
        if(closing) break;
        pthread_mutex_unlock(&lock);
        scan(&t,record,&next);
        pthread_mutex_lock(&lock);
        clock_gettime(CLOCK_REALTIME,&deadline);
        deadline.tv_sec+=60;
        current=next;
        busy=0;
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
    int i;
    if(!h || h->abi_major!=CICFW_MODULE_ABI_MAJOR || !h->log) return -1;
    host=h;
    memset(samples,0,sizeof samples);
    for(i=0;i<3;i++) snprintf(signals[i],64,"%s HMI: sin datos",names[i]);
    *self=&current;
    closing=monitoring=automatic=dirty=save_error=0;
    preference[0]=0;
    if(h->struct_size>=offsetof(CicFwHostV1,data_dir)+sizeof h->data_dir &&
       h->data_dir && *h->data_dir && strlen(h->data_dir)+16<sizeof preference)
        snprintf(preference,sizeof preference,"%s/monitor.cfg",h->data_dir);
    initialized=busy=0;
    memset(&current,0,sizeof current);
    strcpy(current.dsc,"DSC pendiente de lectura");
    record("xDrive Diagnosis 0.4.0 read-only");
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
static int rows(void *p,char out[][CICFW_ROW_MAX],int max)
{
    int i;
    const char *labels[]={NULL,NULL,current.dsc,current.transfer,
                          current.state,current.faults,signals[0],signals[1],signals[2],"Solo lectura"};
    (void)p;
    pthread_mutex_lock(&lock);
    labels[0]=monitoring?"Detener seguimiento":"Leer ahora y repetir cada minuto";
    labels[1]=automatic?"[x] Leer al arrancar y cada minuto":"[ ] Leer al arrancar y cada minuto";
    if(save_error) labels[9]="Error al guardar preferencia";
    if(!initialized) labels[0]="Cargando preferencias...";
    if(busy) labels[2]="Leyendo DSC y transfer...";
    for(i=0;i<max && i<10;i++) snprintf(out[i],CICFW_ROW_MAX,"%s",labels[i]);
    pthread_mutex_unlock(&lock);
    return i;
}
static int choose(void *p,int row)
{
    (void)p;
    pthread_mutex_lock(&lock);
    if(initialized && !closing && (row==0 || row==1)) {
        if(row==1) {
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
    CICFW_DATA_SPEED|CICFW_DATA_PARKINGBRAKE|CICFW_DATA_SPEEDLOCK
};
const CicFwModuleV1 *cicfw_module_query(void) { return &api.base; }
