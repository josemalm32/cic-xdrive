/* VTG snapshots. A missing field is distinct from a measured zero. */
enum { CURRENT, ANGLE, MOTOR_TEMP, MOTOR_LOAD, OIL_TEMP, CLUTCH_LOAD,
       TARGET, ACTUAL, SPEED, RPM, VOLT_A, VOLT_B, TARGET_Q, ACTUAL_Q,
       ECU_STATE, PROTECTION, EMERGENCY, POSITION_UNKNOWN, CLUTCH_STAGE,
       MOTOR_STAGE, FIELD_COUNT };
typedef struct {
    unsigned valid;
    double value[FIELD_COUNT];
    int faults,stored;
    BdDtc codes[6];
} Vtg;

static void put_value(Vtg *v,int field,double value)
{
    v->valid|=1u<<field;
    v->value[field]=value;
}

static unsigned word(const unsigned char *b)
{
    return (unsigned)b[0]*256u+b[1];
}

static void decode_e(Vtg *v,unsigned id,const unsigned char *b,unsigned n)
{
    unsigned raw;
    int signed_raw;
    if(id>=4 && id<=7) {
        if(!n) return;
        if(id==4 || id==6) put_value(v,id-2,(int)b[0]-40);
        else if(b[0]<=100) put_value(v,id-2,b[0]);
        return;
    }
    if(n<2) return;
    raw=word(b);
    signed_raw=(int)raw-(raw>=32768?65536:0);
    switch(id) {
    case 2: put_value(v,CURRENT,signed_raw/10.0); break;
    case 3: put_value(v,ANGLE,signed_raw/16.0); break;
    case 8: case 9: put_value(v,id==8?TARGET:ACTUAL,raw*10u/256u); break;
    case 11: put_value(v,SPEED,signed_raw/64.0); break;
    case 12: put_value(v,RPM,raw/4u); break;
    case 13:
        put_value(v,VOLT_A,b[0]/8.0);
        put_value(v,VOLT_B,b[1]/8.0);
        break;
    }
}

static void decode_f(Vtg *v,unsigned id,const unsigned char *b,unsigned n)
{
    if(id==0 && n>=4) {
        put_value(v,VOLT_A,word(b)/512.0);
        put_value(v,VOLT_B,word(b+2)/512.0);
    } else if(id==2 && n==4) {
        put_value(v,TARGET_Q,b[2]);
        put_value(v,ECU_STATE,b[3]);
        if(b[2]==0x20) put_value(v,TARGET,(int)word(b)-2500);
    } else if(id==3 && n==3) {
        put_value(v,ACTUAL_Q,b[2]);
        if(b[2]==1) put_value(v,ACTUAL,(int)word(b)-2500);
    } else if(id==4 && n==2) {
        put_value(v,CLUTCH_STAGE,b[1]&3);
        put_value(v,MOTOR_STAGE,(b[1]>>2)&3);
        put_value(v,PROTECTION,(b[1]>>5)&1);
        put_value(v,POSITION_UNKNOWN,(b[1]>>6)&1);
        put_value(v,EMERGENCY,(b[1]>>7)&1);
    }
}
