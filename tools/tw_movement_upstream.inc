/* GPL-3.0. Verbatim spans of Twelve Weeks tools/ext/netsmooth.c.
   Test-only, for independent movement comparisons. See LICENSE.txt. */
#define NS_RING 64
#define NS_M7 32
#define NS_DMIN 16.0
#define NS_DFLOOR 24.0             // with the prediction lead the playout delay never goes below this
#define NS_DMAX 200.0
#define NS_EXTRAP_MS 100.0
#define NS_MAX_SPEED 0.010f        // m per ms (10 m/s)
#define NS_TELEPORT_M 4.0f
#define NS_SNAP_M 1.5f
#define NS_TAU_MS 100.0
#define NS_BLEND_MS 100.0          // winmm placement -> buffered placement hand-over (a puppet's first frames / after a gap)
#define NS_STUTTER_MPS 3.0f        // per-frame speed change that counts as a stutter frame
// playout delay tuning (overridable with -D for the offline sweeps in tools/ext/tests/netsim_sim.c)
#ifndef NS_JK
#define NS_JK 1.3                  // delay = NS_JK x jitter peak + one sample interval + 2 ms (was 1.5; offline sweep: -4..-17 ms, +0.0..+0.6 pt extrapolation)
#endif
#ifndef NS_JPK_TAU_MS
#define NS_JPK_TAU_MS 2000.0       // the jitter peak decays with this time constant (was 0.5 % per msg 7 = 1.4 s at 144 lists/s, 3.3 s at 60/s)
#endif
#ifndef NS_DCUR_DOWN
#define NS_DCUR_DOWN 0.008         // the stable delay comes down this many ms per ms (8 ms/s; was 4: after a spike the latency stayed up for tens of seconds)
#endif
#ifndef NS_DCUR_UP_HYST
#define NS_DCUR_UP_HYST 6.0
#endif
#ifndef NS_DCUR_DN_HYST
#define NS_DCUR_DN_HYST 12.0
#endif

typedef struct { uint32_t seq; uint8_t t_ok, tele, v_ok; double t, rl; float p[3], q[4], v[20]; } ns_samp;   // t_ok: 0 none, 1 estimated, 2 msg 7; v = the 5 root vec4 (peer+0xc5) of that msg 5
typedef struct {
    ns_samp s[NS_RING]; uint32_t n;
    uint32_t m7seq[NS_M7]; double m7t[NS_M7]; uint32_t m7n;
    uint32_t a_seq; double a_t; int have_anchor;          // last msg 7 (anchor)
    double sdt;                                           // sender ms per seq step
    int64_t bk_id[8]; double bk_max[8]; uint8_t bk_ok[8]; double oref; int synced;
    double gavg;                                          // host-paced msg 7 (hostbw.h): EWMA of the seq step between two received lists (0 = unset = 1)
    double jpk, jmean, loss, j_rl;                        // loss: EWMA of the msg 7 loss fraction (seq gaps); j_rl: arrival time of the last list (time-based jpk decay)
    double R, R_last, fdt, f_last; int R_ok;
    double delay, dcur;                                   // dcur: the stable base delay (fast up, slow down)
    int out_ok, extrap; double out_last; float out_p[3], out_q[4], E[3], hold_q[4], hold_b, vel[3];
    float w_last[3], w_v, o_last[3], o_v; int w_ok, o_ok;  // stutter metric state (winmm formula / ours)
    uint32_t base; int have_base;
    int ours; float xb;                                   // ours: last frame's locator was ours; xb: weight of winmm's own placement still blended in (1 -> 0 over NS_BLEND_MS)
    // 10 s stats
    uint32_t st_m5, st_m5_rej, st_lost, st_m7, st_m7_est, st_frames, st_extrap, st_hold, st_snap, st_corr, st_resync, st_tele;
    uint32_t st_stut_w, st_stut_o, st_moving;
    // render-path diagnostics (puppets looked choppy at 144 Hz): is each stage advancing per RENDERED frame?
    float d_last[3], d_lastq[4]; int d_ok; uint32_t st_dist;           // distinct final root placements (locator calls = st_frames)
    float ck_last; int ck_ok; int32_t stp_last[2]; uint32_t st_ck_adv, st_ck_still, st_ck_irreg, st_ck_snap, st_stp;   // anim replay clock (slot+0x74c8) + pose stamps (+0x74d4/8)
    double st_ck_ratio; uint32_t st_ck_n;
    uint8_t v_last[80]; int v_ok; uint32_t st_v_calls, st_v_dist; float v_dpos_sum, v_dpos_min, v_dpos_max; uint32_t v_dn;    // the five root vec4 (peer+0xc5, pose writer)
    float v_samp[20], v_samp_p[3]; int v_samp_ok;
    float st_corr_max, st_jmax; double st_dsum, st_lagsum; uint32_t st_lagn;
    // prediction error: the next real sample vs the position predicted from the samples before it (metres)
    double st_pe_cv, st_pe_hold, st_pe_gap_cv, st_pe_gap_hold; float st_pe_max_cv, st_pe_max_hold; uint32_t st_pe_n, st_pe_gap_n;
    // Frame-rate regression fixes: (a) msg 5 'loss' was the host relay forwarding a state once per HOST frame (a sender faster than the host shows
    // gaps that are no lost packets): real loss now counts msg 7 seq gaps (msg 7 is forwarded as received), si = measured msg 5 sample spacing;
    // (b) the 5 root vec4 are interpolated on the playout clock (stepped at the msg 5 rate before); (c) smoothness per rendered frame + a dump of
    // the replay state when a slot's anim clock stands still.
    double si; uint32_t st_lost7, st_vf_dist, st_vf_used, st_vf_calls; float vf_last[20]; int vf_ok;
    uint32_t ck_run, t_raw, t_rb, t_dq, st_frozen_ep;
} ns_slot;
static ns_slot g_ns[T2R_MAX_PEERS];
static SRWLOCK g_ns_lock = SRWLOCK_INIT;
static int g_ns_off = -1, g_ns_rebase = 1, g_ns_inst;
static double g_ns_lead_k = 0.5, g_ns_lead_max = 60.0;      // t2r-net-lead.txt: prediction lead = k x measured one-way, capped (ms); k 0 = off
static double g_ns_fixed_delay;                            // t2r-net-delay.txt (0 = adaptive)
static volatile int g_ns_cap_hz;                           // t2r-net-sendcap.txt (0 = every frame, winmm)
static volatile uint32_t g_ns_m7seq;                       // msg 7 header seq (r14d at 0x18005bf6c, stored by the call stub)
typedef struct { float tgt; int32_t valid; } ns_anim_t;
static volatile ns_anim_t g_ns_anim[T2R_MAX_PEERS];                    // read by the anim clock stub (anim job threads)

