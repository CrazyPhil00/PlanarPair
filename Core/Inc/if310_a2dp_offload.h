/**
 * @file    if310_a2dp_offload.h
 * @brief   Hosted A2DP SBC decode offload via IF310 UIPC-over-HCI (0xFC8B)
 *          + 0xFC1C transcoder/resampler routing to MXTDM_0 (TDM1) on Board v5.
 */

#ifndef IF310_A2DP_OFFLOAD_H
#define IF310_A2DP_OFFLOAD_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define IF310_OFFLOAD_MAGIC 0x4F46464CUL /* "OFFL" */

typedef struct {
    uint32_t magic;
    uint8_t  state;             /* 0=IDLE, 1=HANDOFF_BUSY, 2=OFFLOAD_ACTIVE, 3=FAILED, 4=STOPPED */
    uint8_t  step;
    uint8_t  offload_active;    /* 1 once A2DP_START_REQ returns 0x00 */
    uint8_t  uipc_vs_events;    /* Count of async 0xFF vendor events received during handoff */

    /* Live A2DP / L2CAP / RTP parameters handed off to IF310 lite host */
    uint16_t acl_handle;
    uint16_t lcid;
    uint16_t rcid;
    uint16_t mtu;
    uint32_t ssrc;

    /* Negotiated SBC parameters */
    uint32_t sample_rate_hz;
    uint8_t  sbc_sf_idx;        /* 0=16k, 1=32k, 2=44.1k, 3=48k */
    uint8_t  sbc_ch_idx;        /* 0=mono, 1=dual, 2=stereo, 3=joint_stereo */
    uint8_t  sbc_blk_idx;       /* 0=4, 1=8, 2=12, 3=16 */
    uint8_t  sbc_sub_idx;       /* 0=4, 1=8 */
    uint8_t  sbc_alloc_idx;     /* 0=loudness, 1=SNR */
    uint8_t  sbc_max_bitpool;
    uint8_t  pad0[2];

    /* HCI Command Complete status for each handoff step (0xFF = not run, 0xFE = timeout) */
    uint8_t  st_transcode_on;   /* 0xFC1C FC 00 00 01 01 */
    uint8_t  st_resample_on;    /* 0xFC1C FB <44.1?1:0> 00 00 00 */
    uint8_t  st_uipc_open;      /* 0xFC8B 08 90 00 */
    uint8_t  st_l2c_sync;       /* 0xFC8B 03 90 00 ... */
    uint8_t  st_avdt_sync;      /* 0xFC8B 06 90 08 ... */
    uint8_t  st_route_cfg;      /* 0xFC8B 05 90 17 ... */
    uint8_t  st_codec_cfg;      /* 0xFC8B 05 90 13 ... */
    uint8_t  st_a2dp_start;     /* 0xFC8B 05 90 0B ... */
    uint8_t  st_a2dp_stop;      /* 0xFC8B 05 90 0D ... */
    uint8_t  st_uipc_close;     /* 0xFC8B 08 90 02 */
    uint8_t  st_transcode_off;  /* 0xFC1C FC 00 00 01 00 */
    uint8_t  pad1;

    /* Raw UIPC return payloads (from HCI Command Complete return_parameters) */
    uint8_t  rsp_l2c[12];
    uint8_t  rsp_avdt[12];
    uint8_t  rsp_route[12];
    uint8_t  rsp_codec[12];
    uint8_t  rsp_start[12];

    /* Live verification: host packet interception + TDM1 hardware activity */
    uint32_t pkts_before_offload;
    uint32_t pkts_after_offload; /* Stays 0 while playing if IF310 intercepts L2CAP ACLs! */
    uint32_t tdm1_sck_hz;        /* PB3 (TIM2_CH2) measured over 100 ms after A2DP_START */
    uint32_t tdm1_ws_hz;         /* PB6 (TIM4_CH1) measured over 100 ms after A2DP_START */
    uint32_t tdm1_do_edges;      /* PC12 (TDM1_DO) rising edges over 50 ms after A2DP_START */
} IF310_A2dpOffload_t;

extern volatile IF310_A2dpOffload_t g_if310_offload;

/** Register HCI event handler & timer (call once during BT_A2DP_Run init). */
void IF310_A2dpOffload_Init(void);

/** Store negotiated SBC parameters from A2DP_SUBEVENT_SIGNALING_MEDIA_CODEC_SBC_CONFIGURATION. */
void IF310_A2dpOffload_SetSbcConfig(uint32_t sample_rate_hz,
                                    uint8_t  channel_mode,
                                    uint8_t  block_length,
                                    uint8_t  subbands,
                                    uint8_t  alloc_method,
                                    uint8_t  max_bitpool);

/**
 * Trigger hosted A2DP handoff on the first received RTP media packet.
 * Safe to call repeatedly; only triggers once per stream start.
 */
void IF310_A2dpOffload_OnFirstMediaPacket(uint8_t  local_seid,
                                          uint16_t fallback_acl_handle,
                                          uint32_t rtp_ssrc);

/** Count host-received media packets after offload is active. */
void IF310_A2dpOffload_OnMediaPacket(void);

/** Tear down UIPC offload on A2DP_SUBEVENT_STREAM_SUSPENDED / RELEASED. */
void IF310_A2dpOffload_Stop(void);

#ifdef __cplusplus
}
#endif

#endif /* IF310_A2DP_OFFLOAD_H */
