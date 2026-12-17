/**
 * @file    if310_a2dp_offload.c
 * @brief   Hosted A2DP SBC decode offload via IF310 UIPC-over-HCI (0xFC8B)
 *          and 0xFC1C transcoder/resampler routing to MXTDM_0 (TDM1).
 *
 * Sequence (per docs/if310-vendor-commands.md & docs/if310-board-offload-results.md):
 *   1. 0xFC1C FC 00 00 01 01       (Transcoding / MXTDM_0 pair 00 = TDM1 ON)
 *   2. 0xFC1C FB <44.1?1:0> 00 00 00 (44.1->48 kHz SBC resampler)
 *   3. 0xFC8B 08 90 00             (UIPC_OPEN_REQ)
 *   4. 0xFC8B 03 90 00 ... (24 B)  (L2C_SYNC_TO_LITE_REQ: lcid, rcid, mtu, acl_handle)
 *   5. 0xFC8B 06 90 08 ... (10 B)  (AVDT_SYNC_TO_BTC_LITE_REQ: lcid, ssrc)
 *   6. 0xFC8B 05 90 17 ... (9 B)   (AUDIO_ROUTE_CONFIG_REQ: BTSNK -> I2S)
 *   7. 0xFC8B 05 90 13 ... (11 B)  (AUDIO_CODEC_CONFIG_REQ: SBC_DEC + live SBC params)
 *   8. 0xFC8B 05 90 0B ... (7 B)   (A2DP_START_REQ: lcid, mtu)
 *   9. Measure TDM1_SCK (PB3), TDM1_WS (PB6), and TDM1_DO (PC12) activity live!
 */

#define BTSTACK_FILE__ "if310_a2dp_offload.c"

#include "if310_a2dp_offload.h"
#include "stm32l4xx_hal.h"
#include "main.h"

#include "btstack_event.h"
#include "btstack_run_loop.h"
#include "classic/avdtp.h"
#include "hci.h"
#include "l2cap.h"

#include <string.h>

extern SAI_HandleTypeDef hsai_BlockB1;
extern SAI_HandleTypeDef hsai_BlockB2;

volatile IF310_A2dpOffload_t g_if310_offload;

static btstack_packet_callback_registration_t s_hci_cb;
static btstack_timer_source_t s_timer;
static uint8_t  s_cmd_buf[40];
static uint16_t s_wait_opcode = 0U;

enum {
    OFF_IDLE = 0,
    OFF_TRANSCODE_ON,
    OFF_RESAMPLE_ON,
    OFF_UIPC_OPEN,
    OFF_L2C_SYNC,
    OFF_AVDT_SYNC,
    OFF_ROUTE_CFG,
    OFF_CODEC_CFG,
    OFF_A2DP_START,
    OFF_DELAY_MEAS,
    OFF_MEAS_TDM1,
    OFF_ACTIVE,
    OFF_A2DP_STOP,
    OFF_UIPC_CLOSE,
    OFF_TRANSCODE_OFF,
    OFF_DONE_STOP
};

static inline void put_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
}

static inline void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
    p[2] = (uint8_t)((v >> 16) & 0xFFU);
    p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

/* Measure TDM1_SCK (PB3=TIM2_CH2), TDM1_WS (PB6=TIM4_CH1) over 100 ms
 * and TDM1_DO (PC12) rising edges over 50 ms. */
