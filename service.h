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
