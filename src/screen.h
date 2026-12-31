/* All strings are rendered from the current snapshot when the CIC changes language. */
#define T(es,en) (spanish?(es):(en))
#define DASH "\xe2\x80\x94"
static const char *clutch_label(int value,int fault)
{
    static const char *es[]={"Sin estado","Iniciando","Listo","Calibrando",
      "Fallo con posición conocida","Fallo sin posición","Sin datos","Inválido",
      "Sin error","Desactivado temporalmente","Emergencia","Desactivado",
      "Control autónomo","Error de precisión","Sin datos","Inválido"};
    static const char *en[]={"Unknown","Starting","Ready","Calibrating",
      "Fault, position known","Fault, position unknown","Unknown","Invalid",
      "No fault","Temporarily disabled","Emergency mode","Disabled",
      "Independent control","Position error","Unknown","Invalid"};
    int code=fault?value>>4:value&15;
    if(value<0) return DASH;
    if(code>7) code=6;
    if(fault) code+=8;
    return spanish?es[code]:en[code];
}

static const char *drive_label(void)
{
    if(current.lmv==1) return T("Activado","Enabled");
    if(current.lmv==0) return T("Desactivado","Disabled");
    if(current.clutch>=0) return clutch_label(current.clutch,current.clutch>=16);
    return busy?T("Consultando...","Reading..."):DASH;
}

enum Toggle { DO_DISABLE, DO_ENABLE, DO_CANCEL, DO_NOTHING };

/* The button follows the state of the car, not the last request. */
static enum Toggle toggle_action(void)
{
    if(check_on || (check_off && current.lmv!=0)) return DO_CANCEL;
    if(current.dsc_id && !switchable(&current)) return DO_NOTHING;
    return current.lmv==0 || (forced && current.lmv!=1) ? DO_ENABLE : DO_DISABLE;
}

static const char *toggle_label(void)
{
    switch(toggle_action()) {
    case DO_ENABLE: return T("Activar xDrive","Enable xDrive");
    case DO_CANCEL: return T("Cancelar cambio","Cancel change");
    case DO_NOTHING: return T("Cambio no disponible en este coche","Switching unavailable on this car");
    default: return T("Desactivar xDrive","Disable xDrive");
    }
}

static const char *service_label(void)
{
    switch(result) {
    case CLEAR_WORKING: return T("Verificando y borrando...","Checking and clearing...");
    case CLEAR_CHANGED: return T("Datos distintos. Revisa la lista","Data changed. Review the list");
    case CLEAR_STOPPED: return T("Cancelado: comprobar velocidad","Cancelled: check speed");
    case CLEAR_FAILED: return T("No se pudo completar","Request failed");
    case CLEAR_UNVERIFIED: return T("Sin verificar. Actualiza la lista","Unverified. Refresh the list");
    case CLEAR_DONE: return T("Borrado verificado","Clear verified");
    case CLEAR_REMAINING: return T("Quedan averías","Faults remain");
    case CLEAR_NO_REPORT: return T("No se pudo guardar la copia","Backup failed");
    default: return "";
    }
}

