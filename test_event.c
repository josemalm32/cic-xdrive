#include "module.c"
#include <assert.h>
void bd_moip_transport(BdTransport *t) { (void)t; }
static int logs,refreshes;
static void capture(void *ctx,const char *s){ (void)ctx;assert(*s);logs++; }
static void refresh(void *ctx){(void)ctx;refreshes++;}
static int read_sample(void *ctx,const void *parcel,unsigned char *buf,unsigned cap){
    (void)ctx;
    assert(cap>=4);
    memcpy(buf,parcel,4);
    return 4;
}
int main(void){
    CicFwHostV1 h={0};
    unsigned id;
    h.log=capture;h.refresh=refresh;h.parcel_bytes=read_sample;
    host=&h;
    assert(api.data_mask==14);
    for(id=231;id<=233;id++){
        assert(event(NULL,2,id,"ABCD"));
        assert(strstr(signals[id-231],"41424344"));
        assert(event(NULL,2,id,NULL));
        assert(strstr(signals[id-231],"sin formato"));
    }
    assert(!event(NULL,2,237,"ABCD"));
    assert(!event(NULL,1,231,"ABCD"));
    assert(logs==6 && refreshes==3);
    h.data_dir=".";
    strcpy(preference,"./monitor.cfg");
    assert(!load_auto() && !save_auto(1) && load_auto());
    initialized=1;
    choose(NULL,0);
    assert(busy && monitoring && !automatic);
    choose(NULL,0);
    assert(!monitoring);
    choose(NULL,1);
    assert(automatic && monitoring && dirty);
    choose(NULL,0);
    assert(!monitoring && automatic);
    return 0;
}
