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
    char list[7][CICFW_ROW_MAX];
    h.log=capture;h.refresh=refresh;h.parcel_bytes=read_sample;
    host=&h;
    assert(api.data_mask==14);
    for(id=231;id<=233;id++){
        assert(event(NULL,2,id,"ABCD"));
        assert(speed==-1);
        assert(event(NULL,2,id,NULL));
        assert(speed==-1);
    }
    assert(!event(NULL,2,237,"ABCD"));
    assert(!event(NULL,1,231,"ABCD"));
    assert(logs==6 && refreshes>=3);
    h.data_dir=".";
    strcpy(preference,"./monitor.cfg");
    assert(!load_auto() && !save_auto(1) && load_auto());
    initialized=1;
    choose(NULL,2);
    assert(busy && monitoring && !automatic);
    choose(NULL,2);
    assert(!monitoring);
    choose(NULL,3);
    assert(automatic && monitoring && dirty);
    choose(NULL,2);
    assert(!monitoring && automatic);
    current.clutch=0x02;
    current.lmv=-1;
    clutch_status(current.state,2);
    assert(event(NULL,2,231,"\0\0\0\0"));
    assert(rows(NULL,list,7)==7 && strstr(list[1],"Velocidad HMI: 0"));
    assert(strstr(list[4],"Lista / Sin error") && !strstr(list[4],"0x"));
    speed_time-=10;
    assert(rows(NULL,list,2)==2 && strstr(list[1],"sin datos"));
    choose(NULL,6);
    choose(NULL,3);
    choose(NULL,4);
    assert(rows(NULL,list,7)==7 && strstr(list[0],"DEMO") && strstr(list[0],"desactivado"));
    assert(strstr(list[4],"[x]") && !monitoring && automatic);
    choose(NULL,2);
    assert(!preview_off);
    choose(NULL,6);
    assert(!preview && !preview_auto);
    return 0;
}