static float ns_dot4(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]; }
static void ns_norm4(float *q) {
    float l = sqrtf(ns_dot4(q, q));
    if (l > 1e-6f) for (int i = 0; i < 4; i++) q[i] /= l;
}
static void ns_slerp(float *o, const float *a, const float *b0, float f) {
    float b[4] = {b0[0], b0[1], b0[2], b0[3]}, d = ns_dot4(a, b);
    if (d < 0.0f) { for (int i = 0; i < 4; i++) b[i] = -b[i]; d = -d; }
    float wa = 1.0f - f, wb = f;
    if (d < 0.9995f) {
        float th = acosf(d), s = sinf(th);
        wa = sinf((1.0f - f) * th) / s; wb = sinf(f * th) / s;
    }
    for (int i = 0; i < 4; i++) o[i] = wa * a[i] + wb * b[i];
    ns_norm4(o);
}
static int ns_finite(const float *v, int n) {
    for (int i = 0; i < n; i++) if (!(v[i] == v[i]) || v[i] > 1e6f || v[i] < -1e6f) return 0;
    return 1;
}
static void ns_reset(ns_slot *s) {
    uint32_t keep_base = s->base; int kb = s->have_base;
    memset(s, 0, sizeof *s);
    s->base = keep_base; s->have_base = kb;
    s->sdt = 16.7; s->fdt = 16.7;
}
static double ns_est_t(ns_slot *s, uint32_t seq, double rl) {
    if (s->have_anchor) {
        double d = (double)(int32_t)(seq - s->a_seq) * s->sdt;
        if (d > -500.0 && d < 500.0) return s->a_t + d;
    }
    return s->synced ? rl + s->oref : -1.0;                 // no recent list: by arrival (least-delay offset)
}

