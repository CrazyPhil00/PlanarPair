/**
 * @file    if310_bis_test.c
 * @brief   Live hardware verification of IF310 LE Audio BIG/BIS LC3 offload,
 *          TDM1 (MXTDM_0 = 0x60/0x61) clock direction & frequency measurement,
 *          HCI PCM offload (0x00/0x01), 44.1 kHz capability, and UIPC audio route/codec config.
 */

#define BTSTACK_FILE__ "if310_bis_test.c"

#include "if310_bis_test.h"
#include "stm32l4xx_hal.h"
#include "main.h"

#include "btstack_event.h"
#include "btstack_run_loop.h"
#include "hci.h"

#include <string.h>

extern SAI_HandleTypeDef hsai_BlockB1;

volatile IF310_BisTestResult_t g_if310_bis_test;

static btstack_packet_callback_registration_t s_hci_cb;
static btstack_timer_source_t s_timer;
static uint8_t  s_cmd_buf[40];
static uint16_t s_wait_opcode = 0U;
static uint8_t  s_wait_big_evt = 0U;

/* Infineon LC3 LTV codec config: 48 kHz (0x20), 10 ms (0x02), 100 octets (0x0064) */
static const uint8_t s_ifx_lc3_48k_100b[11] = {
    0x03U, 0x01U, 0x20U, 0x00U,
    0x02U, 0x02U, 0x02U,
    0x03U, 0x04U, 0x64U, 0x00U
};

/* ============================================================================
 * Exact Hardware Timer Measurement of TDM1_SCK (PB3 = TIM2_CH2 AF1)
 * and TDM1_WS (PB6 = TIM4_CH1 AF2) — zero aliasing up to 40 MHz!
 * ========================================================================= */
static void measure_tdm1_clocks(uint32_t *out_sck_hz, uint32_t *out_ws_hz)
{
    (void)HAL_SAI_DeInit(&hsai_BlockB1);

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_TIM2_CLK_ENABLE();
    __HAL_RCC_TIM4_CLK_ENABLE();

    /* PB3 -> TIM2_CH2 (AF1), PB6 -> TIM4_CH1 (AF2), PB5 -> floating input */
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

    g.Pin       = GPIO_PIN_5;
    g.Mode      = GPIO_MODE_INPUT;
    g.Pull      = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOB, &g);

    /* Configure TIM2 as 32-bit External Clock Mode 1 on TI2FP2 (PB3 rising edges) */
    TIM2->CR1   = 0U;
    TIM2->SMCR  = 0U;
    TIM2->CCMR1 = (1U << 8);             /* CC2S = 01 (TI2), IC2F = 0 (no filter) */
    TIM2->CCER  = 0U;                    /* Rising edge on TI2FP2 */
    TIM2->SMCR  = (6U << 4) | 7U;        /* TS = 110 (TI2FP2), SMS = 111 (ExtClk1) */
    TIM2->PSC   = 0U;
    TIM2->ARR   = 0xFFFFFFFFUL;
    TIM2->EGR   = TIM_EGR_UG;
    TIM2->CNT   = 0U;

    /* Configure TIM4 as 16-bit External Clock Mode 1 on TI1FP1 (PB6 rising edges) */
    TIM4->CR1   = 0U;
    TIM4->SMCR  = 0U;
    TIM4->CCMR1 = 1U;                    /* CC1S = 01 (TI1), IC1F = 0 (no filter) */
    TIM4->CCER  = 0U;                    /* Rising edge on TI1FP1 */
    TIM4->SMCR  = (5U << 4) | 7U;        /* TS = 101 (TI1FP1), SMS = 111 (ExtClk1) */
    TIM4->PSC   = 0U;
    TIM4->ARR   = 0xFFFFU;
    TIM4->EGR   = TIM_EGR_UG;
    TIM4->CNT   = 0U;

    /* Measure for exactly 100.000 ms using DWT CYCCNT (79.872 MHz) */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    uint32_t cycles = SystemCoreClock / 10U; /* 100 ms */

    TIM2->CR1 = TIM_CR1_CEN;
    TIM4->CR1 = TIM_CR1_CEN;
    uint32_t start = DWT->CYCCNT;
    while ((uint32_t)(DWT->CYCCNT - start) < cycles) {
        /* wait */
    }
    TIM2->CR1 = 0U;
    TIM4->CR1 = 0U;

    *out_sck_hz = TIM2->CNT * 10U;
    *out_ws_hz  = TIM4->CNT * 10U;
}

