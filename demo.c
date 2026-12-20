#include "cicfw/module.h"
#include <stdio.h>
#include <stddef.h>

typedef struct {
    const CicFwHostV1 *host;
    char path[512];
    int automatic, rwd, error;
    unsigned now, last_check, speed_time, checks;
    int checked, stopped, known, manual;
} Demo;
static Demo demo;

static int start(const CicFwHostV1 *h, void **self) {
    FILE *f;
    int n;
    if (!h || h->abi_major != CICFW_MODULE_ABI_MAJOR ||
        h->struct_size < offsetof(CicFwHostV1,data_dir)+sizeof(h->data_dir) ||
        !h->data_dir || !*h->data_dir) return -1;
    n = snprintf(demo.path,sizeof demo.path,"%s/xdrive-demo.cfg",h->data_dir);
    if (n < 0 || (size_t)n >= sizeof demo.path) return -1;
    demo.host=h;
    f=fopen(demo.path,"rb");
    demo.automatic=f && fgetc(f)=='1' && fgetc(f)==EOF && !ferror(f);
    if (f) fclose(f);
    demo.rwd=0;
    demo.now=demo.last_check=demo.speed_time=demo.checks=0;
    demo.manual=demo.checked=demo.stopped=0;
    demo.known=1;
    demo.error=0;
    *self=&demo;
    return 0;
}
/* PC simulator only. Time in seconds and simulated sensor samples. */
static void demo_speed(unsigned now, int speed) {
    demo.speed_time=now;
    demo.stopped=(speed==0);
}
static void demo_check(Demo *d) {
    if(!d->stopped || d->now-d->speed_time>2u) return;
    d->checks++;
    if(d->known && !d->rwd) d->rwd=1;
}
static void demo_tick(unsigned now) {
    demo.now=now;
    if(!(demo.automatic || demo.manual) || (demo.checked && now-demo.last_check<60u)) return;
    demo.checked=1;
    demo.last_check=now;
    demo_check(&demo);
}
static void stop(void *p) { (void)p; }
static int rows(void *p,char out[][CICFW_ROW_MAX],int max) {
    Demo *d=p;
    int i;
    const char *labels[]={
        d->rwd ? "DEMO | RWD simulado" : "DEMO | AWD simulado",
        "Activar xDrive", "Desactivar xDrive",
        d->automatic ? "[x] Auto cada 60 s" : "[ ] Auto cada 60 s",
        d->error ? "Error al guardar la preferencia" : "Sin conexion al vehiculo"
    };
    for(i=0;i<max && i<5;i++) snprintf(out[i],CICFW_ROW_MAX,"%s",labels[i]);
    return i;
}
static int choose(void *p,int row) {
    Demo *d=p;
    if(row==1) {
        d->manual=0;
        d->rwd=0;
    } else if(row==2) {
        d->manual=1;
        d->checked=0;
        demo_tick(d->now);
    }
    else if(row==3) {
        FILE *f=fopen(d->path,"wb");
        int ok=f && fputc(d->automatic?'0':'1',f)!=EOF;
        if(f && fclose(f)) ok=0;
        d->error=!ok;
        if(ok) { d->automatic=!d->automatic; if(!d->manual) d->checked=0; }
    }
    if(d->host->refresh) d->host->refresh(d->host->ctx);
    return CICFW_SEL_STAY;
}
static const CicFwModuleV1 api={
    CICFW_MODULE_ABI_MAJOR,sizeof(CicFwModuleV1),start,stop,rows,choose,NULL
};
const CicFwModuleV1 *cicfw_module_query(void) { return &api; }