// velocity of the sample at absolute index `top` over >= 60 ms of history (never across a teleport); returns the reference sample or NULL
static ns_samp *ns_vel(ns_slot *s, uint32_t top, float v[3]) {
    ns_samp *nw = &s->s[top % NS_RING], *ref = NULL;
    v[0] = v[1] = v[2] = 0.0f;
    if (!nw->t_ok || nw->tele) return NULL;
    uint32_t j = top, lo = s->n > NS_RING ? s->n - NS_RING : 0;
    for (;;) {
        if (j <= lo || s->s[j % NS_RING].tele) break;       // a teleport sample is the jump from its predecessor
        j--;
        ns_samp *x = &s->s[j % NS_RING];
        if (!x->t_ok || nw->t - x->t > 200.0) break;
        ref = x;
        if (nw->t - x->t >= 60.0) break;
    }
    if (!ref || nw->t - ref->t < 1.0 || nw->t - ref->t > 250.0) return NULL;
    for (int i = 0; i < 3; i++) v[i] = (nw->p[i] - ref->p[i]) / (float)(nw->t - ref->t);
    float sp = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (sp > NS_MAX_SPEED) for (int i = 0; i < 3; i++) v[i] *= NS_MAX_SPEED / sp;
    return ref;
}
// ---- receive side (pump thread)
static void ns_on_state(uint32_t slot, uint32_t seq, const float *p, const float *q, const uint8_t *vraw) {
    if (slot >= T2R_MAX_PEERS || !ns_finite(p, 3) || !ns_finite(q, 4)) return;
    double rl = ns_now_ms();
    AcquireSRWLockExclusive(&g_ns_lock);
    ns_slot *s = &g_ns[slot];
    s->st_m5++;
    ns_samp *pv = s->n ? &s->s[(s->n - 1) % NS_RING] : NULL;
    if (pv && (int32_t)(seq - pv->seq) <= 0) { ns_reset(s); pv = NULL; s->st_m5 = 1; }   // winmm took an older seq: reset/new sender
    if (pv && seq - pv->seq > 1 && seq - pv->seq < 1000) s->st_lost += seq - pv->seq - 1;
    ns_samp *x = &s->s[s->n % NS_RING];
    memset(x, 0, sizeof *x);
    x->seq = seq; x->rl = rl;
    memcpy(x->p, p, 12); memcpy(x->q, q, 16); ns_norm4(x->q);
    if (vraw) { memcpy(x->v, vraw, 80); x->v_ok = ns_finite(x->v, 20); }
    // (the loss EWMA that drove the playout delay used to be fed from these seq gaps; it is fed from msg 7 gaps now - see ns_on_anim)
    if (pv) {
        // a teleport (respawn) is a jump no player can run: the threshold grows with the time since the previous sample, so a
        // 700 ms gap of a sprinting player (4 m) interpolates instead of freezing and snapping (100-250 ms rtt, 20-35 % loss)
        float dx = p[0] - pv->p[0], dy = p[1] - pv->p[1], dz = p[2] - pv->p[2];
        double gap_ms = (double)(int32_t)(seq - pv->seq) * s->sdt;
        if (gap_ms < 120.0) s->si = s->si > 0.0 ? s->si + (gap_ms - s->si) * 0.05 : gap_ms;   // sample spacing the buffer has to bracket
        float thr = NS_TELEPORT_M;
        if (gap_ms > 250.0) { float t2 = 2.0f + 0.008f * (float)(gap_ms > 1500.0 ? 1500.0 : gap_ms); if (t2 > thr) thr = t2; }
        x->tele = dx * dx + dy * dy + dz * dz > thr * thr;
        if (x->tele) s->st_tele++;
    }
    for (uint32_t k = 0; k < NS_M7 && k < s->m7n; k++)      // its msg 7 came first
        if (s->m7seq[k] == seq) { x->t = s->m7t[k]; x->t_ok = 2; break; }
    if (!x->t_ok) { double t = ns_est_t(s, seq, rl); if (t >= 0.0) { x->t = t; x->t_ok = 1; } }
    if (x->t_ok && pv && pv->t_ok && x->t <= pv->t) x->t = pv->t + 0.5;
    if (pv && pv->t_ok && !x->tele && s->n >= 2) {          // how well would dead reckoning from the earlier samples have predicted this one?
        float v[3];
        double dts = x->t_ok ? x->t - pv->t : (double)(int32_t)(seq - pv->seq) * s->sdt;
        ns_vel(s, s->n - 1, v);
        if (dts > 1.0 && dts < 1000.0) {
            float e_cv = 0.0f, e_h = 0.0f;
            for (int i = 0; i < 3; i++) {
                float pr = pv->p[i] + v[i] * (float)(dts > NS_EXTRAP_MS + 100.0 ? NS_EXTRAP_MS + 100.0 : dts);
                e_cv += (x->p[i] - pr) * (x->p[i] - pr);
                e_h += (x->p[i] - pv->p[i]) * (x->p[i] - pv->p[i]);
            }
            e_cv = sqrtf(e_cv); e_h = sqrtf(e_h);
            s->st_pe_n++; s->st_pe_cv += e_cv; s->st_pe_hold += e_h;
            if (e_cv > s->st_pe_max_cv) s->st_pe_max_cv = e_cv;
            if (e_h > s->st_pe_max_hold) s->st_pe_max_hold = e_h;
            if (seq - pv->seq > 1) { s->st_pe_gap_n++; s->st_pe_gap_cv += e_cv; s->st_pe_gap_hold += e_h; }
        }
    }
    s->n++;
    ReleaseSRWLockExclusive(&g_ns_lock);
}
static void ns_on_anim(uint32_t slot, uint32_t seq, double t) {
    if (slot >= T2R_MAX_PEERS) return;
    double rl = ns_now_ms();
    AcquireSRWLockExclusive(&g_ns_lock);
    ns_slot *s = &g_ns[slot];
    s->st_m7++;
    if (s->have_anchor && (int32_t)(seq - s->a_seq) <= 0 && (int32_t)(seq - s->a_seq) > -1000) { ReleaseSRWLockExclusive(&g_ns_lock); return; }
    if (s->have_anchor) {                                   // real loss: msg 7 is forwarded by the host as it arrives, so its seq gaps are lost datagrams
        int32_t g = (int32_t)(seq - s->a_seq) - 1;
        if (g >= 0 && g < 1000) {
            s->st_lost7 += (uint32_t)g;
            if (g_ns_gap_tol) {                             // a step the stream has had all along (paced relay) is not loss: only what exceeds it
                double G = (double)g + 1.0, A = s->gavg > 1.0 ? s->gavg : 1.0;
                int eg = G > 1.5 * A ? (int)(G - (double)(int)(A + 0.5)) : 0;
                s->gavg = A + ((G > 8.0 ? 8.0 : G) - A) * 0.05;
                g = eg;
            }
            s->loss += ((double)g / (double)(g + 1) - s->loss) * 0.02;
        }
    }
    if (s->have_anchor && seq != s->a_seq) {
        double d = (t - s->a_t) / (double)(int32_t)(seq - s->a_seq);
        if (d > 3.0 && d < 150.0) s->sdt += (d - s->sdt) * 0.05;
    }
    if (s->have_anchor && (t - s->a_t > 60000.0 || t < s->a_t)) ns_reset(s);   // a different sender clock
    s->a_seq = seq; s->a_t = t; s->have_anchor = 1;
    s->m7seq[s->m7n % NS_M7] = seq; s->m7t[s->m7n % NS_M7] = t; s->m7n++;
    // least-delay offset over 4 s (8 buckets of 500 ms)
    double o = t - rl;
    int64_t b = (int64_t)(rl / 500.0);
    int i = (int)(b & 7);
    if (!s->bk_ok[i] || s->bk_id[i] != b) { s->bk_id[i] = b; s->bk_max[i] = o; s->bk_ok[i] = 1; }
    else if (o > s->bk_max[i]) s->bk_max[i] = o;
    double oref = -1e300;
    for (int k = 0; k < 8; k++) if (s->bk_ok[k] && b - s->bk_id[k] < 8 && s->bk_max[k] > oref) oref = s->bk_max[k];
    s->oref = oref;
    double j = oref - o;
    if (!s->synced) { s->synced = 1; s->jpk = 8.0; s->jmean = 4.0; }
    {
        double jd = s->j_rl > 0.0 ? rl - s->j_rl : 10.0;
        if (jd < 0.0) jd = 0.0;
        if (jd > 500.0) jd = 500.0;
        s->j_rl = rl;
        if (j > s->jpk) s->jpk += (j - s->jpk) * 0.3; else s->jpk -= (s->jpk - j) * (1.0 - exp(-jd / NS_JPK_TAU_MS));
    }
    s->jmean += (j - s->jmean) * 0.02;
    if ((float)j > s->st_jmax) s->st_jmax = (float)j;
    // pair with the msg 5 sample of the same seq; re-estimate the samples after it
    int found = -1;
    for (uint32_t k = 0; k < 24 && k < s->n; k++) {
        ns_samp *x = &s->s[(s->n - 1 - k) % NS_RING];
        if (x->seq == seq) { x->t = t; x->t_ok = 2; found = (int)k; break; }
        if ((int32_t)(x->seq - seq) < 0) break;
    }
    for (int k = found - 1; k >= 0; k--) {
        ns_samp *x = &s->s[(s->n - 1 - (uint32_t)k) % NS_RING];
        if (x->t_ok != 2) { x->t = t + (double)(int32_t)(x->seq - seq) * s->sdt; x->t_ok = 1; }
    }
    ReleaseSRWLockExclusive(&g_ns_lock);
}