static void probe_pb6_and_pa4(void)
{
    GPIO_InitTypeDef g = {0};
    g.Pin   = GPIO_PIN_6;
    g.Mode  = GPIO_MODE_INPUT;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;

    g.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOB, &g);
    for (volatile int i = 0; i < 1000; i++) {}
    g_if310_bis_test.pb6_pu_val = (GPIOB->IDR & GPIO_PIN_6) ? 1U : 0U;

    g.Pull = GPIO_PULLDOWN;
    HAL_GPIO_Init(GPIOB, &g);
    for (volatile int i = 0; i < 1000; i++) {}
    g_if310_bis_test.pb6_pd_val = (GPIOB->IDR & GPIO_PIN_6) ? 1U : 0U;

    /* Check PA4 for any toggling over 5 ms */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    g.Pin  = GPIO_PIN_4;
    g.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &g);
    uint32_t cycles = (SystemCoreClock / 1000U) * 5U;
    uint32_t edges  = 0U;
    uint32_t prev   = GPIOA->IDR & GPIO_PIN_4;
    uint32_t start  = DWT->CYCCNT;
    while ((uint32_t)(DWT->CYCCNT - start) < cycles) {
        uint32_t cur = GPIOA->IDR & GPIO_PIN_4;
        if (cur && !prev) { edges++; }
        prev = cur;
    }
    g_if310_bis_test.pa4_hz = edges * 200U;
}
/* ============================================================================
 * State Machine Steps
 * ========================================================================= */