static void measure_tdm1_live(uint32_t *out_sck_hz, uint32_t *out_ws_hz, uint32_t *out_do_edges)
{
    (void)HAL_SAI_DeInit(&hsai_BlockB1);
    (void)HAL_SAI_DeInit(&hsai_BlockB2);

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_TIM2_CLK_ENABLE();
    __HAL_RCC_TIM4_CLK_ENABLE();

    GPIO_InitTypeDef g = {0};
    g.Pin       = GPIO_PIN_3;
    g.Mode      = GPIO_MODE_AF_PP;
    g.Pull      = GPIO_NOPULL;
    g.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Alternate = GPIO_AF1_TIM2;
    HAL_GPIO_Init(GPIOB, &g);

    g.Pin       = GPIO_PIN_6;
    g.Mode      = GPIO_MODE_AF_PP;
    g.Pull      = GPIO_NOPULL;
    g.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Alternate = GPIO_AF2_TIM4;
    HAL_GPIO_Init(GPIOB, &g);

    g.Pin       = GPIO_PIN_12;
    g.Mode      = GPIO_MODE_INPUT;
    g.Pull      = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOC, &g);

    TIM2->CR1   = 0U;
    TIM2->SMCR  = 0U;
    TIM2->CCMR1 = (1U << 8);             /* CC2S = 01 (TI2) */
    TIM2->CCER  = 0U;
    TIM2->SMCR  = (6U << 4) | 7U;        /* TS = TI2FP2, SMS = ExtClk1 */
    TIM2->PSC   = 0U;
    TIM2->ARR   = 0xFFFFFFFFUL;
    TIM2->EGR   = TIM_EGR_UG;
    TIM2->CNT   = 0U;

    TIM4->CR1   = 0U;
    TIM4->SMCR  = 0U;
    TIM4->CCMR1 = 1U;                    /* CC1S = 01 (TI1) */
    TIM4->CCER  = 0U;
    TIM4->SMCR  = (5U << 4) | 7U;        /* TS = TI1FP1, SMS = ExtClk1 */
    TIM4->PSC   = 0U;
    TIM4->ARR   = 0xFFFFU;
    TIM4->EGR   = TIM_EGR_UG;
    TIM4->CNT   = 0U;

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    /* 100 ms window for SCK + WS */
    uint32_t cycles_100ms = SystemCoreClock / 10U;
    TIM2->CR1 = TIM_CR1_CEN;
    TIM4->CR1 = TIM_CR1_CEN;
    uint32_t start = DWT->CYCCNT;
    while ((uint32_t)(DWT->CYCCNT - start) < cycles_100ms) {
        /* wait */
    }
    TIM2->CR1 = 0U;
    TIM4->CR1 = 0U;

    *out_sck_hz = TIM2->CNT * 10U;
    *out_ws_hz  = TIM4->CNT * 10U;

    /* 50 ms polling window for PC12 (TDM1_DO) rising edges */
    uint32_t cycles_50ms = SystemCoreClock / 20U;
    uint32_t edges = 0U;
    uint32_t prev  = GPIOC->IDR & GPIO_PIN_12;
    start = DWT->CYCCNT;
    while ((uint32_t)(DWT->CYCCNT - start) < cycles_50ms) {
        uint32_t cur = GPIOC->IDR & GPIO_PIN_12;
        if (cur && !prev) {
            edges++;
        }
        prev = cur;
    }
    *out_do_edges = edges;
}

static void send_raw_cmd(uint16_t opcode, const uint8_t *params, uint8_t len)
{
    s_cmd_buf[0] = (uint8_t)(opcode & 0xFFU);
    s_cmd_buf[1] = (uint8_t)((opcode >> 8) & 0xFFU);
    s_cmd_buf[2] = len;
    if ((len > 0U) && (params != NULL)) {
        memcpy(&s_cmd_buf[3], params, len);
    }
    s_wait_opcode = opcode;
    (void)hci_send_cmd_packet(s_cmd_buf, (int)(3U + len));

    btstack_run_loop_remove_timer(&s_timer);
    btstack_run_loop_set_timer(&s_timer, 1500U);
    btstack_run_loop_add_timer(&s_timer);
}

static void schedule_next(uint32_t delay_ms)
{
    btstack_run_loop_remove_timer(&s_timer);
    btstack_run_loop_set_timer(&s_timer, delay_ms);
    btstack_run_loop_add_timer(&s_timer);
}

