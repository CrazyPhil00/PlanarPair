/**
 * @file    if310_bis_test.h
 * @brief   Live hardware verification of IF310 LE Audio BIG/BIS LC3 offload,
 *          TDM1 (MXTDM_0 = 0x60/0x61) clock direction & frequency measurement,
 *          HCI PCM offload (0x00/0x01), 44.1 kHz capability, and UIPC audio route/codec config.
 */

#ifndef IF310_BIS_TEST_H
#define IF310_BIS_TEST_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define IF310_BIS_TEST_MAGIC 0x42495332UL /* "BIS2" */

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t  started;
    uint8_t  done;
    uint8_t  step;
    uint8_t  error_step;

    /* TDM1 idle clock measurement (before BIG) */
    uint32_t idle_sck_hz;
    uint32_t idle_ws_hz;

    /* BIG creation command statuses */
    uint8_t  st_set_host_feat;
    uint8_t  st_ext_adv_param;
    uint8_t  st_per_adv_param;
    uint8_t  st_per_adv_en;
    uint8_t  st_ext_adv_en;
    uint8_t  st_create_big_cs;     /* Command Status for LE_Create_BIG */

    /* LE_Create_BIG_Complete (0x3E subevent 0x1B) */
    uint8_t  big_complete_rx;
    uint8_t  big_status;
    uint8_t  big_handle;
    uint8_t  big_phy;
    uint8_t  big_nse;
    uint8_t  big_bn;
    uint8_t  big_pto;
    uint8_t  big_irc;
    uint16_t big_max_pdu;
    uint16_t big_iso_interval;
    uint32_t big_sync_delay_us;
    uint32_t big_transport_latency_us;
    uint8_t  num_bis;
    uint8_t  pad0;
    uint16_t bis_handle[2];

    /* Phase A: TDM1 (0x60/0x61) LC3 Input Data Path */
    uint8_t  st_cfg_dp_in_60;
    uint8_t  st_cfg_dp_in_61;
    uint8_t  st_setup_iso_60;      /* BIS0 -> 0x60 LC3 */
    uint8_t  st_setup_iso_61;      /* BIS1 -> 0x61 LC3 */

    /* TDM1 live clock measurement WHILE BIG + 0x60/0x61 LC3 active! */
    uint32_t bis60_sck_hz;
    uint32_t bis60_ws_hz;
    uint8_t  pb6_pu_val;           /* PB6 IDR with pull-up while BIG active */
    uint8_t  pb6_pd_val;           /* PB6 IDR with pull-down while BIG active */
    uint8_t  st_cfg_dp_in_01;      /* Configure_Data_Path(Input, 0x01) */
    uint8_t  pad1;
    uint32_t pa4_hz;               /* Check PA4 just in case */

    /* LE_Read_ISO_TX_Sync on BIS0 (sample 1 and sample 2, 120 ms apart) */
    uint8_t  st_tx_sync_1;
    uint8_t  st_tx_sync_2;
    uint16_t tx_sync_seq_1;
    uint16_t tx_sync_seq_2;
    uint32_t tx_sync_ts_1;
    uint32_t tx_sync_ts_2;

    /* Phase B: HCI PCM Offload (0x00 / 0x01 / 0x1F) with LC3 */
    uint8_t  st_rm_iso_0;
    uint8_t  st_rm_iso_1;
    uint8_t  st_setup_iso_00;      /* BIS0 -> 0x00 LC3 */
    uint8_t  st_setup_iso_01;      /* BIS1 -> 0x01 LC3 */
    uint8_t  st_rm_iso_0_b;
    uint8_t  st_setup_iso_1f;      /* BIS0 -> 0x1F stereo HCI PCM LC3 */

    /* Phase C: 44.1 kHz Controller Delay probe (rate=0x10 and rate=0x07) */
    uint8_t  st_delay_44k_10;
    uint8_t  st_delay_44k_07;
    uint32_t delay_44k_min_us;
    uint32_t delay_44k_max_us;

    /* Phase D: UIPC Audio Route & SBC Codec Config + TDM1 clock check */
    uint8_t  st_term_big_cs;
    uint8_t  st_transcode_on;
    uint8_t  st_resample_on;
    uint8_t  st_uipc_open;
    uint8_t  st_uipc_route;
    uint8_t  uipc_route_ret_len;
    uint8_t  uipc_route_ret[16];
    uint8_t  st_uipc_codec;
    uint8_t  uipc_codec_ret_len;
    uint8_t  uipc_codec_ret[16];
    uint32_t uipc_sck_hz;
    uint32_t uipc_ws_hz;
    uint8_t  st_uipc_close;
    uint8_t  st_transcode_off;
} IF310_BisTestResult_t;

extern volatile IF310_BisTestResult_t g_if310_bis_test;

void IF310_BisTest_Init(void);
void IF310_BisTest_Start(void);

#ifdef __cplusplus
}
#endif

#endif /* IF310_BIS_TEST_H */
