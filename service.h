/* A clear is an explicit, one-shot service operation on the DSC alone.
 * The polling loop never submits this job. */
enum ClearResult {
    CLEAR_NONE, CLEAR_WORKING, CLEAR_CHANGED, CLEAR_STOPPED, CLEAR_FAILED,
    CLEAR_UNVERIFIED, CLEAR_DONE, CLEAR_REMAINING, CLEAR_NO_REPORT
};

static int same_faults(const Snapshot *review, const Snapshot *fresh)
{
    int i;
    if(!review->dsc_id || review->dsc_id!=fresh->dsc_id || review->uds!=fresh->uds ||
       review->fault_count<=0 || review->fault_count>128 ||
       review->fault_count!=fresh->fault_count) return 0;
    for(i=0;i<review->fault_count;i++)
        if(review->faults[i].code!=fresh->faults[i].code ||
           review->faults[i].status!=fresh->faults[i].status) return 0;
    return 1;
}

static int read_faults(BdTransport *t,Logger log,Snapshot *s)
{
    unsigned char r[512];
    unsigned total=0;
    int count,n;
    s->fault_count=-1;
    n=request(t,log,0x29,s->uds?BD_REQ_UDS_DTC:BD_REQ_KWP_DTC,s->uds?3:4,r);
    count=s->uds?bd_dtc_uds(r,n,s->faults,128,&total):bd_dtc_kwp(r,n,s->faults,128,&total);
    if(count<0 || total!=(unsigned)count) return 0;
    s->fault_count=count;
    return 1;
}

static enum ClearResult service_clear(BdTransport *t,Logger log,const Snapshot *review,
    Snapshot *fresh,int (*stationary)(void),int (*backup)(const Snapshot *))
{
    unsigned char reply[512];
    unsigned size=0,nrc=0;
    int rc;
    enum ClearResult result=CLEAR_FAILED;
    *fresh=*review;
    if(!stationary()) return CLEAR_STOPPED;
    if(t->open(t->ctx,1)) return CLEAR_FAILED;
    if(identify(t,log,0x29,review->uds)!=review->dsc_id) {
        fresh->fault_count=-1;
        result=CLEAR_CHANGED;
        goto out;
    }
    if(!read_faults(t,log,fresh)) goto out;
    if(!same_faults(review,fresh)) { result=CLEAR_CHANGED; goto out; }
    if(!backup(fresh)) { result=CLEAR_NO_REPORT; goto out; }
    if(!stationary()) { result=CLEAR_STOPPED; goto out; }
    log("DSC manual clear confirmed");
    rc=t->query(t->ctx,0x29,review->uds?BD_REQ_UDS_CLEAR:BD_REQ_KWP_CLEAR,
                review->uds?4:3,reply,&size,&nrc,5000);
    if(!read_faults(t,log,fresh)) result=CLEAR_UNVERIFIED;
    else if(!rc && size && reply[0]==0x54)
        result=fresh->fault_count ? CLEAR_REMAINING : CLEAR_DONE;
out:
    t->close(t->ctx);
    return result;
}

/* xDrive on/off: UDS 2E DB E1 <0|1> on the DSC (LMV_FUNKTION). The ECU keeps
 * the value only for the current KL15 cycle, so it is never coded permanently. */
enum LmvResult {
    LMV_NONE, LMV_OK, LMV_SAME, LMV_STOPPED, LMV_REJECTED, LMV_FAILED,
    LMV_UNVERIFIED, LMV_UNSUPPORTED
};

static int lmv_supported(const Snapshot *s)
{
    return s->uds && (s->dsc_id==0xf1860 || s->dsc_id==0xf1bd0 ||
                      s->dsc_id==0xf2510 || s->dsc_id==0xf2850);
}

static enum LmvResult lmv_write(BdTransport *t,Logger log,const Snapshot *s,int want,
    int (*stationary)(void),int *now)
{
    static const unsigned char read[]={0x22,0xdb,0xe1};
    unsigned char q[4]={0x2e,0xdb,0xe1,0},r[512];
    unsigned size=0,nrc=0;
    int rc,n;
    enum LmvResult result=LMV_FAILED;
    *now=s->lmv;
    if(!lmv_supported(s) || (want!=0 && want!=1) || (s->lmv!=0 && s->lmv!=1))
        return LMV_UNSUPPORTED;
    if(s->lmv==want) return LMV_SAME;
    if(!stationary()) return LMV_STOPPED;
    if(t->open(t->ctx,0)) return LMV_FAILED;
    if(identify(t,log,0x29,1)!=s->dsc_id) goto out;
    if(!stationary()) { result=LMV_STOPPED; goto out; }
    q[3]=(unsigned char)want;
    log(want?"DSC LMV enable":"DSC LMV disable");
    rc=t->query(t->ctx,0x29,q,sizeof q,r,&size,&nrc,3000);
    if(rc==1) { result=LMV_REJECTED; goto out; }
    if(rc || size!=3 || memcmp(r,"\x6e\xdb\xe1",3)) goto out;
    n=request(t,log,0x29,read,sizeof read,r);
    if(n==4 && !memcmp(r,"\x62\xdb\xe1",3) && r[3]<=1) {
        *now=r[3];
        result=r[3]==want?LMV_OK:LMV_UNVERIFIED;
    } else result=LMV_UNVERIFIED;
out:
    t->close(t->ctx);
    return result;
}

/* E-series xDrive (DXC at 0x29, KWP): STEUERN_KUPPLUNG from DXC_70/DXC_90,
 * request 31 20 01 = Kupplung_passiv_geschaltet (xDrive off), 31 20 00 = aktiv.
 * The reply 71 20 <state> carries the state; there is no separate read job. */
static int dxc_supported(const Snapshot *s)
{
    return !s->uds && s->transfer_id && (s->dsc_id==0xbc1 || s->dsc_id==0xbc5 ||
        s->dsc_id==0xbc8 || s->dsc_id==0xbc9 || s->dsc_id==0xbca);
}

static enum LmvResult dxc_write(BdTransport *t,Logger log,const Snapshot *s,int want,
    int (*stationary)(void),int *now)
{
    unsigned char q[3]={0x31,0x20,0},r[512];
    unsigned size=0,nrc=0;
    int rc;
    enum LmvResult result=LMV_FAILED;
    *now=-1;
    if(!dxc_supported(s) || (want!=0 && want!=1)) return LMV_UNSUPPORTED;
    if(!stationary()) return LMV_STOPPED;
    if(t->open(t->ctx,0)) return LMV_FAILED;
    if(identify(t,log,0x29,0)!=s->dsc_id) goto out;
    if(!stationary()) { result=LMV_STOPPED; goto out; }
    q[2]=want?0:1;
    log(want?"DXC clutch active":"DXC clutch passive");
    rc=t->query(t->ctx,0x29,q,sizeof q,r,&size,&nrc,3000);
    if(rc==1) { result=LMV_REJECTED; goto out; }
    if(rc || size<3 || r[0]!=0x71 || r[1]!=0x20) goto out;
    if(r[2]==q[2]) { *now=want; result=LMV_OK; }
    else result=LMV_UNVERIFIED;
out:
    t->close(t->ctx);
    return result;
}
