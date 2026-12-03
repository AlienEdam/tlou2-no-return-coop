// Offline ABI leaf for the supplied Twelve Weeks movement code. The test has one
// peer in the same process. All game-facing callbacks point to local buffers.
#include "tw_movement_oracle.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define T2R_MAX_PEERS 1
typedef int SRWLOCK;
typedef int32_t LONG;
#define SRWLOCK_INIT 0
#define AcquireSRWLockExclusive(p) ((void)(p))
#define ReleaseSRWLockExclusive(p) ((void)(p))
#define InterlockedExchange(p,v) (*(p)=(v))
#define InterlockedOr(p,v) (*(p)|=(v))

static uint8_t peer_record[0x600];
static uint8_t anim_ring[0x77e8];
static float built[7],stock_alpha;
static double arrival;
static float one_way;
static int g_ns_gap_tol;
static uint8_t* t2r_peer(uint32_t slot){return slot==0?peer_record:NULL;}
static double ns_now_ms(void){return arrival;}
static float psync_oneway(int slot){(void)slot;return one_way;}
static float read_alpha(uint8_t* peer){(void)peer;return stock_alpha;}
static void* build_locator(float* p,float* q){
    memcpy(built,p,3*sizeof(float));
    memcpy(built+3,q,4*sizeof(float));
    return built;
}
static uintptr_t test_callback(uint64_t id){
    if(id==UINT64_C(0x18004C450))return (uintptr_t)read_alpha;
    if(id==UINT64_C(0x18000A370))return (uintptr_t)build_locator;
    return 0;
}
#define VMA(id) test_callback(id)
#define ns_note_clock(s,slot,dt,peer) ((void)0)
#define ns_note_place(s,p,q) ((void)0)
#define xlog(...) ((void)0)
#include "tw_movement_upstream.inc"

void tw_ref_reset(int smoothing,int rebase,int dequantize,int paced,double fixed_delay,
                  double lead_factor,double max_lead){
    const uint64_t handle=1;
    memset(g_ns,0,sizeof(g_ns));
    memset(g_ns_dq,0,sizeof(g_ns_dq));
    memset(g_ns_lastraw,0,sizeof(g_ns_lastraw));
    memset(g_ns_lastraw_ok,0,sizeof(g_ns_lastraw_ok));
    memset(g_ns_cand_last,0,sizeof(g_ns_cand_last));
    memset(g_ns_cand_n,0,sizeof(g_ns_cand_n));
    memset(anim_ring,0,sizeof(anim_ring));memset(peer_record,0,sizeof(peer_record));
    memcpy(peer_record+0x60,&handle,sizeof(handle));
    g_ns_rb_clears[0]=0;g_ns_anim[0].valid=0;g_ns_anim[0].tgt=0;
    g_ns_inst=1;g_ns_off=!smoothing;g_ns_rebase=rebase;g_ns_dq_off=!dequantize;
    g_ns_gap_tol=paced;g_ns_fixed_delay=fixed_delay;g_ns_lead_k=lead_factor;g_ns_lead_max=max_lead;
    ns_reset(&g_ns[0]);
}
void tw_ref_state(uint32_t seq,const float position[3],const float previous[3],
                  const float rotation[4],const float *vectors,double arrival_ms){
    memcpy(peer_record+0x68,position,12);memcpy(peer_record+0x74,rotation,16);
    memcpy(peer_record+0x517,previous,12);
    arrival=arrival_ms;
    ns_on_state(0,seq,position,rotation,(const uint8_t*)vectors);
}
uint32_t tw_ref_animation(uint32_t seq,uint32_t raw_ms,double arrival_ms,int *cleared){
    const uint32_t old=g_ns_rb_clears[0];
    uint32_t t;
    int32_t idx,count,prior,delta;
    arrival=arrival_ms;
    t=ns_rebase(0,raw_ms,anim_ring);
    t=ns_dequant(0,seq,t);
    ns_on_anim(0,seq,(double)t);
    // Push the clock exactly as the reference simulator's winmm_ring_push.
    memcpy(&idx,anim_ring+0x2838,4); memcpy(&count,anim_ring+0x283c,4);
    memcpy(&prior,anim_ring+0x2820+8*idx,4);
    delta=(int32_t)(t-(uint32_t)prior);
    if(!count||delta>0){
        idx=count?(idx+1)%3:0;
        if(count<3)++count;
        memcpy(anim_ring+0x2838,&idx,4);memcpy(anim_ring+0x283c,&count,4);
        memcpy(anim_ring+0x2820+8*idx,&t,4);
    }
    *cleared=(g_ns_rb_clears[0]!=old);
    return t;
}
int tw_ref_draw(double now_ms,float one_way_ms,float alpha,float position[3],float rotation[4]){
    void* result;
    arrival=now_ms;one_way=one_way_ms;stock_alpha=alpha;
    result=ns_locator(1);
    if(!result)return 0;
    memcpy(position,result,12);memcpy(rotation,(const float*)result+3,16);
    return 1;
}
int tw_ref_vectors(double now_ms,float out[20]){arrival=now_ms;return ns_vec_interp(0,out);}
int tw_ref_clock(double *source_ms,float *target_ms){
    *source_ms=g_ns[0].R;*target_ms=g_ns_anim[0].tgt;
    return g_ns_anim[0].valid;
}
struct tw_ref_stats tw_ref_counters(void){
    const ns_slot* s=&g_ns[0];
    struct tw_ref_stats result={s->st_m5,s->st_m7,s->st_extrap,s->st_hold,s->st_corr,
                                s->st_snap,s->st_tele,s->st_resync};
    return result;
}