static uint32_t g_ns_lastraw[T2R_MAX_PEERS], g_ns_cand_last[T2R_MAX_PEERS];
static uint8_t g_ns_lastraw_ok[T2R_MAX_PEERS], g_ns_cand_n[T2R_MAX_PEERS];
static volatile uint32_t g_ns_rb_clears[T2R_MAX_PEERS];
static void ns_rebase_clear_ring(uint8_t *pslot) {
    InterlockedExchange((volatile LONG *)(pslot + 0x283c), 0);
    InterlockedExchange((volatile LONG *)(pslot + 0x2838), 0);
    InterlockedOr((volatile LONG *)(pslot + 0x77e4), 1);
}
static uint32_t ns_rebase(uint32_t slot, uint32_t t, uint8_t *pslot) {
    if (!g_ns_rebase || slot >= T2R_MAX_PEERS) return t;
    ns_slot *s = &g_ns[slot];
    int ring_empty = *(volatile int32_t *)(pslot + 0x283c) <= 0;
    int32_t rel = (int32_t)(t - s->base);
    int change = 0;
    if (s->have_base && g_ns_lastraw_ok[slot]) {
        int32_t d = (int32_t)(t - g_ns_lastraw[slot]);
        if (d < -2000) {                                       // the sender's clock went backwards: confirm with consecutive lists
            if (g_ns_cand_n[slot] && (int32_t)(t - g_ns_cand_last[slot]) > -1000 && (int32_t)(t - g_ns_cand_last[slot]) < 1000) g_ns_cand_n[slot]++;
            else g_ns_cand_n[slot] = 1;
            g_ns_cand_last[slot] = t;
            if (g_ns_cand_n[slot] >= 3 || ring_empty) change = 1;          // (an emptied ring cannot get stuck: no confirmation needed)
            else return 0;                                     // not (yet) a new domain: the ring ignores it
        } else {
            g_ns_cand_n[slot] = 0;
            if (rel > (1 << 24) && d > 60000) change = 1;      // far ahead in another domain: rebase (precision + ring)
        }
    }
    if (!s->have_base || change || ((rel < 0 || rel > (1 << 24)) && ring_empty)) {
        if (s->have_base) xlog("net stats: slot %u sender clock rebased (old base %u, t %u%s)", slot, s->base, t, change && !ring_empty ? ", winmm time ring emptied" : "");
        if (change && !ring_empty) { ns_rebase_clear_ring(pslot); g_ns_rb_clears[slot]++; }
        s->base = t - 1000; s->have_base = 1;
        g_ns_cand_n[slot] = 0; g_ns_lastraw[slot] = t; g_ns_lastraw_ok[slot] = 1;
        AcquireSRWLockExclusive(&g_ns_lock); ns_reset(s); ReleaseSRWLockExclusive(&g_ns_lock);
        rel = 1000;
    }
    if (!g_ns_lastraw_ok[slot] || (int32_t)(t - g_ns_lastraw[slot]) > 0) { g_ns_lastraw[slot] = t; g_ns_lastraw_ok[slot] = 1; }
    if (rel < 0) return 0;                                     // a little older than our base (reordered, from before our first list)
    return (uint32_t)rel;
}