static void run_step(void)
{
    uint8_t step = g_if310_offload.step;

    if (step == OFF_DELAY_MEAS) {
        g_if310_offload.step = OFF_MEAS_TDM1;
        schedule_next(250U);
        return;
    }
    if (step == OFF_MEAS_TDM1) {
        uint32_t sck = 0U, ws = 0U, do_edges = 0U;
        measure_tdm1_live(&sck, &ws, &do_edges);
        g_if310_offload.tdm1_sck_hz   = sck;
        g_if310_offload.tdm1_ws_hz    = ws;
        g_if310_offload.tdm1_do_edges = do_edges;
        g_if310_offload.step          = OFF_ACTIVE;
        return;
    }
    if ((step == OFF_IDLE) || (step == OFF_ACTIVE) || (step == OFF_DONE_STOP)) {
        return;
    }

    if (!hci_can_send_command_packet_now()) {
        schedule_next(20U);
        return;
    }

    uint8_t p[32];
    switch (step) {
        case OFF_TRANSCODE_ON: {
            /* 0xFC1C: transcoding routing on MXTDM_0 (pair 00 = TDM1), L=0, R=1, enable=1 */
            p[0] = 0xFCU; p[1] = 0x00U; p[2] = 0x00U; p[3] = 0x01U; p[4] = 0x01U;
            send_raw_cmd(0xFC1CU, p, 5U);
            break;
        }
        case OFF_RESAMPLE_ON: {
            /* 0xFC1C FB: SBC 44.1->48 kHz up-sampler (1 if 44.1 kHz), HFP=0, inv=0, rsvd=0 */
            p[0] = 0xFBU;
            p[1] = (g_if310_offload.sample_rate_hz == 44100U) ? 0x01U : 0x00U;
            p[2] = 0x00U; p[3] = 0x00U; p[4] = 0x00U;
            send_raw_cmd(0xFC1CU, p, 5U);
            break;
        }
        case OFF_UIPC_OPEN: {
            p[0] = 0x08U; p[1] = 0x90U; p[2] = 0x00U;
            send_raw_cmd(0xFC8BU, p, 3U);
            break;
        }
        case OFF_L2C_SYNC: {
            /* L2C_SYNC_TO_LITE_REQ (24 bytes, AOSP tL2C_SYNC_TO_LITE_REQ) */
            p[0] = 0x03U; p[1] = 0x90U; p[2] = 0x00U;
            put_le16(&p[3],  4U);                       /* light_xmit_quota */
            put_le16(&p[5],  1021U);                    /* acl_data_size */
            put_le16(&p[7],  0U);                       /* non_flushable_pbf */
            p[9]  = 0x02U;                              /* multi_av_data_cong_start */
            p[10] = 0x00U;                              /* multi_av_data_cong_end */
            p[11] = 0x04U;                              /* multi_av_data_cong_discard */
            p[12] = 0x01U;                              /* num_stream = 1 */
            put_le16(&p[13], g_if310_offload.lcid);     /* local_cid */
            put_le16(&p[15], g_if310_offload.rcid);     /* remote_cid */
            put_le16(&p[17], g_if310_offload.mtu);      /* out_mtu */
            put_le16(&p[19], g_if310_offload.acl_handle); /* ACL handle */
            put_le16(&p[21], 4U);                       /* link_xmit_quota */
            p[23] = 0x00U;                              /* is_flushable */
            send_raw_cmd(0xFC8BU, p, 24U);
            break;
        }
        case OFF_AVDT_SYNC: {
            /* AVDT_SYNC_TO_BTC_LITE_REQ (10 bytes): 06 90 08 01 <lcid16> <ssrc32> */
            p[0] = 0x06U; p[1] = 0x90U; p[2] = 0x08U; p[3] = 0x01U;
            put_le16(&p[4], g_if310_offload.lcid);
            put_le32(&p[6], g_if310_offload.ssrc);
            send_raw_cmd(0xFC8BU, p, 10U);
            break;
        }
        case OFF_ROUTE_CFG: {
            /* AUDIO_ROUTE_CONFIG_REQ: src=0x05(BTSNK), src_sf, out=0x20(I2S), codec_sf=0xFF, i2s_sf=0x04(48k), eq=0x06(bypass) */
            uint8_t src_sf = (g_if310_offload.sample_rate_hz == 44100U) ? 0x03U : 0x04U;
            p[0] = 0x05U; p[1] = 0x90U; p[2] = 0x17U;
            p[3] = 0x05U; p[4] = src_sf; p[5] = 0x20U;
            p[6] = 0xFFU; p[7] = 0x04U;  p[8] = 0x06U;
            send_raw_cmd(0xFC8BU, p, 9U);
            break;
        }
        case OFF_CODEC_CFG: {
            /* AUDIO_CODEC_CONFIG_REQ: codec=0x0002(SBC_DEC), sf, ch, blk, sub, alloc, max_bitpool */
            p[0] = 0x05U; p[1] = 0x90U; p[2] = 0x13U;
            p[3] = 0x02U; p[4] = 0x00U;
            p[5] = g_if310_offload.sbc_sf_idx;
            p[6] = g_if310_offload.sbc_ch_idx;
            p[7] = g_if310_offload.sbc_blk_idx;
            p[8] = g_if310_offload.sbc_sub_idx;
            p[9] = g_if310_offload.sbc_alloc_idx;
            p[10] = g_if310_offload.sbc_max_bitpool;
            send_raw_cmd(0xFC8BU, p, 11U);
            break;
        }
        case OFF_A2DP_START: {
            /* A2DP_START_REQ: 05 90 0B <lcid16> <mtu16> */
            p[0] = 0x05U; p[1] = 0x90U; p[2] = 0x0BU;
            put_le16(&p[3], g_if310_offload.lcid);
            put_le16(&p[5], g_if310_offload.mtu);
            send_raw_cmd(0xFC8BU, p, 7U);
            break;
        }
        case OFF_A2DP_STOP: {
            /* A2DP_STOP_REQ: 05 90 0D <lcid16> */
            p[0] = 0x05U; p[1] = 0x90U; p[2] = 0x0DU;
            put_le16(&p[3], g_if310_offload.lcid);
            send_raw_cmd(0xFC8BU, p, 5U);
            break;
        }
        case OFF_UIPC_CLOSE: {
            p[0] = 0x08U; p[1] = 0x90U; p[2] = 0x02U;
            send_raw_cmd(0xFC8BU, p, 3U);
            break;
        }
        case OFF_TRANSCODE_OFF: {
            p[0] = 0xFCU; p[1] = 0x00U; p[2] = 0x00U; p[3] = 0x01U; p[4] = 0x00U;
            send_raw_cmd(0xFC1CU, p, 5U);
            break;
        }
        default:
            break;
    }
}

