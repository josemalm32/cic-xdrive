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
    char list[32][CICFW_ROW_MAX];
    h.log=capture;h.refresh=refresh;h.parcel_bytes=read_sample;
    host=&h;
    assert(api.data_mask==(14|CICFW_DATA_LANGUAGE));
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
    choose(NULL,DISABLE);
    assert(!busy && monitoring && check_off && waiting_for_zero && !automatic);
    assert(event(NULL,2,231,"\0\0\0\1"));
    assert(!busy && !clear_job);
    assert(event(NULL,2,231,"\0\0\0\0"));
    assert(busy && !waiting_for_zero && !clear_job);
    choose(NULL,ENABLE);
    assert(check_on && !check_off && !monitoring);
    choose(NULL,AUTO);
    assert(automatic && monitoring && dirty && check_off);
    choose(NULL,FOLLOW);
    assert(!monitoring && automatic && !check_off);
    current.clutch=0x02;
    current.lmv=-1;
    assert(!strcmp(clutch_label(0x32,1),"Desactivado"));
    assert(event(NULL,2,231,"\0\0\0\0"));
    current.transfer_id=0x950;
    current.fault_count=3;
    assert(rows(NULL,list,32)==8 && !strcmp(list[1],"Velocidad: 0"));
    assert(strstr(list[FAULTS],"3") && !strstr(list[FAULTS],"DSC"));
    assert(!strcmp(list[VTG],"Datos VTG"));
    speed_time-=10;
    assert(rows(NULL,list,2)==2 && strstr(list[1],DASH));
    busy=0;
    choose(NULL,VTG);
    assert(details && busy && !monitoring && automatic);
    assert(event(NULL,CICFW_MOD_EV_BACK_POLICY,6,NULL)==CICFW_BACK_PROVIDED);
    put_value(&current.vtg,OIL_TEMP,82);
    assert(rows(NULL,list,32)>=18 && !strcmp(list[0],"Volver"));
    assert(strstr(list[7],"82"));
    assert(event(NULL,2,238,"\0\0\0\2"));
    assert(rows(NULL,list,32)>=18 && !strcmp(list[0],"Back"));
    assert(strstr(list[7],"Oil temperature"));
    busy=0;
    choose(NULL,1);
    assert(busy && !monitoring);
    choose(NULL,0);
    assert(!details && rows(NULL,list,32)==8 && !strcmp(list[VTG],"VTG details"));
    assert(event(NULL,2,238,"\0\0\0\4"));
    choose(NULL,FOLLOW);
    assert(rows(NULL,list,32)==8 && !strcmp(list[FOLLOW],"Detener seguimiento"));
    choose(NULL,VTG);
    assert(queued);
    choose(NULL,0);
    assert(!queued && !details);
    choose(NULL,FOLLOW);
    assert(!monitoring);
    choose(NULL,FAULTS);
    assert(fault_page && busy);
    busy=0;
    choose(NULL,2);
    assert(!confirm_clear && !clear_job);
    event(NULL,2,231,"\0\0\0\0");
    choose(NULL,2);
    assert(confirm_clear && !clear_job);
    choose(NULL,0);
    assert(!confirm_clear && !clear_job);
    choose(NULL,2);
    event(NULL,2,231,"\0\0\0\1");
    assert(!confirm_clear && !clear_job);
    event(NULL,2,231,"\0\0\0\0");
    choose(NULL,2);
    choose(NULL,2);
    assert(confirm_clear && !clear_job);
    assert(rows(NULL,list,32)==5 && strstr(list[4],"Confirmar"));
    choose(NULL,4);
    assert(clear_job && busy && result==CLEAR_WORKING);
    return 0;
}