#define NS_DQ_N 24
#define NS_DQ_Q 15.625
typedef struct { uint32_t seq[NS_DQ_N]; double t[NS_DQ_N]; uint32_t n, last_out; int have_out, q; uint32_t st_total, st_q; } ns_dq_t;
static ns_dq_t g_ns_dq[T2R_MAX_PEERS];
static volatile int g_ns_dq_off;
static uint32_t ns_dequant(uint32_t slot, uint32_t seq, uint32_t t) {
    if (slot >= T2R_MAX_PEERS || g_ns_dq_off) return t;
    ns_dq_t *d = &g_ns_dq[slot];
    if (d->n) {
        uint32_t li = (d->n - 1) % NS_DQ_N;
        int32_t ds = (int32_t)(seq - d->seq[li]);
        double dt = t - d->t[li];
        if (ds <= 0 && ds > -1000) return t;                 // an old / repeated list: no new information
        if (ds >= 1000 || dt < 0.0 || dt > 5000.0) { d->n = 0; d->have_out = 0; d->q = 0; }
    }
    d->seq[d->n % NS_DQ_N] = seq; d->t[d->n % NS_DQ_N] = t; d->n++;
    d->st_total++;
    uint32_t m = d->n < NS_DQ_N ? d->n : NS_DQ_N;
    if (m < 12) return t;
    uint32_t i0 = d->n - m;
    double t0 = d->t[i0 % NS_DQ_N]; uint32_t s0 = d->seq[i0 % NS_DQ_N];
    uint32_t on = 0;
    for (uint32_t k = 0; k < m; k++) {
        double x = (d->t[(i0 + k) % NS_DQ_N] - t0) / NS_DQ_Q, fr = x - floor(x + 0.5);
        if (fr < 0.0) fr = -fr;
        if (fr < 0.09) on++;
    }
    if (d->q ? on * 10 < m * 6 : on * 10 < m * 9) { d->q = 0; return t; }   // hysteresis: in at 90 % on the grid, out below 60 %
    d->q = 1;
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    for (uint32_t k = 0; k < m; k++) {
        double x = (double)(int32_t)(d->seq[(i0 + k) % NS_DQ_N] - s0), y = d->t[(i0 + k) % NS_DQ_N] - t0;
        sx += x; sy += y; sxx += x * x; sxy += x * y;
    }
    double den = m * sxx - sx * sx;
    if (den < 1e-6) return t;
    double b = (m * sxy - sx * sy) / den, a = (sy - b * sx) / m;
    if (b < 3.0 || b > 150.0) return t;                      // not a sane frame time: leave it
    double xn = (double)(int32_t)(seq - s0);
    double out = t0 + a + b * xn + NS_DQ_Q * 0.5;
    uint32_t o = (uint32_t)(out + 0.5);
    if (d->have_out && (int32_t)(o - d->last_out) <= 0) o = d->last_out + 1;   // stamps stay strictly increasing
    d->last_out = o; d->have_out = 1; d->st_q++;
    return o;
}