enum {
    ST_IDLE = 0,
    ST_MEASURE_IDLE,
    ST_SET_HOST_FEAT,
    ST_EXT_ADV_PARAM,
    ST_PER_ADV_PARAM,
    ST_PER_ADV_EN,
    ST_EXT_ADV_EN,
    ST_CREATE_BIG,
    ST_WAIT_BIG_COMPLETE,
    ST_CFG_DP_IN_60,
    ST_CFG_DP_IN_61,
    ST_SETUP_ISO_60,
    ST_SETUP_ISO_61,
    ST_DELAY_BEFORE_TDM_MEAS,
    ST_MEASURE_TDM_BIS60,
    ST_TX_SYNC_1,
    ST_DELAY_TX_SYNC,
    ST_TX_SYNC_2,
    ST_RM_ISO_0,
    ST_RM_ISO_1,
    ST_CFG_DP_IN_01,
    ST_SETUP_ISO_00,
    ST_SETUP_ISO_01,
    ST_RM_ISO_0_B,
    ST_SETUP_ISO_1F,
    ST_DELAY_44K_10,
    ST_DELAY_44K_07,
    ST_TERM_BIG,
    ST_DELAY_AFTER_TERM,
    ST_TRANSCODE_ON,
    ST_RESAMPLE_ON,
    ST_UIPC_OPEN,
    ST_UIPC_ROUTE,
    ST_UIPC_CODEC,
    ST_DELAY_UIPC_TDM,
    ST_MEASURE_TDM_UIPC,
    ST_UIPC_CLOSE,
    ST_TRANSCODE_OFF,
    ST_DONE
};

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
    if (!g_if310_bis_test.started || g_if310_bis_test.done) {
        return;
    }

    uint8_t step = g_if310_bis_test.step;

    /* Non-HCI steps */
    if (step == ST_MEASURE_IDLE) {
        uint32_t sck = 0U, ws = 0U;
        measure_tdm1_clocks(&sck, &ws);
        g_if310_bis_test.idle_sck_hz = sck;
        g_if310_bis_test.idle_ws_hz  = ws;
        g_if310_bis_test.step = ST_SET_HOST_FEAT;
        schedule_next(20U);
        return;
    }
    if (step == ST_DELAY_BEFORE_TDM_MEAS) {
        g_if310_bis_test.step = ST_MEASURE_TDM_BIS60;
        schedule_next(150U);
        return;
    }
    if (step == ST_MEASURE_TDM_BIS60) {
        uint32_t sck = 0U, ws = 0U;
        measure_tdm1_clocks(&sck, &ws);
        g_if310_bis_test.bis60_sck_hz = sck;
        g_if310_bis_test.bis60_ws_hz  = ws;
        probe_pb6_and_pa4();
        g_if310_bis_test.step = ST_TX_SYNC_1;
        schedule_next(20U);
        return;
    }
    if (step == ST_DELAY_TX_SYNC) {
        g_if310_bis_test.step = ST_TX_SYNC_2;
        schedule_next(120U);
        return;
    }
    if (step == ST_DELAY_AFTER_TERM) {
        g_if310_bis_test.step = ST_TRANSCODE_ON;
        schedule_next(150U);
        return;
    }
    if (step == ST_DELAY_UIPC_TDM) {
        g_if310_bis_test.step = ST_MEASURE_TDM_UIPC;
        schedule_next(150U);
        return;
    }
    if (step == ST_MEASURE_TDM_UIPC) {
        uint32_t sck = 0U, ws = 0U;
        measure_tdm1_clocks(&sck, &ws);
        g_if310_bis_test.uipc_sck_hz = sck;
        g_if310_bis_test.uipc_ws_hz  = ws;
        g_if310_bis_test.step = ST_UIPC_CLOSE;
        schedule_next(20U);
        return;
    }
    if (step == ST_DONE) {
        g_if310_bis_test.done = 1U;
        return;
    }

    if (!hci_can_send_command_packet_now()) {
        schedule_next(30U);
        return;
    }

    switch (step) {
        case ST_SET_HOST_FEAT: {
            const uint8_t p[2] = { 32U, 1U };
            send_raw_cmd(0x2074U, p, sizeof(p));
            break;
        }
        case ST_EXT_ADV_PARAM: {
            const uint8_t p[25] = {
                0x00U,                   /* Adv_Handle */
                0x00U, 0x00U,            /* Non-connectable, non-scannable undirected */
                0x60U, 0x00U, 0x00U,     /* Min interval 60 ms */
                0x60U, 0x00U, 0x00U,     /* Max interval 60 ms */
                0x07U,                   /* Channel map 37/38/39 */
                0x00U,                   /* Own addr Public */
                0x00U,                   /* Peer addr type */
                0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, /* Peer addr */
                0x00U,                   /* Filter policy */
                0x7FU,                   /* TX power no pref */
                0x01U,                   /* Primary PHY 1M */
                0x00U,                   /* Max skip */
                0x02U,                   /* Secondary PHY 2M */
                0x00U,                   /* SID */
                0x00U                    /* Scan req notif disable */
            };
            send_raw_cmd(0x2036U, p, sizeof(p));
            break;
        }
        case ST_PER_ADV_PARAM: {
            const uint8_t p[7] = {
                0x00U,        /* Adv_Handle */
                0x30U, 0x00U, /* Min 60 ms (48 * 1.25 ms) */
                0x30U, 0x00U, /* Max 60 ms */
                0x00U, 0x00U  /* Properties */
            };
            send_raw_cmd(0x203EU, p, sizeof(p));
            break;
        }
        case ST_PER_ADV_EN: {
            const uint8_t p[2] = { 0x01U, 0x00U };
            send_raw_cmd(0x2040U, p, sizeof(p));
            break;
        }
        case ST_EXT_ADV_EN: {
            const uint8_t p[6] = { 0x01U, 0x01U, 0x00U, 0x00U, 0x00U, 0x00U };
            send_raw_cmd(0x2039U, p, sizeof(p));
            break;
        }
        case ST_CREATE_BIG: {
            uint8_t p[31];
            memset(p, 0, sizeof(p));
            p[0]  = 0x00U; /* BIG_Handle */
            p[1]  = 0x00U; /* Adv_Handle */
            p[2]  = 0x02U; /* Num_BIS = 2 (stereo L+R) */
            p[3]  = 0x10U; p[4] = 0x27U; p[5] = 0x00U; /* SDU_Interval = 10000 us */
            p[6]  = 0x64U; p[7] = 0x00U;               /* Max_SDU = 100 octets */
            p[8]  = 0x14U; p[9] = 0x00U;               /* Max_Transport_Latency = 20 ms */
            p[10] = 0x02U; /* RTN = 2 */
            p[11] = 0x02U; /* PHY = LE 2M */
            p[12] = 0x00U; /* Packing = Sequential */
            p[13] = 0x00U; /* Framing = Unframed */
            p[14] = 0x00U; /* Encryption = Unencrypted */
            s_wait_big_evt = 1U;
            send_raw_cmd(0x2068U, p, sizeof(p));
            break;
        }
        case ST_CFG_DP_IN_60: {
            const uint8_t p[3] = { 0x00U, 0x60U, 0x00U };
            send_raw_cmd(0x0C83U, p, sizeof(p));
            break;
        }
        case ST_CFG_DP_IN_61: {
            const uint8_t p[3] = { 0x00U, 0x61U, 0x00U };
            send_raw_cmd(0x0C83U, p, sizeof(p));
            break;
        }
        case ST_CFG_DP_IN_01: {
            const uint8_t p[3] = { 0x00U, 0x01U, 0x00U };
            send_raw_cmd(0x0C83U, p, sizeof(p));
            break;
        }
        case ST_SETUP_ISO_60:
        case ST_SETUP_ISO_61:
        case ST_SETUP_ISO_00:
        case ST_SETUP_ISO_01:
        case ST_SETUP_ISO_1F: {
            uint16_t handle = (step == ST_SETUP_ISO_61 || step == ST_SETUP_ISO_01)
                                  ? g_if310_bis_test.bis_handle[1]
                                  : g_if310_bis_test.bis_handle[0];
            uint8_t dp_id = 0x60U;
            if (step == ST_SETUP_ISO_61)      { dp_id = 0x61U; }
            else if (step == ST_SETUP_ISO_00) { dp_id = 0x00U; }
            else if (step == ST_SETUP_ISO_01) { dp_id = 0x01U; }
            else if (step == ST_SETUP_ISO_1F) { dp_id = 0x1FU; }

            uint8_t p[24];
            p[0]  = (uint8_t)(handle & 0xFFU);
            p[1]  = (uint8_t)(handle >> 8);
            p[2]  = 0x00U; /* Direction: Input (Host -> Controller, LC3 Encode) */
            p[3]  = dp_id;
            p[4]  = 0x06U; p[5] = 0x00U; p[6] = 0x00U; p[7] = 0x00U; p[8] = 0x00U; /* LC3 */
            p[9]  = 0xB8U; p[10] = 0x88U; p[11] = 0x00U; /* Controller_Delay = 35000 us */
            p[12] = sizeof(s_ifx_lc3_48k_100b);
            memcpy(&p[13], s_ifx_lc3_48k_100b, sizeof(s_ifx_lc3_48k_100b));
            send_raw_cmd(0x206EU, p, sizeof(p));
            break;
        }
        case ST_TX_SYNC_1:
        case ST_TX_SYNC_2: {
            uint16_t handle = g_if310_bis_test.bis_handle[0];
            uint8_t p[2] = { (uint8_t)(handle & 0xFFU), (uint8_t)(handle >> 8) };
            send_raw_cmd(0x2061U, p, sizeof(p));
            break;
        }
        case ST_RM_ISO_0:
        case ST_RM_ISO_1:
        case ST_RM_ISO_0_B: {
            uint16_t handle = (step == ST_RM_ISO_1)
                                  ? g_if310_bis_test.bis_handle[1]
                                  : g_if310_bis_test.bis_handle[0];
            uint8_t p[3] = { (uint8_t)(handle & 0xFFU), (uint8_t)(handle >> 8), 0x01U };
            send_raw_cmd(0x206FU, p, sizeof(p));
            break;
        }
        case ST_DELAY_44K_10:
        case ST_DELAY_44K_07: {
            uint8_t rate = (step == ST_DELAY_44K_10) ? 0x10U : 0x07U;
            uint8_t p[19] = {
                0x06U, 0x00U, 0x00U, 0x00U, 0x00U, 0x03U, 0x00U, /* LC3, LE BIS, Input */
                0x0BU,
                0x03U, 0x01U, rate, 0x00U,
                0x02U, 0x02U, 0x02U,
                0x03U, 0x04U, 0x64U, 0x00U
            };
            send_raw_cmd(0x100FU, p, sizeof(p));
            break;
        }
        case ST_TERM_BIG: {
            const uint8_t p[2] = { 0x00U, 0x16U };
            send_raw_cmd(0x206AU, p, sizeof(p));
            break;
        }
        case ST_TRANSCODE_ON: {
            const uint8_t p[5] = { 0xFCU, 0x00U, 0x00U, 0x01U, 0x01U };
            send_raw_cmd(0xFC1CU, p, sizeof(p));
            break;
        }
        case ST_RESAMPLE_ON: {
            const uint8_t p[5] = { 0xFBU, 0x01U, 0x00U, 0x00U, 0x00U };
            send_raw_cmd(0xFC1CU, p, sizeof(p));
            break;
        }
        case ST_UIPC_OPEN: {
            const uint8_t p[3] = { 0x08U, 0x90U, 0x00U };
            send_raw_cmd(0xFC8BU, p, sizeof(p));
            break;
        }
        case ST_UIPC_ROUTE: {
            /* 05 90 17 <src=0x05 BTSNK> <src_sf=0x04 48k> <out=0x20 I2S> <out_codec_sf=0xFF> <out_i2s_sf=0x04 48k> <eq=0x06 bypass> */
            const uint8_t p[9] = { 0x05U, 0x90U, 0x17U, 0x05U, 0x04U, 0x20U, 0xFFU, 0x04U, 0x06U };
            send_raw_cmd(0xFC8BU, p, sizeof(p));
            break;
        }
        case ST_UIPC_CODEC: {
            /* 05 90 13 <codec=0x0002 SBC_DEC> <sf=3 48k> <ch=3 JS> <blk=3 16> <sub=1 8> <alloc=0 loudness> <bitpool=53> */
            const uint8_t p[11] = { 0x05U, 0x90U, 0x13U, 0x02U, 0x00U, 0x03U, 0x03U, 0x03U, 0x01U, 0x00U, 53U };
            send_raw_cmd(0xFC8BU, p, sizeof(p));
            break;
        }
        case ST_UIPC_CLOSE: {
            const uint8_t p[3] = { 0x08U, 0x90U, 0x02U };
            send_raw_cmd(0xFC8BU, p, sizeof(p));
            break;
        }
        case ST_TRANSCODE_OFF: {
            const uint8_t p[5] = { 0xFCU, 0x00U, 0x00U, 0x01U, 0x00U };
            send_raw_cmd(0xFC1CU, p, sizeof(p));
            break;
        }
        default:
            g_if310_bis_test.done = 1U;
            break;
    }
}