static void timer_handler(btstack_timer_source_t *ts)
{
    (void)ts;
    if (s_wait_opcode != 0U) {
        /* Timeout waiting for Command Complete */
        s_wait_opcode = 0U;
        switch (g_if310_offload.step) {
            case OFF_TRANSCODE_ON:  g_if310_offload.st_transcode_on  = 0xFEU; break;
            case OFF_RESAMPLE_ON:   g_if310_offload.st_resample_on   = 0xFEU; break;
            case OFF_UIPC_OPEN:     g_if310_offload.st_uipc_open     = 0xFEU; break;
            case OFF_L2C_SYNC:      g_if310_offload.st_l2c_sync      = 0xFEU; break;
            case OFF_AVDT_SYNC:     g_if310_offload.st_avdt_sync     = 0xFEU; break;
            case OFF_ROUTE_CFG:     g_if310_offload.st_route_cfg     = 0xFEU; break;
            case OFF_CODEC_CFG:     g_if310_offload.st_codec_cfg     = 0xFEU; break;
            case OFF_A2DP_START:    g_if310_offload.st_a2dp_start    = 0xFEU; break;
            case OFF_A2DP_STOP:     g_if310_offload.st_a2dp_stop     = 0xFEU; break;
            case OFF_UIPC_CLOSE:    g_if310_offload.st_uipc_close    = 0xFEU; break;
            case OFF_TRANSCODE_OFF: g_if310_offload.st_transcode_off = 0xFEU; break;
            default: break;
        }
        if (g_if310_offload.step < OFF_ACTIVE) {
            g_if310_offload.state = 3U; /* FAILED */
            g_if310_offload.step  = OFF_IDLE;
        } else {
            g_if310_offload.step  = OFF_DONE_STOP;
            g_if310_offload.state = 4U; /* STOPPED */
        }
        return;
    }
    run_step();
}

static void copy_rsp(volatile uint8_t *dst, const uint8_t *src, uint8_t len)
{
    uint8_t n = (len > 12U) ? 12U : len;
    for (uint8_t i = 0U; i < n; i++) {
        dst[i] = src[i];
    }
}