static int rows(void *p,char out[][CICFW_ROW_MAX],int max)
{
    int n=0,i;
    char at[24];
    unsigned long id;
    const Vtg *v=&current.vtg;
    time_t now=time(NULL);
    (void)p;
    pthread_mutex_lock(&lock);
#define ROW(...) do { if(n<max) snprintf(out[n++],CICFW_ROW_MAX,__VA_ARGS__); } while(0)
#define FIELD(k,label,fmt) do { if(v->valid&(1u<<(k))) { ROW("%s: " fmt,label,v->value[k]); } else { ROW("%s: " DASH,label); } } while(0)
#define FLAG(k,label) ROW("%s: %s",label,!(v->valid&(1u<<(k)))?DASH:(v->value[k]?T("Sí","Yes"):"No"))
    if(confirm_bench) {
        ROW("%s",T("Cancelar","Cancel"));
        if(dxc_lmv84(&current)) {
            ROW("%s",T("El DSC abre el embrague","The DSC opens the clutch"));
            ROW("%s",T("Avisos de ABS, DSC y freno","ABS, DSC and brake warnings"));
        } else {
            ROW("%s",T("Modo banco de pruebas de la caja","Test bench mode of the VTG"));
            ROW("%s",T("Función de taller, sin probar","Workshop function, untested"));
        }
        ROW("%s",T("Solo en recinto cerrado","Closed area only"));
        ROW("%s",T("Confirmar y abrir embrague","Confirm and open the clutch"));
    } else if(confirm_clear) {
        ROW("%s",T("Cancelar","Cancel"));
        ROW("%s",T("Borrar todas las averías del DSC","Clear the entire DSC fault memory"));
        ROW("%s",T("Vehículo parado y motor apagado","Park vehicle and switch off engine"));
        ROW("%s",T("Contacto dado","Keep ignition on"));
        ROW("%s",T("Confirmar borrado","Confirm clear"));
    } else if(fault_page) {
        ROW("%s",T("Volver","Back"));
        ROW("%s",busy?T("Leyendo...","Reading..."):T("Actualizar","Refresh"));
        if(busy || current.fault_count<=0) ROW("%s",T("Borrado no disponible","Clear unavailable"));
        else if(!stopped(now)) ROW("%s",T("Se requiere velocidad cero","Zero speed required"));
        else ROW("%s",T("Borrar averías del DSC...","Clear DSC faults..."));
        if(result!=CLEAR_NONE) ROW("%s",service_label());
        else if(current.fault_count<0) ROW("DSC: " DASH);
        else ROW("DSC: %d",current.fault_count);
        if(current.fault_count>12)
            ROW("%s (%d/%d)",T("Página siguiente","Next page"),1+fault_offset/12,(current.fault_count+11)/12);
        for(i=fault_offset;i<current.fault_count && i<fault_offset+12 && i<128;i++)
            ROW("DTC %04lX   %s %02X",current.faults[i].code,T("Estado","Status"),current.faults[i].status);
    } else if(!details) {
        ROW("xDrive: %s",drive_label());
        if(speed<0 || now<speed_time || now-speed_time>3)
            ROW("%s: " DASH,T("Velocidad","Speed"));
        else ROW("%s: %s km/h",T("Velocidad","Speed"),speed_text(at,sizeof at,speed));
        ROW("%s",toggle_label());
        if(!automatic && !auto_allowed(&current))
            ROW("%s",T("Al arrancar: no disponible","At startup: unavailable"));
        else ROW("[%c] %s",automatic?'x':' ',T("Desactivar al arrancar","Disable at startup"));
        if(current.fault_count<0) ROW("%s: " DASH,T("Averías","Faults"));
        else ROW("%s: %d",T("Averías","Faults"),current.fault_count);
        ROW("%s",T("Datos VTG","VTG details"));
        if((check_off || check_on) && !stopped(now)) ROW("%s",T("Esperando velocidad cero","Waiting for zero speed"));
        else if(notice==LMV_REJECTED) ROW("%s (%02X)",T("Rechazado por el coche","Rejected by the car"),last_nrc);
        else if(notice==LMV_UNVERIFIED) ROW("%s",T("Cambio sin confirmar","Change not confirmed"));
        else if(notice==LMV_FAILED) ROW("%s",T("Sin respuesta","No answer"));
        else if(notice==LMV_STOPPED) ROW("%s",T("Se requiere velocidad cero","Zero speed required"));
        if(save_error) ROW("%s",T("Error al guardar","Save failed"));
    } else {
        ROW("%s",T("Volver","Back"));
        ROW("%s",busy?T("Actualizando...","Refreshing..."):T("Actualizar","Refresh"));
        id=current.transfer_id;
        if(!id) ROW("VTG: " DASH);
        else ROW("VTG: %s %04lX",id==0x950?"VGSG90":id==0xd60?"VGSG70":id==0x1230?"LMV_84":id==0xf1480?"LMV_01":"",id);
        if(current.dsc_id) ROW("DSC: %04lX",current.dsc_id);
        if(id==0x950 || id==0xd60 || id==0x1230) {
            ROW("%s: %s",T("Embrague","Clutch"),clutch_label(current.clutch,0));
            ROW("%s: %s",T("Control","Control"),clutch_label(current.clutch,1));
        }
        if(id==0x1230) {
            FIELD(TARGET,T("Par solicitado","Requested torque"),"%.0f Nm");
            FIELD(ACTUAL,T("Par real","Actual torque"),"%.0f Nm");
        }
        if(id==0x950 || id==0xd60 || id==0xf1480) {
            FIELD(TARGET,T("Par solicitado","Requested torque"),"%.0f Nm");
            FIELD(ACTUAL,T("Par real","Actual torque"),"%.0f Nm");
            if(id==0xf1480) {
                FIELD(TARGET_Q,T("Calidad de consigna","Target qualifier"),"%.0f");
                FIELD(ACTUAL_Q,T("Calidad de par","Torque qualifier"),"%.0f");
                FIELD(ECU_STATE,T("Estado de unidad","ECU state"),"%.0f");
                FLAG(PROTECTION,T("Protección","Protection"));
                FLAG(EMERGENCY,T("Emergencia","Emergency mode"));
                FLAG(POSITION_UNKNOWN,T("Posición desconocida","Position unknown"));
                FIELD(CLUTCH_STAGE,T("Nivel de embrague","Clutch stage"),"%.0f");
                FIELD(MOTOR_STAGE,T("Nivel de actuador","Actuator stage"),"%.0f");
            } else {
                FIELD(OIL_TEMP,T("Temperatura del aceite","Oil temperature"),"%.0f °C");
                FIELD(MOTOR_TEMP,T("Temperatura del actuador","Actuator temperature"),"%.0f °C");
                FIELD(CLUTCH_LOAD,T("Carga térmica del embrague","Clutch thermal load"),"%.0f %%");
                FIELD(MOTOR_LOAD,T("Carga térmica del actuador","Actuator thermal load"),"%.0f %%");
                FIELD(CURRENT,T("Corriente del actuador","Actuator current"),"%.1f A");
                FIELD(ANGLE,T("Posición del actuador","Actuator position"),"%.2f°");
                FIELD(SPEED,T("Velocidad VTG","VTG speed"),"%.1f km/h");
                FIELD(RPM,T("Motor","Engine"),"%.0f rpm");
            }
            FIELD(VOLT_A,"KL30","%.2f V");
            FIELD(VOLT_B,id==0xf1480?"KL30B":"KL30g","%.2f V");
        }
        if(v->faults<0) ROW("%s VTG: " DASH,T("Averías","Faults"));
        else ROW("%s VTG: %d",T("Averías","Faults"),v->faults);
        for(i=0;i<v->stored;i++) ROW("DTC %04lX   %s %02X",v->codes[i].code,T("Estado","Status"),v->codes[i].status);
    }
#undef ROW
#undef FIELD
#undef FLAG
    pthread_mutex_unlock(&lock);
    return n;
}