static void timer_handler(btstack_timer_source_t *ts)
{
    (void)ts;
    if (!g_if310_bis_test.started || g_if310_bis_test.done) {
        return;
    }

    /* Handle command or BIG-complete timeout */
    if ((s_wait_opcode != 0U) || (g_if310_bis_test.step == ST_WAIT_BIG_COMPLETE)) {
        g_if310_bis_test.error_step = g_if310_bis_test.step;
        s_wait_opcode = 0U;
        s_wait_big_evt = 0U;
        /* Skip to Phase C/D if BIG creation failed */
        if (g_if310_bis_test.step <= ST_WAIT_BIG_COMPLETE) {
            g_if310_bis_test.step = ST_DELAY_44K_10;
        } else {
            g_if310_bis_test.step++;
        }
    }

    run_step();
}

static void hci_handler(uint8_t packet_type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    (void)channel;

    if ((packet_type != HCI_EVENT_PACKET) || !g_if310_bis_test.started || g_if310_bis_test.done) {
        return;
    }

    uint8_t evt = hci_event_packet_get_type(packet);

    /* Capture LE_Create_BIG_Complete (0x3E subevent 0x1B) */
    if ((evt == HCI_EVENT_LE_META) && (size >= 18U) && (packet[2] == 0x1BU)) {
        g_if310_bis_test.big_complete_rx = 1U;
        g_if310_bis_test.big_status      = packet[3];
        g_if310_bis_test.big_handle      = packet[4];
        g_if310_bis_test.big_sync_delay_us =
            (uint32_t)packet[5] | ((uint32_t)packet[6] << 8) | ((uint32_t)packet[7] << 16);
        g_if310_bis_test.big_transport_latency_us =
            (uint32_t)packet[8] | ((uint32_t)packet[9] << 8) | ((uint32_t)packet[10] << 16);
        g_if310_bis_test.big_phy = packet[11];
        g_if310_bis_test.big_nse = packet[12];
        g_if310_bis_test.big_bn  = packet[13];
        g_if310_bis_test.big_pto = packet[14];
        g_if310_bis_test.big_irc = packet[15];
        g_if310_bis_test.big_max_pdu = (uint16_t)packet[16] | ((uint16_t)packet[17] << 8);
        if (size >= 21U) {
            g_if310_bis_test.big_iso_interval = (uint16_t)packet[18] | ((uint16_t)packet[19] << 8);
            g_if310_bis_test.num_bis          = packet[20];
            if ((g_if310_bis_test.num_bis >= 1U) && (size >= 23U)) {
                g_if310_bis_test.bis_handle[0] = (uint16_t)packet[21] | ((uint16_t)packet[22] << 8);
            }
            if ((g_if310_bis_test.num_bis >= 2U) && (size >= 25U)) {
                g_if310_bis_test.bis_handle[1] = (uint16_t)packet[23] | ((uint16_t)packet[24] << 8);
            }
        }
        s_wait_big_evt = 0U;
        if (g_if310_bis_test.step == ST_WAIT_BIG_COMPLETE) {
            g_if310_bis_test.step = (g_if310_bis_test.big_status == 0U) ? ST_CFG_DP_IN_60 : ST_DELAY_44K_10;
            schedule_next(30U);
        }
        return;
    }

    if (s_wait_opcode == 0U) {
        return;
    }

    uint16_t opcode = 0U;
    uint8_t  status = 0xFFU;
    const uint8_t *ret = NULL;
    uint8_t  ret_len = 0U;

    if (evt == HCI_EVENT_COMMAND_COMPLETE) {
        opcode = hci_event_command_complete_get_command_opcode(packet);
        if (opcode != s_wait_opcode) {
            return;
        }
        ret_len = (size > 5U) ? (uint8_t)(size - 5U) : 0U;
        ret     = &packet[5];
        status  = (ret_len > 0U) ? ret[0] : 0xFFU;
    } else if (evt == HCI_EVENT_COMMAND_STATUS) {
        opcode = hci_event_command_status_get_command_opcode(packet);
        if (opcode != s_wait_opcode) {
            return;
        }
        status = hci_event_command_status_get_status(packet);
    } else {
        return;
    }

    s_wait_opcode = 0U;
    uint8_t step = g_if310_bis_test.step;

    switch (step) {
        case ST_SET_HOST_FEAT: g_if310_bis_test.st_set_host_feat = status; break;
        case ST_EXT_ADV_PARAM: g_if310_bis_test.st_ext_adv_param = status; break;
        case ST_PER_ADV_PARAM: g_if310_bis_test.st_per_adv_param = status; break;
        case ST_PER_ADV_EN:    g_if310_bis_test.st_per_adv_en    = status; break;
        case ST_EXT_ADV_EN:    g_if310_bis_test.st_ext_adv_en    = status; break;
        case ST_CREATE_BIG:
            g_if310_bis_test.st_create_big_cs = status;
            if (status == 0U) {
                g_if310_bis_test.step = ST_WAIT_BIG_COMPLETE;
                schedule_next(2000U); /* Wait up to 2 s for LE_Create_BIG_Complete */
                return;
            } else {
                g_if310_bis_test.step = ST_DELAY_44K_10;
                schedule_next(30U);
                return;
            }
        case ST_CFG_DP_IN_60:  g_if310_bis_test.st_cfg_dp_in_60  = status; break;
        case ST_CFG_DP_IN_61:  g_if310_bis_test.st_cfg_dp_in_61  = status; break;
        case ST_SETUP_ISO_60:  g_if310_bis_test.st_setup_iso_60  = status; break;
        case ST_SETUP_ISO_61:  g_if310_bis_test.st_setup_iso_61  = status; break;
        case ST_TX_SYNC_1:
            g_if310_bis_test.st_tx_sync_1 = status;
            if ((status == 0U) && (ret_len >= 9U)) {
                g_if310_bis_test.tx_sync_seq_1 = (uint16_t)ret[3] | ((uint16_t)ret[4] << 8);
                g_if310_bis_test.tx_sync_ts_1  = (uint32_t)ret[5] | ((uint32_t)ret[6] << 8)
                                               | ((uint32_t)ret[7] << 16) | ((uint32_t)ret[8] << 24);
            }
            break;
        case ST_TX_SYNC_2:
            g_if310_bis_test.st_tx_sync_2 = status;
            if ((status == 0U) && (ret_len >= 9U)) {
                g_if310_bis_test.tx_sync_seq_2 = (uint16_t)ret[3] | ((uint16_t)ret[4] << 8);
                g_if310_bis_test.tx_sync_ts_2  = (uint32_t)ret[5] | ((uint32_t)ret[6] << 8)
                                               | ((uint32_t)ret[7] << 16) | ((uint32_t)ret[8] << 24);
            }
            break;
        case ST_RM_ISO_0:      g_if310_bis_test.st_rm_iso_0      = status; break;
        case ST_RM_ISO_1:      g_if310_bis_test.st_rm_iso_1      = status; break;
        case ST_CFG_DP_IN_01:  g_if310_bis_test.st_cfg_dp_in_01  = status; break;
        case ST_SETUP_ISO_00:  g_if310_bis_test.st_setup_iso_00  = status; break;
        case ST_SETUP_ISO_01:  g_if310_bis_test.st_setup_iso_01  = status; break;
        case ST_RM_ISO_0_B:    g_if310_bis_test.st_rm_iso_0_b    = status; break;
        case ST_SETUP_ISO_1F:  g_if310_bis_test.st_setup_iso_1f  = status; break;
        case ST_DELAY_44K_10:
            g_if310_bis_test.st_delay_44k_10 = status;
            if ((status == 0U) && (ret_len >= 7U)) {
                g_if310_bis_test.delay_44k_min_us =
                    (uint32_t)ret[1] | ((uint32_t)ret[2] << 8) | ((uint32_t)ret[3] << 16);
                g_if310_bis_test.delay_44k_max_us =
                    (uint32_t)ret[4] | ((uint32_t)ret[5] << 8) | ((uint32_t)ret[6] << 16);
            }
            break;
        case ST_DELAY_44K_07:
            g_if310_bis_test.st_delay_44k_07 = status;
            if ((status == 0U) && (ret_len >= 7U) && (g_if310_bis_test.delay_44k_min_us == 0U)) {
                g_if310_bis_test.delay_44k_min_us =
                    (uint32_t)ret[1] | ((uint32_t)ret[2] << 8) | ((uint32_t)ret[3] << 16);
                g_if310_bis_test.delay_44k_max_us =
                    (uint32_t)ret[4] | ((uint32_t)ret[5] << 8) | ((uint32_t)ret[6] << 16);
            }
            break;
        case ST_TERM_BIG:      g_if310_bis_test.st_term_big_cs   = status; break;
        case ST_TRANSCODE_ON:  g_if310_bis_test.st_transcode_on  = status; break;
        case ST_RESAMPLE_ON:   g_if310_bis_test.st_resample_on   = status; break;
        case ST_UIPC_OPEN:     g_if310_bis_test.st_uipc_open     = status; break;
        case ST_UIPC_ROUTE:
            g_if310_bis_test.st_uipc_route = status;
            if ((ret != NULL) && (ret_len > 0U)) {
                uint8_t n = (ret_len > 16U) ? 16U : ret_len;
                g_if310_bis_test.uipc_route_ret_len = n;
                memcpy((void *)g_if310_bis_test.uipc_route_ret, ret, n);
            }
            break;
        case ST_UIPC_CODEC:
            g_if310_bis_test.st_uipc_codec = status;
            if ((ret != NULL) && (ret_len > 0U)) {
                uint8_t n = (ret_len > 16U) ? 16U : ret_len;
                g_if310_bis_test.uipc_codec_ret_len = n;
                memcpy((void *)g_if310_bis_test.uipc_codec_ret, ret, n);
            }
            break;
        case ST_UIPC_CLOSE:    g_if310_bis_test.st_uipc_close    = status; break;
        case ST_TRANSCODE_OFF: g_if310_bis_test.st_transcode_off = status; break;
        default: break;
    }

    g_if310_bis_test.step = (uint8_t)(step + 1U);
    schedule_next(30U);
}