static void hci_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    (void)channel;
    if (packet_type != HCI_EVENT_PACKET) {
        return;
    }

    uint8_t evt = hci_event_packet_get_type(packet);
    if ((evt == 0xFFU) && (g_if310_offload.state == 1U || g_if310_offload.state == 2U)) {
        g_if310_offload.uipc_vs_events++;
        return;
    }
    if (evt != HCI_EVENT_COMMAND_COMPLETE) {
        return;
    }

    uint16_t opcode = hci_event_command_complete_get_command_opcode(packet);
    if ((s_wait_opcode == 0U) || (opcode != s_wait_opcode)) {
        return;
    }

    btstack_run_loop_remove_timer(&s_timer);
    s_wait_opcode = 0U;

    const uint8_t *ret = hci_event_command_complete_get_return_parameters(packet);
    uint8_t ret_len    = (size > 5U) ? (uint8_t)(size - 5U) : 0U;
    uint8_t status     = (ret_len > 0U) ? ret[0] : 0xFFU;
    uint8_t step       = g_if310_offload.step;

    switch (step) {
        case OFF_TRANSCODE_ON:
            g_if310_offload.st_transcode_on = status;
            g_if310_offload.step = OFF_RESAMPLE_ON;
            break;
        case OFF_RESAMPLE_ON:
            g_if310_offload.st_resample_on = status;
            g_if310_offload.step = OFF_UIPC_OPEN;
            break;
        case OFF_UIPC_OPEN:
            g_if310_offload.st_uipc_open = status;
            g_if310_offload.step = OFF_L2C_SYNC;
            break;
        case OFF_L2C_SYNC:
            g_if310_offload.st_l2c_sync = status;
            copy_rsp(g_if310_offload.rsp_l2c, ret, ret_len);
            g_if310_offload.step = OFF_AVDT_SYNC;
            break;
        case OFF_AVDT_SYNC:
            g_if310_offload.st_avdt_sync = status;
            copy_rsp(g_if310_offload.rsp_avdt, ret, ret_len);
            g_if310_offload.step = OFF_ROUTE_CFG;
            break;
        case OFF_ROUTE_CFG:
            g_if310_offload.st_route_cfg = status;
            copy_rsp(g_if310_offload.rsp_route, ret, ret_len);
            g_if310_offload.step = OFF_CODEC_CFG;
            break;
        case OFF_CODEC_CFG:
            g_if310_offload.st_codec_cfg = status;
            copy_rsp(g_if310_offload.rsp_codec, ret, ret_len);
            g_if310_offload.step = OFF_A2DP_START;
            break;
        case OFF_A2DP_START:
            g_if310_offload.st_a2dp_start = status;
            copy_rsp(g_if310_offload.rsp_start, ret, ret_len);
            if (status == 0U) {
                g_if310_offload.offload_active = 1U;
                g_if310_offload.state          = 2U; /* OFFLOAD_ACTIVE */
            } else {
                g_if310_offload.state          = 3U; /* FAILED */
            }
            /* Always measure TDM1 pins 250 ms after A2DP_START to confirm clock/data */
            g_if310_offload.step = OFF_DELAY_MEAS;
            break;
        case OFF_A2DP_STOP:
            g_if310_offload.st_a2dp_stop = status;
            g_if310_offload.step = OFF_UIPC_CLOSE;
            break;
        case OFF_UIPC_CLOSE:
            g_if310_offload.st_uipc_close = status;
            g_if310_offload.step = OFF_TRANSCODE_OFF;
            break;
        case OFF_TRANSCODE_OFF:
            g_if310_offload.st_transcode_off = status;
            g_if310_offload.step  = OFF_DONE_STOP;
            g_if310_offload.state = 4U; /* STOPPED */
            return;
        default:
            return;
    }

    schedule_next(15U);
}

void IF310_A2dpOffload_Init(void)
{
    memset((void *)&g_if310_offload, 0, sizeof(g_if310_offload));
    g_if310_offload.magic           = IF310_OFFLOAD_MAGIC;
    g_if310_offload.st_transcode_on = 0xFFU;
    g_if310_offload.st_resample_on  = 0xFFU;
    g_if310_offload.st_uipc_open    = 0xFFU;
    g_if310_offload.st_l2c_sync     = 0xFFU;
    g_if310_offload.st_avdt_sync    = 0xFFU;
    g_if310_offload.st_route_cfg    = 0xFFU;
    g_if310_offload.st_codec_cfg    = 0xFFU;
    g_if310_offload.st_a2dp_start   = 0xFFU;
    g_if310_offload.st_a2dp_stop    = 0xFFU;
    g_if310_offload.st_uipc_close   = 0xFFU;
    g_if310_offload.st_transcode_off = 0xFFU;

    /* Default SBC config in case SetSbcConfig isn't called before first packet */
    g_if310_offload.sample_rate_hz  = 44100U;
    g_if310_offload.sbc_sf_idx      = 2U; /* 44.1 kHz */
    g_if310_offload.sbc_ch_idx      = 3U; /* Joint Stereo */
    g_if310_offload.sbc_blk_idx     = 3U; /* 16 blocks */
    g_if310_offload.sbc_sub_idx     = 1U; /* 8 subbands */
    g_if310_offload.sbc_alloc_idx   = 0U; /* Loudness */
    g_if310_offload.sbc_max_bitpool = 53U;

    s_hci_cb.callback = &hci_handler;
    hci_add_event_handler(&s_hci_cb);
    btstack_run_loop_set_timer_handler(&s_timer, &timer_handler);
}