static void ns_stutter(float *last, float *lv, int *ok, const float *p, double dt, uint32_t *cnt, uint32_t *moving) {
    if (*ok && dt > 1.0 && dt < 100.0) {
        float dx = p[0] - last[0], dz = p[2] - last[2];
        float v = sqrtf(dx * dx + dz * dz) / (float)(dt * 0.001);
        if (moving && (v > 1.0f || *lv > 1.0f)) (*moving)++;
        if ((v > 1.0f || *lv > 1.0f) && fabsf(v - *lv) > NS_STUTTER_MPS && v < 40.0f && *lv < 40.0f) (*cnt)++;
        *lv = v;
    }
    memcpy(last, p, 12); *ok = 1;
}
// returns a new locator (winmm's builder 0x18000a370) or NULL = keep winmm's
static void *ns_locator(uint64_t h) {
    typedef uint8_t *(*fn_peer)(uint32_t);
    typedef float (*fn_alpha)(uint8_t *);
    if (!g_ns_inst || !h) return NULL;
    uint8_t *peer = NULL; uint32_t slot = 0;
    for (; slot < T2R_MAX_PEERS; slot++) {
        peer = ((fn_peer)t2r_peer)(slot);
        if (peer && *(uint64_t *)(peer + 0x60) == h) break;
    }
    if (slot >= T2R_MAX_PEERS) return NULL;
    double now = ns_now_ms();
    ns_slot *s = &g_ns[slot];
    // winmm's own placement (for the stutter comparison)
    float a = ((fn_alpha)VMA(0x18004C450))(peer);
    if (a > 0.7f) a = 0.7f;
    const float *cur = (const float *)(peer + 0x68), *prv = (const float *)(peer + 0x517);
    float wp[3] = {cur[0] + a * (cur[0] - prv[0]), cur[1] + a * (cur[1] - prv[1]), cur[2] + a * (cur[2] - prv[2])};
    double dt = s->f_last > 0.0 ? now - s->f_last : 1000.0;
    if (dt < 0.0) dt = 0.0;
    s->f_last = now;
    ns_stutter(s->w_last, &s->w_v, &s->w_ok, wp, dt, &s->st_stut_w, &s->st_moving);
    s->st_frames++;
    ns_note_clock(s, slot, dt, peer);
    if (g_ns_off) { s->R_ok = 0; s->out_ok = 0; s->ours = 0; g_ns_anim[slot].valid = 0; ns_note_place(s, wp, (const float *)(peer + 0x74)); return NULL; }
    AcquireSRWLockExclusive(&g_ns_lock);
    void *ret = NULL;
    if (!s->synced || s->n < 2) goto out;
    {
        double sfr = s->si > s->sdt ? s->si : s->sdt;       // one sample interval: the host relays a state once per host frame (never faster than that)
        double D = g_ns_fixed_delay > 0.0 ? g_ns_fixed_delay : NS_JK * s->jpk + sfr + 2.0;
        if (g_ns_fixed_delay <= 0.0 && s->loss > 0.03) {   // bursts of lost packets: keep a bracketing sample ahead of the playout time
            double l = s->loss > 0.7 ? 0.7 : s->loss, run = log(0.05) / log(l);   // 95th percentile of the run of lost packets
            if (run > 6.0) run = 6.0;
            double lt = sfr * (run - 1.0);
            D += lt < 0.0 ? 0.0 : lt > 80.0 ? 80.0 : lt;
        }
        if (D < NS_DMIN) D = NS_DMIN;
        if (D > NS_DMAX && g_ns_fixed_delay <= 0.0) D = NS_DMAX;
        if (g_ns_fixed_delay <= 0.0) {
            // a stable delay (2013: a fixed receiver delay): up at once when the link needs it, down only 4 ms per second, and
            // only when the target is well below (no breathing with every jitter spike)
            if (s->dcur <= 0.0 || dt > 300.0) s->dcur = D;
            else if (D > s->dcur + NS_DCUR_UP_HYST) s->dcur = D;
            else if (D < s->dcur - NS_DCUR_DN_HYST) { s->dcur -= dt * NS_DCUR_DOWN; if (s->dcur < D) s->dcur = D; }
            D = s->dcur;
            // prediction lead: the puppet is shown that much closer to where the player is NOW (dead reckoning covers the gap)
            if (g_ns_lead_k > 0.0) {
                // the lead never eats the buffer below one sample interval + the jitter peak: 4v4 logs had the
                // delay pinned at the 24 ms floor with 30-40 ms jitter peaks = 25-45 % of frames extrapolated (the stutter)
                double floor_ms = sfr + s->jpk + 2.0;
                if (floor_ms < NS_DFLOOR) floor_ms = NS_DFLOOR;
                double lead = g_ns_lead_k * (double)psync_oneway((int)slot);
                if (lead > g_ns_lead_max) lead = g_ns_lead_max;
                if (lead > D - floor_ms) lead = D - floor_ms;
                if (lead > 0.0) D -= lead;
            }
        }
        s->delay = D;
        double Rt = now + s->oref - D;
        if (!s->R_ok || dt > 300.0 || fabs(Rt - (s->R + dt)) > 300.0) {   // first frame, a pause (gate / melee), or 300 ms off
            if (s->R_ok) s->st_resync++;
            s->R = Rt; s->R_ok = 1; s->out_ok = 0;
        } else {
            double err = Rt - (s->R + dt), rate = err / 250.0;
            if (rate > 0.08) rate = 0.08;
            if (rate < -0.08) rate = -0.08;
            s->R += dt * (1.0 + rate);
            s->fdt += (dt - s->fdt) * 0.1;
        }
        s->st_dsum += D;
        // samples around R
        uint32_t cnt = s->n < NS_RING ? s->n : NS_RING;
        ns_samp *nw = NULL, *A = NULL, *B = NULL, *old = NULL;
        uint32_t nwi = 0;
        for (uint32_t k = 0; k < cnt; k++) {
            ns_samp *x = &s->s[(s->n - 1 - k) % NS_RING];
            if (!x->t_ok) continue;
            if (!nw) { nw = x; nwi = s->n - 1 - k; }
            old = x;
            if (x->t <= s->R) { A = x; break; }
            B = x;
        }
        if (!nw) goto out;
        float P[3], Q[4];
        int ex = 0;
        if (A && B) {
            if (B->tele) { memcpy(P, A->p, 12); memcpy(Q, A->q, 16); }
            else {
                float f = (float)((s->R - A->t) / (B->t - A->t));
                if (f < 0.0f) f = 0.0f;
                if (f > 1.0f) f = 1.0f;
                for (int i = 0; i < 3; i++) P[i] = A->p[i] + (B->p[i] - A->p[i]) * f;
                ns_slerp(Q, A->q, B->q, f);
            }
        } else if (A) {                                    // past the newest: extrapolate, capped
            double ahead = s->R - nw->t;
            ex = 1; s->st_extrap++;
            if (ahead > NS_EXTRAP_MS) { ahead = NS_EXTRAP_MS; s->st_hold++; }
            float v[3];
            ns_samp *ref = ns_vel(s, nwi, v);                  // velocity over >= 60 ms, never across a teleport
            // the speed eases to 0 at the extrapolation limit (a smooth stop instead of a sudden hold)
            float ea = (float)(ahead - ahead * ahead / (2.0 * NS_EXTRAP_MS));
            for (int i = 0; i < 3; i++) P[i] = nw->p[i] + v[i] * ea;
            memcpy(Q, nw->q, 16);
            if (ref) {                                         // keep turning at the last angular speed (max 0.7 rad extra)
                float d = ns_dot4(ref->q, nw->q);
                float ang = 2.0f * acosf(d < 0.0f ? -d : d > 1.0f ? 1.0f : d);
                double rdt = nw->t - ref->t;
                float fx = 1.0f + (float)(ea / rdt);
                if (ang > 1e-4f && (fx - 1.0f) * ang > 0.7f) fx = 1.0f + 0.7f / ang;
                if (ang > 1e-4f && fx > 1.0f) ns_slerp(Q, ref->q, nw->q, fx);
            }
        } else {                                           // before the oldest kept sample
            memcpy(P, old->p, 12); memcpy(Q, old->q, 16);
        }
        // smooth error correction instead of snaps
        double odt = s->out_ok ? now - s->out_last : 0.0;
        if (s->out_ok && odt > 0.0 && odt < 300.0) {
            float dec = (float)exp(-odt / NS_TAU_MS);
            for (int i = 0; i < 3; i++) s->E[i] *= dec;
            s->hold_b *= dec;
            if (s->extrap && !ex) {                        // samples came back: keep the motion continuous
                float e[3], el = 0.0f;
                for (int i = 0; i < 3; i++) { e[i] = s->out_p[i] + s->vel[i] * (float)odt - P[i]; el += e[i] * e[i]; }
                el = sqrtf(el);
                if (el > NS_SNAP_M) { memset(s->E, 0, 12); s->hold_b = 0.0f; s->st_snap++; }
                else {
                    memcpy(s->E, e, 12);
                    memcpy(s->hold_q, s->out_q, 16); s->hold_b = 1.0f;
                    s->st_corr++;
                    if (el > s->st_corr_max) s->st_corr_max = el;
                }
            }
            float o[3], jump = 0.0f;
            for (int i = 0; i < 3; i++) { o[i] = P[i] + s->E[i]; jump += (o[i] - s->out_p[i]) * (o[i] - s->out_p[i]); }
            if (jump > NS_TELEPORT_M * NS_TELEPORT_M) { memset(s->E, 0, 12); s->hold_b = 0.0f; s->st_snap++; }
        } else { memset(s->E, 0, 12); s->hold_b = 0.0f; odt = 0.0; }
        float O[3], OQ[4];
        for (int i = 0; i < 3; i++) O[i] = P[i] + s->E[i];
        if (s->hold_b > 0.01f) ns_slerp(OQ, Q, s->hold_q, s->hold_b); else memcpy(OQ, Q, 16);
        if (odt > 1.0) for (int i = 0; i < 3; i++) s->vel[i] = (O[i] - s->out_p[i]) / (float)odt;
        else memset(s->vel, 0, 12);
        if (ex) {                                          // the velocity used while extrapolating stays capped
            float sp = sqrtf(s->vel[0] * s->vel[0] + s->vel[1] * s->vel[1] + s->vel[2] * s->vel[2]);
            if (sp > NS_MAX_SPEED) for (int i = 0; i < 3; i++) s->vel[i] *= NS_MAX_SPEED / sp;
        }
        memcpy(s->out_p, O, 12); memcpy(s->out_q, OQ, 16);
        s->out_ok = 1; s->out_last = now; s->extrap = ex;
        ns_stutter(s->o_last, &s->o_v, &s->o_ok, O, dt, &s->st_stut_o, NULL);
        float lag = sqrtf((O[0] - wp[0]) * (O[0] - wp[0]) + (O[2] - wp[2]) * (O[2] - wp[2]));
        s->st_lagsum += lag; s->st_lagn++;
        // anim replay clock target: same timeline (+ one frame: winmm's clock trails its target by a frame)
        if (g_ns_rebase) { ns_anim_t at = {(float)(s->R + s->fdt), 1}; g_ns_anim[slot] = at; }
        if (ns_finite(O, 3) && ns_finite(OQ, 4)) {
            // hand over from winmm's own placement (used until the buffer is primed / after a gap) instead of switching in one frame
            float FO[3] = {O[0], O[1], O[2]}, FQ[4] = {OQ[0], OQ[1], OQ[2], OQ[3]};
            if (!s->ours) s->xb = 1.0f;
            if (s->xb > 0.0f && ns_finite(wp, 3)) {
                float xb = s->xb > 1.0f ? 1.0f : s->xb, wq[4];
                memcpy(wq, peer + 0x74, 16);
                for (int i = 0; i < 3; i++) FO[i] = O[i] + (wp[i] - O[i]) * xb;
                if (ns_finite(wq, 4)) { ns_norm4(wq); ns_slerp(FQ, OQ, wq, xb); }
                s->xb -= (float)(dt / NS_BLEND_MS);
                if (s->xb < 0.0f) s->xb = 0.0f;
            }
            ns_note_place(s, FO, FQ);
            ret = ((void *(*)(float *, float *))VMA(0x18000A370))(FO, FQ);
        }
    }
out:
    s->ours = ret != NULL;
    ReleaseSRWLockExclusive(&g_ns_lock);
    if (!ret) g_ns_anim[slot].valid = 0;
    return ret;
}