void IF310_BisTest_Init(void)
{
    memset((void *)&g_if310_bis_test, 0, sizeof(g_if310_bis_test));
    g_if310_bis_test.magic           = IF310_BIS_TEST_MAGIC;
    g_if310_bis_test.st_set_host_feat = 0xFFU;
    g_if310_bis_test.st_ext_adv_param = 0xFFU;
    g_if310_bis_test.st_per_adv_param = 0xFFU;
    g_if310_bis_test.st_per_adv_en    = 0xFFU;
    g_if310_bis_test.st_ext_adv_en    = 0xFFU;
    g_if310_bis_test.st_create_big_cs = 0xFFU;
    g_if310_bis_test.big_status       = 0xFFU;
    g_if310_bis_test.st_cfg_dp_in_60  = 0xFFU;
    g_if310_bis_test.st_cfg_dp_in_61  = 0xFFU;
    g_if310_bis_test.st_cfg_dp_in_01  = 0xFFU;
    g_if310_bis_test.st_setup_iso_60  = 0xFFU;
    g_if310_bis_test.st_setup_iso_61  = 0xFFU;
    g_if310_bis_test.st_tx_sync_1     = 0xFFU;
    g_if310_bis_test.st_tx_sync_2     = 0xFFU;
    g_if310_bis_test.st_rm_iso_0      = 0xFFU;
    g_if310_bis_test.st_rm_iso_1      = 0xFFU;
    g_if310_bis_test.st_setup_iso_00  = 0xFFU;
    g_if310_bis_test.st_setup_iso_01  = 0xFFU;
    g_if310_bis_test.st_rm_iso_0_b    = 0xFFU;
    g_if310_bis_test.st_setup_iso_1f  = 0xFFU;
    g_if310_bis_test.st_delay_44k_10  = 0xFFU;
    g_if310_bis_test.st_delay_44k_07  = 0xFFU;
    g_if310_bis_test.st_term_big_cs   = 0xFFU;
    g_if310_bis_test.st_transcode_on  = 0xFFU;
    g_if310_bis_test.st_resample_on   = 0xFFU;
    g_if310_bis_test.st_uipc_open     = 0xFFU;
    g_if310_bis_test.st_uipc_route    = 0xFFU;
    g_if310_bis_test.st_uipc_codec    = 0xFFU;
    g_if310_bis_test.st_uipc_close    = 0xFFU;
    g_if310_bis_test.st_transcode_off = 0xFFU;

    s_hci_cb.callback = &hci_handler;
    hci_add_event_handler(&s_hci_cb);
    btstack_run_loop_set_timer_handler(&s_timer, &timer_handler);
}

void IF310_BisTest_Start(void)
{
    if (g_if310_bis_test.started) {
        return;
    }
    g_if310_bis_test.started = 1U;
    g_if310_bis_test.done    = 0U;
    g_if310_bis_test.step    = ST_MEASURE_IDLE;
    s_wait_opcode            = 0U;
    s_wait_big_evt           = 0U;
    schedule_next(100U);
}