void IF310_A2dpOffload_SetSbcConfig(uint32_t sample_rate_hz,
                                    uint8_t  channel_mode,
                                    uint8_t  block_length,
                                    uint8_t  subbands,
                                    uint8_t  alloc_method,
                                    uint8_t  max_bitpool)
{
    g_if310_offload.sample_rate_hz = sample_rate_hz;
    if      (sample_rate_hz == 16000U) g_if310_offload.sbc_sf_idx = 0U;
    else if (sample_rate_hz == 32000U) g_if310_offload.sbc_sf_idx = 1U;
    else if (sample_rate_hz == 48000U) g_if310_offload.sbc_sf_idx = 3U;
    else                               g_if310_offload.sbc_sf_idx = 2U; /* 44.1 kHz */

    /* BTstack AVDTP_CHANNEL_MODE_MONO=1, DUAL=2, STEREO=4, JOINT_STEREO=8 (or enum 0..3) */
    if      (channel_mode == AVDTP_SBC_MONO)         g_if310_offload.sbc_ch_idx = 0U;
    else if (channel_mode == AVDTP_SBC_DUAL_CHANNEL) g_if310_offload.sbc_ch_idx = 1U;
    else if (channel_mode == AVDTP_SBC_STEREO)       g_if310_offload.sbc_ch_idx = 2U;
    else                                             g_if310_offload.sbc_ch_idx = 3U;

    if      (block_length == 4U)  g_if310_offload.sbc_blk_idx = 0U;
    else if (block_length == 8U)  g_if310_offload.sbc_blk_idx = 1U;
    else if (block_length == 12U) g_if310_offload.sbc_blk_idx = 2U;
    else                          g_if310_offload.sbc_blk_idx = 3U;

    g_if310_offload.sbc_sub_idx     = (subbands == 4U) ? 0U : 1U;
    g_if310_offload.sbc_alloc_idx   = (alloc_method == AVDTP_SBC_ALLOCATION_METHOD_SNR) ? 1U : 0U;
    g_if310_offload.sbc_max_bitpool = (max_bitpool > 0U) ? max_bitpool : 53U;
}

void IF310_A2dpOffload_OnFirstMediaPacket(uint8_t  local_seid,
                                          uint16_t fallback_acl_handle,
                                          uint32_t rtp_ssrc)
{
    if (g_if310_offload.state != 0U && g_if310_offload.state != 4U) {
        return; /* Already handed off or in progress */
    }

    avdtp_stream_endpoint_t *ep = avdtp_get_stream_endpoint_for_seid(local_seid);
    uint16_t lcid = (ep != NULL) ? ep->l2cap_media_cid : 0U;
    uint16_t hdl  = (ep != NULL && ep->media_con_handle != 0U) ? ep->media_con_handle : fallback_acl_handle;
    uint16_t rcid = (lcid != 0U) ? l2cap_get_remote_cid_for_local_cid(lcid) : 0U;
    uint16_t mtu  = (lcid != 0U) ? l2cap_get_remote_mtu_for_local_cid(lcid) : 672U;
    if (mtu == 0U) {
        mtu = 672U;
    }

    g_if310_offload.acl_handle          = hdl;
    g_if310_offload.lcid                = lcid;
    g_if310_offload.rcid                = rcid;
    g_if310_offload.mtu                 = mtu;
    g_if310_offload.ssrc                = rtp_ssrc;
    g_if310_offload.pkts_before_offload = 1U;
    g_if310_offload.pkts_after_offload  = 0U;
    g_if310_offload.offload_active      = 0U;
    g_if310_offload.tdm1_sck_hz         = 0U;
    g_if310_offload.tdm1_ws_hz          = 0U;
    g_if310_offload.tdm1_do_edges       = 0U;
    g_if310_offload.state               = 1U; /* HANDOFF_BUSY */
    g_if310_offload.step                = OFF_TRANSCODE_ON;
    s_wait_opcode                       = 0U;

    schedule_next(10U);
}

void IF310_A2dpOffload_OnMediaPacket(void)
{
    if (g_if310_offload.offload_active) {
        g_if310_offload.pkts_after_offload++;
    } else if (g_if310_offload.state == 1U) {
        g_if310_offload.pkts_before_offload++;
    }
}

void IF310_A2dpOffload_Stop(void)
{
    if ((g_if310_offload.state == 0U) || (g_if310_offload.state == 4U)) {
        return;
    }
    btstack_run_loop_remove_timer(&s_timer);
    s_wait_opcode                  = 0U;
    g_if310_offload.offload_active = 0U;
    g_if310_offload.step           = OFF_A2DP_STOP;
    schedule_next(10U);
}
