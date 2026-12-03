#ifndef TW_MOVEMENT_ORACLE_H
#define TW_MOVEMENT_ORACLE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// A standalone, in-memory reference player. The functions below call the upstream
// C implementation with simulated time, state records, and a locator builder.
void tw_ref_reset(int smoothing,int rebase,int dequantize,int paced,double fixed_delay,
                  double lead_factor,double max_lead);
void tw_ref_state(uint32_t seq,const float position[3],const float previous[3],
                  const float rotation[4],const float *vectors,double arrival_ms);
uint32_t tw_ref_animation(uint32_t seq,uint32_t raw_ms,double arrival_ms,int *cleared);
int tw_ref_draw(double now_ms,float one_way_ms,float alpha,float position[3],float rotation[4]);
int tw_ref_vectors(double now_ms,float out[20]);
int tw_ref_clock(double *source_ms,float *target_ms);
struct tw_ref_stats {
    uint32_t states,lists,extrapolated,held,corrections,snaps,teleports,regressions;
};
struct tw_ref_stats tw_ref_counters(void);
#ifdef __cplusplus
}
#endif
#endif