static int ns_vec_interp(uint32_t slot, float *out) {
    if (!g_ns_inst || g_ns_off || slot >= T2R_MAX_PEERS) return 0;
    ns_slot *s = &g_ns[slot];
    double now = ns_now_ms();
    int ok = 0;
    AcquireSRWLockExclusive(&g_ns_lock);
    s->st_vf_calls++;
    if (s->synced && s->R_ok && s->ours && s->n >= 2 && now - s->f_last < 60.0) {
        uint32_t cnt = s->n < NS_RING ? s->n : NS_RING;
        ns_samp *A = NULL, *B = NULL;
        for (uint32_t k = 0; k < cnt; k++) {
            ns_samp *x = &s->s[(s->n - 1 - k) % NS_RING];
            if (!x->t_ok || !x->v_ok) continue;
            if (x->t <= s->R) { A = x; break; }
            B = x;
        }
        if (A && B && B->t > A->t) {
            float f = (float)((s->R - A->t) / (B->t - A->t));
            if (f < 0.0f) f = 0.0f;
            if (f > 1.0f) f = 1.0f;
            if (B->tele) memcpy(out, A->v, 80);
            else for (int i = 0; i < 5; i++) {
                const float *a = A->v + 4 * i, *b = B->v + 4 * i;
                float *o = out + 4 * i;
                float la = sqrtf(ns_dot4(a, a)), lb = sqrtf(ns_dot4(b, b));
                int unit = la > 0.98f && la < 1.02f && lb > 0.98f && lb < 1.02f;
                if (ns_dot4(a, b) < 0.0f && unit) {            // q and -q are one rotation: blend towards -b (the short way), give the sign of the nearer sample
                    for (int c = 0; c < 4; c++) o[c] = a[c] + (-b[c] - a[c]) * f;
                    ns_norm4(o);
                    if (f >= 0.5f) for (int c = 0; c < 4; c++) o[c] = -o[c];
                    continue;
                }
                for (int c = 0; c < 4; c++) o[c] = a[c] + (b[c] - a[c]) * f;
                if (unit) ns_norm4(o);
            }
            ok = 1; s->st_vf_used++;
        }
    }
    ReleaseSRWLockExclusive(&g_ns_lock);
    return ok;
}
